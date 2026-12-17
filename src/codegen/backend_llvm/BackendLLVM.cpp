#include "algebra/CompilationContext.h"
#include "exec/runners/CompiledRunner.h"
#include "runtime/ExternRuntime.h"
#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/ExecutionEngine/Orc/ObjectTransformLayer.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Transforms/Utils/Cloning.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Support/TargetSelect.h>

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
         if (auto str = dynamic_cast<const IR::StringVal*>(c->value.get())) return b.CreateGlobalString(str->value);
         require(t->isIntegerTy(), "unsupported literal");
         return ConstantInt::get(cast<IntegerType>(t), c->value->str(), 10);
      }
      if (auto f = dynamic_cast<const IR::InvokeFctExpr*>(&e)) return call(*f);
      if (dynamic_cast<const IR::RefExpr*>(&e)) return addr(*e.children.at(0));
      if (dynamic_cast<const IR::CastExpr*>(&e)) {
         auto v = expr(*e.children.at(0));
         auto dst = ty(*e.type);
         if (v->getType()->isIntegerTy() && dst->isFloatingPointTy())
            return dynamic_cast<const IR::SignedInt*>(e.children[0]->type.get()) ? b.CreateSIToFP(v, dst) : b.CreateUIToFP(v, dst);
         if (v->getType()->isIntegerTy() && dst->isIntegerTy()) return b.CreateIntCast(v, dst, dynamic_cast<const IR::SignedInt*>(e.children[0]->type.get()) != nullptr);
         if (v->getType()->isPointerTy() && dst->isIntegerTy()) return b.CreatePtrToInt(v, dst);
         if (v->getType()->isIntegerTy() && dst->isPointerTy()) return b.CreateIntToPtr(v, dst);
         require(v->getType() == dst, "unsupported conversion");
         return v;
      }
      if (auto a = dynamic_cast<const IR::ArithmeticExpr*>(&e)) return arithmetic(*a);
      return b.CreateAlignedLoad(ty(*e.type), addr(e), Align(1));
   }

   Value* predicate(const IR::Expr& e) {
      auto v = expr(e);
      if (v->getType()->isPointerTy()) return b.CreateIsNotNull(v);
      require(v->getType()->isIntegerTy(), "unsupported predicate");
      return b.CreateIsNotNull(v);
   }
   Value* arithmetic(const IR::ArithmeticExpr& e) {
      using Op = IR::ArithmeticExpr::Opcode;
      auto& lhs = *e.children[0];
      auto x = expr(lhs);
      auto y = expr(*e.children[1]);
      if (e.code == Op::Add && x->getType()->isPointerTy()) {
         auto p = dynamic_cast<const IR::Pointer*>(lhs.type.get());
         require(y->getType()->isIntegerTy(), "invalid pointer index");
         const bool signedIndex = dynamic_cast<const IR::SignedInt*>(e.children[1]->type.get());
         return b.CreateGEP(p ? ty(*p->pointed_to) : b.getInt8Ty(), x, b.CreateIntCast(y, b.getInt64Ty(), signedIndex));
      }
      if (e.code == Op::StrEquals) return b.CreateIsNull(b.CreateCall(m.getFunction("strcmp"), {x, y}));
      if (x->getType() != y->getType() && x->getType()->isIntegerTy() && y->getType()->isIntegerTy()) {
         auto wide = b.getIntNTy(std::max(x->getType()->getIntegerBitWidth(), y->getType()->getIntegerBitWidth()));
         x = b.CreateIntCast(x, wide, dynamic_cast<const IR::SignedInt*>(lhs.type.get()) != nullptr);
         y = b.CreateIntCast(y, wide, dynamic_cast<const IR::SignedInt*>(e.children[1]->type.get()) != nullptr);
      }
      if (x->getType()->isFloatingPointTy() && y->getType()->isIntegerTy())
         y = dynamic_cast<const IR::SignedInt*>(e.children[1]->type.get()) ? b.CreateSIToFP(y, x->getType()) : b.CreateUIToFP(y, x->getType());
      require(x->getType() == y->getType(), "mixed operand widths: " + lhs.type->id() + " / " + e.children[1]->type->id());
      require(!x->getType()->isPointerTy() || e.code == Op::Eq || e.code == Op::Neq, "unsupported pointer operation");
      bool fp = x->getType()->isFloatingPointTy();
      bool sign = dynamic_cast<const IR::SignedInt*>(lhs.type.get()) || dynamic_cast<const IR::Date*>(lhs.type.get());
      switch (e.code) {
         case Op::Add: return fp ? b.CreateFAdd(x, y) : b.CreateAdd(x, y);
         case Op::Subtract: return fp ? b.CreateFSub(x, y) : b.CreateSub(x, y);
         case Op::Divide: require(fp, "integer divide"); return b.CreateFDiv(x, y);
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
            b.CreateCondBr(predicate(*w->expr), body, done);
            b.SetInsertPoint(body);
            block(*w->while_block);
            b.CreateBr(test);
            b.SetInsertPoint(done);
         } else if (auto i = dynamic_cast<const IR::IfStmt*>(s)) {
            auto yes = label(), no = label(), done = label();
            b.CreateCondBr(predicate(*i->expr), yes, no);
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
   }
};

