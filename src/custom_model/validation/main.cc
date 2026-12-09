#include <stdint.h>
#include <string.h>
extern "C" {
#include "CH58x_common.h"
#include "platform/ch582f/usb_cdc.h"
}
#undef min
#undef max

#include "models/test_model/model_int8_data.h"
#include "operators.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/recording_micro_interpreter.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"
#include "tensorflow/lite/micro/system_setup.h"

namespace {
constexpr int kArenaSize = 16 * 1024;
constexpr unsigned kNodes = 11;
constexpr unsigned kPatterns = 12;
constexpr unsigned kRuns = 5;
alignas(16) uint8_t arena[kArenaSize];

[[noreturn]] void Stop(const char* message) {
  while (true) {
    MicroPrintf("validation_error,%s", message);
    mDelaymS(1000);
  }
}

void FillInput(TfLiteTensor& input, unsigned pattern) {
  uint32_t seed = 1234u + pattern;
  for (size_t i = 0; i < input.bytes; ++i) {
    seed = seed * 1664525u + 1013904223u;
    int value = input.params.zero_point;
    if (pattern == 1) value = static_cast<int>(seed >> 24) - 128;
    if (pattern == 2) value = -128;
    if (pattern == 3) value = 127;
    if (pattern >= 4) value = static_cast<int>(seed >> 27) - 16;
    input.data.int8[i] = static_cast<int8_t>(value);
  }
}

uint32_t Invoke(tflite::RecordingMicroInterpreter& interpreter,
                validation::KernelSet set) {
  validation::active_kernel_set = set;
  validation::node_count = 0;
  const uint32_t start = tflite::GetCurrentTimeTicks();
  const auto status = interpreter.Invoke();
  const uint32_t ticks = tflite::GetCurrentTimeTicks() - start;
  if (status != kTfLiteOk) Stop("Invoke failed");
#if !defined(CH582F_VALIDATION_SIZE_BASELINE) && !defined(CH582F_VALIDATION_SIZE_OPTIMIZED)
  if (validation::node_count != kNodes) Stop("node coverage failed");
#endif
  return ticks;
}

unsigned long Micros(uint32_t ticks) {
  return static_cast<unsigned long>(static_cast<uint64_t>(ticks) * 1000000ULL /
                                     tflite::ticks_per_second());
}

#if !defined(CH582F_VALIDATION_SIZE_BASELINE) && !defined(CH582F_VALIDATION_SIZE_OPTIMIZED)
void CheckAllNodes(tflite::RecordingMicroInterpreter& interpreter, TfLiteTensor& input) {
  MicroPrintf("validation_node,pattern,node,elements,mismatches,max_abs_diff,first_mismatch");
  validation::compared_elements = 0;
  for (unsigned p = 0; p < kPatterns; ++p) {
    FillInput(input, p);
    validation::pattern = p;
    Invoke(interpreter, validation::KernelSet::kCompare);
  }
  MicroPrintf("validation_correctness,%u,%u,%u,pass", kPatterns, kNodes,
              validation::compared_elements);
}

void Benchmark(tflite::RecordingMicroInterpreter& interpreter, TfLiteTensor& input) {
  FillInput(input, 0);
  Invoke(interpreter, validation::KernelSet::kBaseline);
  Invoke(interpreter, validation::KernelSet::kOptimized);
  uint32_t baseline[kRuns], optimized[kRuns];
  for (unsigned run = 0; run < kRuns; ++run) {
    // Alternate order to limit systematic bias from measuring one side first.
    if ((run & 1u) == 0) {
      baseline[run] = Invoke(interpreter, validation::KernelSet::kBaseline);
      optimized[run] = Invoke(interpreter, validation::KernelSet::kOptimized);
    } else {
      optimized[run] = Invoke(interpreter, validation::KernelSet::kOptimized);
      baseline[run] = Invoke(interpreter, validation::KernelSet::kBaseline);
    }
  }
  MicroPrintf("validation_time,run,baseline_us,optimized_us");
  for (unsigned run = 0; run < kRuns; ++run)
    MicroPrintf("validation_time,%u,%lu,%lu", run + 1, Micros(baseline[run]), Micros(optimized[run]));

  validation::profile_nodes = true;
  MicroPrintf("validation_profile,variant,run,node,ticks");
  for (unsigned run = 0; run <= kRuns; ++run) {
    Invoke(interpreter, validation::KernelSet::kBaseline);
    uint32_t reference[kNodes];
    memcpy(reference, validation::node_ticks, sizeof(reference));
    Invoke(interpreter, validation::KernelSet::kOptimized);
    if (run == 0) continue;
    for (unsigned node = 0; node < kNodes; ++node) {
      MicroPrintf("validation_profile,baseline,%u,%u,%lu", run, node,
                  static_cast<unsigned long>(reference[node]));
      MicroPrintf("validation_profile,optimized,%u,%u,%lu", run, node,
                  static_cast<unsigned long>(validation::node_ticks[node]));
    }
  }
  validation::profile_nodes = false;
}
#endif
}  // namespace

