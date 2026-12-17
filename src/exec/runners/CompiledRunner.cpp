#include "CompiledRunner.h"
#include "algebra/CompilationContext.h"
#include "codegen/backend_c/BackendC.h"
#include "exec/InterruptableJob.h"
#include <atomic>
#include <algorithm>
#include <chrono>
#include <iostream>

namespace inkfuse {

namespace {

std::atomic<size_t> runner_id = 0;

}

CompiledRunner::CompiledRunner(PipelinePtr pipe_, ExecutionContext& context_, std::string name_)
   : PipelineRunner(std::move(pipe_), context_), name(std::move(name_))
{
   if (name.empty()) {
      name = "pipeline_" + std::to_string(runner_id++);
   }
}

void CompiledRunner::runPicked(size_t thread, size_t rows) {
   if (trials.empty() || !rows) return runMorsel(thread);
   auto& trial = trials[thread];
   auto** state = states[thread].data();
   const auto index = trial.blocks++;
   trial.rows += rows;
   // Warm both entries, then alternate pair order. Never replay a morsel.
   if (index < 2) {
      kernels[index](state);
      return;
   }
   if (index >= Trial::budget) {
      kernels[trial.winner](state);
      return;
   }
   const auto pair = (index - 2) / 2;
   const auto arm = (index ^ pair) & 1;
   using Clock = std::chrono::steady_clock;
   const auto start = Clock::now();
   kernels[arm](state);
   const auto elapsed = Clock::now() - start;
   trial.samples[arm][pair] = std::chrono::duration<double, std::nano>(elapsed).count() / rows;
   if (index + 1 == Trial::budget) {
      for (unsigned i = 0; i < 2; ++i) {
         auto& s = trial.samples[i];
         std::sort(s.begin(), s.end());
         trial.median[i] = (s[Trial::pairs / 2 - 1] + s[Trial::pairs / 2]) / 2;
      }
      trial.winner = trial.median[1] < trial.median[0];
   }
}

void CompiledRunner::reportChoices() const {
   if (trials.empty() || !std::getenv("INKFUSE_BENCH")) return;
   for (size_t i = 0; i < trials.size(); ++i) {
      const auto& t = trials[i];
      std::cerr << "ADAPT " << name << " " << i << " " << t.blocks << " " << t.rows;
      if (t.blocks < Trial::budget) {
         std::cerr << " insufficient\n";
         continue;
      }
      std::cerr << (t.winner ? " count" : " default") << " " << t.median[0] << " " << t.median[1] << "\n";
   }
}

void CompiledRunner::generateC()
{
   // Create IR program for the pipeline.
   CompilationContext comp(name, *pipe);
   comp.compile();
   // Generate C code.
   program = backend.generate(comp.getProgram());
}

bool CompiledRunner::generateMachineCode(InterruptableJob& interrupt)
{
   program->compileToMachinecode(interrupt);
   if (interrupt.getResult() == InterruptableJob::Change::JobDone) {
      // If we finished successfully without interrupt we can fetch the generated function.
      fct = reinterpret_cast<uint8_t(*)(void**)>(program->getFunction("execute"));
      assert(fct);
      prepared = true;
   }
   return prepared;
}

}