// Experiment: preserve eager conjunctions through instruction selection.
// Only combine already computed i1 operands. No load or call is speculated.
bool countTrueOperands(Function& function) {
   bool changed = false;
   for (auto& block : function) {
      auto* branch = dyn_cast<BranchInst>(block.getTerminator());
      if (!branch || !branch->isConditional()) continue;
      std::vector<Value*> leaves;
      std::function<void(Value*)> collect = [&](Value* v) {
         auto* op = dyn_cast<BinaryOperator>(v);
         if (op && op->getOpcode() == Instruction::And && op->hasOneUse()) {
            collect(op->getOperand(0));
            collect(op->getOperand(1));
         } else leaves.push_back(v);
      };
      collect(branch->getCondition());
      if (leaves.size() < 3) continue;
      IRBuilder<> b(branch);
      Value* count = b.getInt32(0);
      for (auto* leaf : leaves)
         count = b.CreateAdd(count, b.CreateZExt(leaf, b.getInt32Ty()));
      changed = true;
      branch->setCondition(b.CreateICmpEQ(count, b.getInt32(leaves.size())));
   }
   return changed;
}

struct LLVMProgram final : IR::BackendProgram {
   std::unique_ptr<orc::LLJIT> jit;
   std::unique_ptr<LLVMContext> ctx = std::make_unique<LLVMContext>();
   std::unique_ptr<Module> mod;
   explicit LLVMProgram(const IR::Program& ir) {
      static const bool ready = !InitializeNativeTarget() && !InitializeNativeTargetAsmPrinter();
      require(ready, "native target unavailable");
      jit = take(orc::LLJITBuilder().create());
      if (std::getenv("INKFUSE_DUMP_OBJECT")) {
         jit->getObjTransformLayer().setTransform([name = ir.program_name](std::unique_ptr<MemoryBuffer> obj) -> Expected<std::unique_ptr<MemoryBuffer>> {
            if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
               return createStringError(inconvertibleErrorCode(), "invalid dump name");
            std::error_code error;
            raw_fd_ostream out(name + ".obj", error, sys::fs::OF_None);
            if (error) return errorCodeToError(error);
            out << obj->getBuffer();
            return std::move(obj);
         });
      }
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
      bind("hash", &HashTableRuntime::hash, b.getInt64Ty(), {p, b.getInt64Ty()});
      bind("hash4", &HashTableRuntime::hash4, b.getInt64Ty(), {p});
      bind("hash8", &HashTableRuntime::hash8, b.getInt64Ty(), {p});
      bind("ht_sk_insert", &HashTableRuntime::ht_sk_insert, p, {p, p});
      bind("ht_sk_lookup", &HashTableRuntime::ht_sk_lookup, p, {p, p});
      bind("ht_sk_lookup_disable", &HashTableRuntime::ht_sk_lookup_disable, p, {p, p});
      bind("ht_sk_lookup_or_insert", &HashTableRuntime::ht_sk_lookup_or_insert, p, {p, p});
      bind("ht_sk_lookup_or_insert_with_init", &HashTableRuntime::ht_sk_lookup_or_insert_with_init, b.getVoidTy(), {p, p, p, p});
      bind("ht_ck_lookup", &HashTableRuntime::ht_ck_lookup, p, {p, p});
      bind("ht_ck_lookup_or_insert", &HashTableRuntime::ht_ck_lookup_or_insert, p, {p, p});
      bind("ht_ck_it_advance", &HashTableRuntime::ht_ck_it_advance, b.getVoidTy(), {p, p, p});
      bind("ht_dl_lookup", &HashTableRuntime::ht_dl_lookup, p, {p, p});
      bind("ht_dl_lookup_or_insert", &HashTableRuntime::ht_dl_lookup_or_insert, p, {p, p});
      bind("ht_dl_it_advance", &HashTableRuntime::ht_dl_it_advance, b.getVoidTy(), {p, p, p});
      bind("ht_at_sk_lookup", &HashTableRuntime::ht_at_sk_lookup, p, {p, p});
      bind("ht_at_sk_lookup_disable", &HashTableRuntime::ht_at_sk_lookup_disable, p, {p, p});
      bind("ht_at_ck_lookup", &HashTableRuntime::ht_at_ck_lookup, p, {p, p});
      bind("ht_at_sk_it_advance", &HashTableRuntime::ht_at_sk_it_advance, b.getVoidTy(), {p, p, p});
      bind("ht_at_sk_compute_hash_and_prefetch", &HashTableRuntime::ht_at_sk_compute_hash_and_prefetch, b.getInt64Ty(), {p, p});
      bind("ht_at_sk_compute_hash_and_prefetch_fixed_4", &HashTableRuntime::ht_at_sk_compute_hash_and_prefetch_fixed_4, b.getInt64Ty(), {p, p});
      bind("ht_at_sk_compute_hash_and_prefetch_fixed_8", &HashTableRuntime::ht_at_sk_compute_hash_and_prefetch_fixed_8, b.getInt64Ty(), {p, p});
      bind("ht_at_sk_slot_prefetch", &HashTableRuntime::ht_at_sk_slot_prefetch, b.getVoidTy(), {p, b.getInt64Ty()});
      bind("ht_at_sk_lookup_with_hash", &HashTableRuntime::ht_at_sk_lookup_with_hash, p, {p, p, b.getInt64Ty()});
      bind("ht_at_sk_lookup_with_hash_disable", &HashTableRuntime::ht_at_sk_lookup_with_hash_disable, p, {p, p, b.getInt64Ty()});
      bind("ht_at_ck_compute_hash_and_prefetch", &HashTableRuntime::ht_at_ck_compute_hash_and_prefetch, b.getInt64Ty(), {p, p});
      bind("ht_at_ck_slot_prefetch", &HashTableRuntime::ht_at_ck_slot_prefetch, b.getVoidTy(), {p, b.getInt64Ty()});
      bind("ht_at_ck_lookup_with_hash", &HashTableRuntime::ht_at_ck_lookup_with_hash, p, {p, p, b.getInt64Ty()});
      bind("ht_at_ck_lookup_with_hash_disable", &HashTableRuntime::ht_at_ck_lookup_with_hash_disable, p, {p, p, b.getInt64Ty()});
      bind("materialize_tuple", &TupleMaterializerRuntime::materialize_tuple, p, {p});
      bind("strcmp", &std::strcmp, b.getInt32Ty(), {p, p});
      check(jit->getMainJITDylib().define(orc::absoluteSymbols(std::move(symbols))));
      for (auto& f : ir.getFunctions()) Lower(*mod).emit(*f);
      LoopAnalysisManager loops;
      FunctionAnalysisManager functions;
      CGSCCAnalysisManager cgscc;
      ModuleAnalysisManager modules;
      PassBuilder passes;
      passes.registerModuleAnalyses(modules);
      passes.registerCGSCCAnalyses(cgscc);
      passes.registerFunctionAnalyses(functions);
      passes.registerLoopAnalyses(loops);
      passes.crossRegisterProxies(loops, functions, cgscc, modules);
      passes.buildPerModuleDefaultPipeline(OptimizationLevel::O2).run(*mod, modules);
      auto* original = mod->getFunction("execute");
      if (std::getenv("INKFUSE_ADAPTIVE")) {
         ValueToValueMapTy mapping;
         auto* variant = CloneFunction(original, mapping);
         if (countTrueOperands(*variant))
            variant->setName("execute_count");
         else
            variant->eraseFromParent();
      } else if (std::getenv("INKFUSE_COUNT_PREDICATES")) {
         countTrueOperands(*original);
      }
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
   const bool dual = static_cast<LLVMProgram&>(*program).mod->getFunction("execute_count") != nullptr;
   program->compileToMachinecode(interrupt);
   kernels[0] = reinterpret_cast<Kernel>(program->getFunction("execute"));
   fct = kernels[0];
   if (dual) {
      kernels[1] = reinterpret_cast<Kernel>(program->getFunction("execute_count"));
      trials.resize(context.getNumThreads());
   }
   prepared = true;
}
}