int main() {
  SetSysClock(CLK_SOURCE_PLL_60MHz);
  CDC_Init();
  tflite::InitializeTarget();
  while (!CDC_IsReady()) mDelaymS(100);
  const auto* model = tflite::GetModel(g_model_int8_data);
  static tflite::MicroMutableOpResolver<5> resolver;
  if (model->version() != TFLITE_SCHEMA_VERSION ||
      model->subgraphs()->size() != 1 ||
      model->subgraphs()->Get(0)->operators()->size() != kNodes ||
      resolver.AddConv2D(validation::ConvRegistration()) != kTfLiteOk ||
      resolver.AddDepthwiseConv2D(validation::DepthwiseRegistration()) != kTfLiteOk ||
      resolver.AddMean(validation::MeanRegistration()) != kTfLiteOk ||
      resolver.AddFullyConnected(validation::FullyConnectedRegistration()) != kTfLiteOk ||
      resolver.AddLogistic(validation::LogisticRegistration()) != kTfLiteOk)
    Stop("model/resolver setup failed");
  static tflite::RecordingMicroInterpreter interpreter(model, resolver, arena, kArenaSize);
  if (interpreter.AllocateTensors() != kTfLiteOk) Stop("AllocateTensors failed");
  TfLiteTensor* input = interpreter.input(0);
  if (input == nullptr || input->type != kTfLiteInt8 || input->bytes != 53 * 40)
    Stop("unexpected input");

#if defined(CH582F_VALIDATION_SIZE_BASELINE) || defined(CH582F_VALIDATION_SIZE_OPTIMIZED)
  while (true) {
    FillInput(*input, 0);
    const auto ticks = Invoke(interpreter, validation::KernelSet::kBaseline);
    MicroPrintf("validation_resource_invoke,%lu", Micros(ticks));
    interpreter.GetMicroAllocator().PrintAllocations();
    mDelaymS(1000);
  }
#else
  while (true) {
    if (!CDC_IsReady()) { mDelaymS(100); continue; }
    MicroPrintf("validation_begin,%u,%u,%u", kPatterns, kNodes,
                static_cast<unsigned>(tflite::ticks_per_second()));
    CheckAllNodes(interpreter, *input);
    Benchmark(interpreter, *input);
    MicroPrintf("validation_memory,baseline,%u,%u", kArenaSize,
                static_cast<unsigned>(interpreter.arena_used_bytes()));
    interpreter.GetMicroAllocator().PrintAllocations();
    MicroPrintf("validation_memory,optimized,%u,%u", kArenaSize,
                static_cast<unsigned>(interpreter.arena_used_bytes()));
    interpreter.GetMicroAllocator().PrintAllocations();
    MicroPrintf("validation_end,pass");
    mDelaymS(5000);
  }
#endif
}
