#include "algebra/CompilationContext.h"
#include "exec/runners/CompiledRunner.h"
#include "runtime/ExternRuntime.h"
#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/IR/Dominators.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Transforms/Utils/PromoteMemToReg.h>
#include <algorithm>
#include <cassert>
#include <cstring>
#include <iostream>

namespace inkfuse {
namespace {
using namespace llvm;

void require(bool ok, std::string msg) {
   if (!ok) throw std::runtime_error("LLVM: " + msg);
}
void check(Error e) {
   if (e) throw std::runtime_error(toString(std::move(e)));
}
template <class T>
T take(Expected<T> e) {
   if (!e) check(e.takeError());
   return std::move(*e);
}

// Lower the typed InkFuse tree while its CompilationContext is still alive.
// Locals start as stack slots so runtime calls can take their address.
struct Lower {
   Module& m;
   IRBuilder<> b;
   Function* fn = nullptr;
   std::unordered_map<const IR::DeclareStmt*, Value*> locals;
   explicit Lower(Module& m) : m(m), b(m.getContext()) {}

   Type* ty(const IR::Type& t) {
      if (dynamic_cast<const IR::Pointer*>(&t) || dynamic_cast<const IR::String*>(&t) || dynamic_cast<const IR::ByteArray*>(&t)) return b.getPtrTy();
      if (dynamic_cast<const IR::Bool*>(&t)) return b.getInt1Ty();
      if (dynamic_cast<const IR::Float*>(&t)) return t.numBytes() == 8 ? b.getDoubleTy() : b.getFloatTy();
      if (auto s = dynamic_cast<const IR::Struct*>(&t)) {
         std::vector<Type*> members;
         for (auto& f : s->fields) members.push_back(ty(*f.type));
         return StructType::get(m.getContext(), members);
      }
      if (dynamic_cast<const IR::SignedInt*>(&t) || dynamic_cast<const IR::UnsignedInt*>(&t) || dynamic_cast<const IR::Date*>(&t) || dynamic_cast<const IR::Char*>(&t))
         return b.getIntNTy(t.numBytes() * 8);
      throw std::runtime_error("LLVM unsupported type " + t.id());
   }

   Value* addr(const IR::Expr& e) {
      if (auto v = dynamic_cast<const IR::VarRefExpr*>(&e)) return locals.at(&v->declaration);
      if (dynamic_cast<const IR::DerefExpr*>(&e)) return expr(*e.children.at(0));
      if (auto a = dynamic_cast<const IR::StructAccessExpr*>(&e)) {
         auto& base = *e.children.at(0);
         auto& s = dynamic_cast<const IR::Struct&>(*base.type);
         for (size_t i = 0; i < s.fields.size(); ++i)
            if (s.fields[i].name == a->field)
               return b.CreateStructGEP(ty(s), addr(base), i);
      }
      throw std::runtime_error("LLVM unsupported lvalue");
   }

   Value* call(const IR::InvokeFctExpr& e) {
      std::vector<Value*> args;
      for (auto& arg : e.children) args.push_back(expr(*arg));
      auto* target = m.getFunction(e.fct.name);
      require(target && target->isDeclaration() && target->arg_size() == args.size(), "unsupported runtime call " + e.fct.name);
      for (unsigned i = 0; i < args.size(); ++i) require(args[i]->getType() == target->getArg(i)->getType(), "runtime argument mismatch " + e.fct.name);
      return b.CreateCall(target, args);
   }

   Value* expr(const IR::Expr& e) {
      if (auto c = dynamic_cast<const IR::ConstExpr*>(&e)) {
         auto t = ty(*e.type);
         if (auto f = dynamic_cast<const IR::F8*>(c->value.get())) return ConstantFP::get(t, f->value);
         require(t->isIntegerTy(), "unsupported literal");
         return ConstantInt::get(cast<IntegerType>(t), c->value->str(), 10);
      }
      if (auto f = dynamic_cast<const IR::InvokeFctExpr*>(&e)) return call(*f);
      if (dynamic_cast<const IR::RefExpr*>(&e)) return addr(*e.children.at(0));
      if (dynamic_cast<const IR::CastExpr*>(&e)) {
         auto v = expr(*e.children.at(0));
         require(v->getType() == ty(*e.type), "unsupported conversion");
         return v;
      }
      if (auto a = dynamic_cast<const IR::ArithmeticExpr*>(&e)) return arithmetic(*a);
      return b.CreateAlignedLoad(ty(*e.type), addr(e), Align(1));
   }

