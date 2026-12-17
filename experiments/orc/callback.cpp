#include <llvm/ExecutionEngine/Orc/LLJIT.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/Support/TargetSelect.h>
#include <cstdio>
extern "C" uint64_t hash8(void*);
int main() {
   using namespace llvm;
   InitializeNativeTarget();
   InitializeNativeTargetAsmPrinter();
   ExitOnError check;
   auto jit = check(orc::LLJITBuilder().create());
   orc::SymbolMap symbols;
   symbols[jit->mangleAndIntern("hash8")] = {orc::ExecutorAddr::fromPtr(&hash8), JITSymbolFlags::Exported};
   check(jit->getMainJITDylib().define(orc::absoluteSymbols(std::move(symbols))));
   auto c = std::make_unique<LLVMContext>();
   auto m = std::make_unique<Module>("test", *c);
   m->setDataLayout(jit->getDataLayout());
   IRBuilder<> b(*c);
   auto f = Function::Create(FunctionType::get(b.getInt8Ty(), {b.getPtrTy()}, false), Function::ExternalLinkage, "execute", *m);
   b.SetInsertPoint(BasicBlock::Create(*c, "entry", f));
   auto ptr = b.CreateLoad(b.getPtrTy(), f->getArg(0));
   b.CreateStore(b.CreateAdd(b.CreateLoad(b.getInt32Ty(), ptr), b.getInt32(2)), ptr);
   auto h = m->getOrInsertFunction("hash8", b.getInt64Ty(), b.getPtrTy());
   b.CreateStore(b.CreateCall(h, {ptr}), ptr);
   b.CreateRet(b.getInt8(0));
   check(jit->addIRModule(orc::ThreadSafeModule(std::move(m), std::move(c))));
   auto fn = check(jit->lookup("execute")).toPtr<uint8_t (*)(void**)>();
   uint64_t x = 40, ref = 42;
   void* state[] = {&x};
   int status = fn(state);
   printf("status=%d equal=%d\n", status, x == hash8(&ref));
   return status || x != hash8(&ref);
}
