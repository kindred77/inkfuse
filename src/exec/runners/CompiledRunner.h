#ifndef INKFUSE_COMPILEDRUNNER_H
#define INKFUSE_COMPILEDRUNNER_H

#include "PipelineRunner.h"
#include "codegen/backend_c/BackendC.h"
#include <functional>
#include <array>
#include <map>
#include <string>
#include <vector>

namespace inkfuse {

struct Pipeline;
struct InterruptableJob;

/// The compiled runner receives a pipeline and executes it
/// through operator fusion.
struct CompiledRunner final : public PipelineRunner  {
   CompiledRunner(PipelinePtr pipe_, ExecutionContext& ctx_, std::string name = "");

   void generateC();
   void generateLLVM(InterruptableJob& interrupt);
   bool generateMachineCode(InterruptableJob& interrupt);

   void runPicked(size_t thread, size_t rows);
   void reportChoices() const;

   private:
   using Kernel = uint8_t (*)(void**);
   std::array<Kernel, 2> kernels{};
   struct alignas(64) Trial {
      static constexpr size_t pairs = 8;
      static constexpr size_t budget = 2 + 2 * pairs;
      std::array<double, pairs> samples[2]{};
      double median[2]{};
      size_t blocks = 0;
      size_t rows = 0;
      unsigned winner = 0;
   };
   std::vector<Trial> trials;
   // The compilation backend.
   BackendC backend;
   /// The backing program.
   std::unique_ptr<IR::BackendProgram> program;
   /// Name of the pipeline/program to be generated.
   std::string name;
};

}

#endif //INKFUSE_COMPILEDRUNNER_H