   Value* arithmetic(const IR::ArithmeticExpr& e) {
      using Op = IR::ArithmeticExpr::Opcode;
      auto& lhs = *e.children[0];
      auto x = expr(lhs);
      auto y = expr(*e.children[1]);
      if (e.code == Op::Add && x->getType()->isPointerTy()) {
         auto& p = dynamic_cast<const IR::Pointer&>(*lhs.type);
         require(y->getType()->isIntegerTy(), "invalid pointer index");
         const bool signedIndex = dynamic_cast<const IR::SignedInt*>(e.children[1]->type.get());
         return b.CreateGEP(ty(*p.pointed_to), x, b.CreateIntCast(y, b.getInt64Ty(), signedIndex));
      }
      require(x->getType() == y->getType(), "mixed operand widths");
      require(!x->getType()->isPointerTy() || e.code == Op::Eq || e.code == Op::Neq, "unsupported pointer operation");
      bool fp = x->getType()->isFloatingPointTy();
      bool sign = dynamic_cast<const IR::SignedInt*>(lhs.type.get()) || dynamic_cast<const IR::Date*>(lhs.type.get());
      switch (e.code) {
         case Op::Add: return fp ? b.CreateFAdd(x, y) : b.CreateAdd(x, y);
         case Op::Subtract: return fp ? b.CreateFSub(x, y) : b.CreateSub(x, y);
         case Op::Multiply: return fp ? b.CreateFMul(x, y) : b.CreateMul(x, y);
         case Op::And:
         case Op::Or:
            require(x->getType()->isIntegerTy(1) && dynamic_cast<const IR::VarRefExpr*>(e.children[1].get()), "expected boolean temporaries");
            return e.code == Op::And ? b.CreateAnd(x, y) : b.CreateOr(x, y);
         case Op::Neq: return fp ? b.CreateFCmpUNE(x, y) : b.CreateICmpNE(x, y);
         case Op::Eq: return fp ? b.CreateFCmpOEQ(x, y) : b.CreateICmpEQ(x, y);
         case Op::Less: return fp ? b.CreateFCmpOLT(x, y) : sign ? b.CreateICmpSLT(x, y) :
                                                                   b.CreateICmpULT(x, y);
         case Op::Greater: return fp ? b.CreateFCmpOGT(x, y) : sign ? b.CreateICmpSGT(x, y) :
                                                                      b.CreateICmpUGT(x, y);
         case Op::LessEqual: return fp ? b.CreateFCmpOLE(x, y) : sign ? b.CreateICmpSLE(x, y) :
                                                                        b.CreateICmpULE(x, y);
         case Op::GreaterEqual: return fp ? b.CreateFCmpOGE(x, y) : sign ? b.CreateICmpSGE(x, y) :
                                                                           b.CreateICmpUGE(x, y);
         default: throw std::runtime_error("LLVM unsupported arithmetic opcode");
      }
   }

   Value* slot(const IR::DeclareStmt& s) {
      IRBuilder<> entry(&fn->getEntryBlock(), fn->getEntryBlock().begin());
      return locals[&s] = entry.CreateAlloca(ty(*s.type));
   }
   BasicBlock* label() { return BasicBlock::Create(m.getContext(), "", fn); }
   void block(const IR::Block& code) {
      for (auto& ptr : code.statements) {
         auto s = ptr.get();
         if (auto d = dynamic_cast<const IR::DeclareStmt*>(s))
            slot(*d);
         else if (auto a = dynamic_cast<const IR::AssignmentStmt*>(s)) {
            auto v = expr(*a->expr);
            require(v->getType() == ty(*a->left_side->type), "assignment width mismatch");
            b.CreateAlignedStore(v, addr(*a->left_side), Align(1));
         } else if (auto i = dynamic_cast<const IR::InvokeFctStmt*>(s))
            expr(*i->invoke_fct_expr);
         else if (auto i = dynamic_cast<const IR::ExprStmt*>(s))
            expr(*i->expr);
         else if (auto r = dynamic_cast<const IR::ReturnStmt*>(s))
            b.CreateRet(expr(*r->expr));
         else if (auto w = dynamic_cast<const IR::WhileStmt*>(s)) {
            auto test = label(), body = label(), done = label();
            b.CreateBr(test);
            b.SetInsertPoint(test);
            b.CreateCondBr(expr(*w->expr), body, done);
            b.SetInsertPoint(body);
            block(*w->while_block);
            b.CreateBr(test);
            b.SetInsertPoint(done);
         } else if (auto i = dynamic_cast<const IR::IfStmt*>(s)) {
            auto yes = label(), no = label(), done = label();
            b.CreateCondBr(expr(*i->expr), yes, no);
            b.SetInsertPoint(yes);
            block(*i->if_block);
            b.CreateBr(done);
            b.SetInsertPoint(no);
            block(*i->else_block);
            b.CreateBr(done);
            b.SetInsertPoint(done);
         } else
            throw std::runtime_error("LLVM unsupported statement");
      }
   }
   void emit(const IR::Function& f) {
      require(f.name == "execute" && f.arguments.size() == 1 && f.getBody(), "expected execute");
      fn = Function::Create(FunctionType::get(b.getInt8Ty(), {b.getPtrTy()}, false), Function::ExternalLinkage, "execute", m);
      b.SetInsertPoint(label());
      b.CreateStore(fn->getArg(0), slot(dynamic_cast<const IR::DeclareStmt&>(*f.arguments[0])));
      block(*f.getBody());
      require(!verifyModule(m, &errs()), "invalid module");
      std::vector<AllocaInst*> slots;
      for (auto& [key, v] : locals)
         if (isAllocaPromotable(cast<AllocaInst>(v))) slots.push_back(cast<AllocaInst>(v));
      DominatorTree dt(*fn);
      PromoteMemToReg(slots, dt);
   }
};

struct LLVMProgram final : IR::BackendProgram {
   std::unique_ptr<orc::LLJIT> jit;
   std::unique_ptr<LLVMContext> ctx = std::make_unique<LLVMContext>();
   std::unique_ptr<Module> mod;
   explicit LLVMProgram(const IR::Program& ir) {
      static const bool ready = !InitializeNativeTarget() && !InitializeNativeTargetAsmPrinter();
      require(ready, "native target unavailable");
      jit = take(orc::LLJITBuilder().create());
      mod = std::make_unique<Module>(ir.program_name, *ctx);
      mod->setDataLayout(jit->getDataLayout());
      IRBuilder<> b(*ctx);
      orc::SymbolMap symbols;
      auto bind = [&](const char* name, auto address, Type* ret, std::vector<Type*> args) {
         mod->getOrInsertFunction(name, FunctionType::get(ret, args, false));
         symbols[jit->mangleAndIntern(name)] = {orc::ExecutorAddr::fromPtr(address), JITSymbolFlags::Exported};
      };
      auto p = b.getPtrTy();
      bind("inkfuse_malloc", &MemoryRuntime::inkfuse_malloc, p, {b.getInt64Ty()});
      bind("ht_nk_lookup", &HashTableRuntime::ht_nk_lookup, p, {p});
      bind("ht_sk_it_advance", &HashTableRuntime::ht_sk_it_advance, b.getVoidTy(), {p, p, p});
      check(jit->getMainJITDylib().define(orc::absoluteSymbols(std::move(symbols))));
      for (auto& f : ir.getFunctions()) Lower(*mod).emit(*f);
      require(!verifyModule(*mod, &errs()), "invalid final module");
   }
   void dump() override {
      if (mod) mod->print(errs(), nullptr);
   }
   void compileToMachinecode(InterruptableJob&, bool) override {
      check(jit->addIRModule(orc::ThreadSafeModule(std::move(mod), std::move(ctx))));
   }
   void link() override { take(jit->lookup("execute")); }
   void unlink() override { jit.reset(); }
   void* getFunction(std::string_view name) override { return take(jit->lookup(StringRef(name))).toPtr<void*>(); }
};
struct BackendLLVM final : IR::Backend {
   std::unique_ptr<IR::BackendProgram> generate(const IR::Program& ir) override { return std::make_unique<LLVMProgram>(ir); }
};
}

void CompiledRunner::generateLLVM(InterruptableJob& interrupt) {
   CompilationContext comp(name, *pipe);
   comp.compile();
   program = BackendLLVM().generate(comp.getProgram());
   if (std::getenv("INKFUSE_DUMP_LLVM")) program->dump();
   program->compileToMachinecode(interrupt);
   fct = reinterpret_cast<uint8_t (*)(void**)>(program->getFunction("execute"));
   prepared = true;
}
}
