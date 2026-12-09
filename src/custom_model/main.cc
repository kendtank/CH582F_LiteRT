#include <stdint.h>
#include <string.h>

extern "C" {
#include "CH58x_common.h"
#include "platform/ch582f/usb_cdc.h"
}

// The SDK defines min/max macros that conflict with C++ headers.
#undef min
#undef max

#include "models/test_model/model_int8_data.h"
#include "tensorflow/lite/micro/micro_log.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/micro_time.h"
#include "tensorflow/lite/micro/recording_micro_interpreter.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"
#include "tensorflow/lite/micro/system_setup.h"

#ifdef CH582F_MODEL_PROFILE
#include "operator_profiler.h"
#endif

#ifdef CH582F_POINTWISE_MODE
#include "pointwise_conv.h"
#endif
#ifdef CH582F_DEPTHWISE_NODE1
#include "depthwise_fast.h"
#endif

#ifdef CH582F_MEAN_NODE7
#include "mean_fast.h"
#endif

#ifdef CH582F_FC_NODES
#include "fully_connected_fast.h"
#endif

#ifdef CH582F_AB_VARIANT
#include "ab/benchmark.h"
#endif

namespace {
#ifdef CH582F_MODEL_PROFILE
OperatorProfiler profiler;
#endif

using Resolver = tflite::MicroMutableOpResolver<5>;
constexpr int kArenaSize = 16 * 1024;
alignas(16) uint8_t arena[kArenaSize];

[[noreturn]] void Stop(const char* message) {
  while (true) {
    MicroPrintf("test_model: %s", message);
    mDelaymS(1000);
  }
}

#ifndef CH582F_AB_VARIANT
void RunInference(tflite::RecordingMicroInterpreter& interpreter,
                  TfLiteTensor& input, const TfLiteTensor& output) {
  // The INT8 zero point represents a real-valued zero.
  memset(input.data.int8, static_cast<uint8_t>(input.params.zero_point),
         input.bytes);

#ifdef CH582F_MODEL_PROFILE
  profiler.Reset();
#endif
  const uint32_t start = tflite::GetCurrentTimeTicks();
  if (interpreter.Invoke() != kTfLiteOk) {
    MicroPrintf("test_model: invoke failed");
    return;
  }
  const uint32_t elapsed = tflite::GetCurrentTimeTicks() - start;
  const uint32_t elapsed_us = static_cast<uint32_t>(
      (static_cast<uint64_t>(elapsed) * 1000000ULL) /
      tflite::ticks_per_second());

  MicroPrintf("test_model input_zp=%d output=%d output_scale_u=%lu "
              "output_zp=%d time_us=%lu",
              input.params.zero_point, output.data.int8[0],
              static_cast<unsigned long>(output.params.scale * 1000000.0f),
              output.params.zero_point, static_cast<unsigned long>(elapsed_us));
  MicroPrintf("test_model: passed");
#ifdef CH582F_MODEL_PROFILE
  static unsigned long run = 0;
  const auto* subgraph = tflite::GetModel(g_model_int8_data)->subgraphs()->Get(0);
  profiler.Log(++run, elapsed, subgraph->operators()->size());
#endif
}
#endif
}  // namespace

int main() {
  SetSysClock(CLK_SOURCE_PLL_60MHz);
  CDC_Init();
  tflite::InitializeTarget();

  while (!CDC_IsReady()) {
    mDelaymS(100);
  }

  const tflite::Model* model = tflite::GetModel(g_model_int8_data);
  static Resolver resolver;
#ifdef CH582F_POINTWISE_MODE
  const auto conv = pointwise::Registration();
#else
  const auto conv = tflite::Register_CONV_2D();
#endif
#ifdef CH582F_DEPTHWISE_NODE1
  const auto depthwise = depthwise_fast::Registration();
#else
  const auto depthwise = tflite::Register_DEPTHWISE_CONV_2D();
#endif
#ifdef CH582F_MEAN_NODE7
  const auto mean = mean_fast::Registration();
#else
  const auto mean = tflite::Register_MEAN();
#endif
#ifdef CH582F_FC_NODES
  const auto fully_connected = fully_connected_fast::Registration();
#else
  const auto fully_connected = tflite::Register_FULLY_CONNECTED();
#endif
  if (model->version() != TFLITE_SCHEMA_VERSION ||
      resolver.AddConv2D(conv) != kTfLiteOk ||
      resolver.AddDepthwiseConv2D(depthwise) != kTfLiteOk ||
      resolver.AddMean(mean) != kTfLiteOk ||
      resolver.AddFullyConnected(fully_connected) != kTfLiteOk ||
      resolver.AddLogistic() != kTfLiteOk) {
    Stop("model setup failed");
  }

#if CH582F_AB_TRACE
  static ab::TensorTrace trace;
  using Interpreter = ab::TraceInterpreter;
#else
  using Interpreter = tflite::RecordingMicroInterpreter;
#endif
  static Interpreter interpreter(
      model, resolver, arena, kArenaSize, nullptr,
#ifdef CH582F_MODEL_PROFILE
      &profiler
#elif CH582F_AB_TRACE
      &trace
#else
      nullptr
#endif
  );
  if (interpreter.AllocateTensors() != kTfLiteOk) {
    Stop("tensor allocation failed");
  }
#ifndef CH582F_AB_VARIANT
  interpreter.GetMicroAllocator().PrintAllocations();
#endif

  TfLiteTensor* input = interpreter.input(0);
  const TfLiteTensor* output = interpreter.output(0);
  if (input == nullptr || output == nullptr || input->type != kTfLiteInt8 ||
      output->type != kTfLiteInt8 || input->bytes == 0 ||
      output->bytes != sizeof(int8_t)) {
    Stop("expected INT8 input and a single INT8 output value");
  }

#if CH582F_POINTWISE_MODE == 2 || CH582F_MEAN_NODE7 == 2 || CH582F_FC_NODES == 2
  for (unsigned pattern = 0; pattern < 4; ++pattern) {
    uint32_t seed = 1234;
    for (size_t i = 0; i < input->bytes; ++i) {
      seed = seed * 1664525u + 1013904223u;
      const int value = pattern == 0 ? input->params.zero_point
                       : pattern == 1 ? static_cast<int>(seed >> 24) - 128
                       : pattern == 2 ? -128 : 127;
      input->data.int8[i] = static_cast<int8_t>(value);
    }
#if CH582F_FC_NODES == 2
    MicroPrintf("fc_check pattern=%u", pattern);
    fully_connected_fast::checked_nodes = 0;
    if (interpreter.Invoke() != kTfLiteOk ||
        fully_connected_fast::checked_nodes != fully_connected_fast::kExpectedChecks) {
      Stop("fc_check failed");
    }
#elif CH582F_MEAN_NODE7 == 2
    MicroPrintf("mean_check pattern=%u", pattern);
    mean_fast::checked = false;
    if (interpreter.Invoke() != kTfLiteOk || !mean_fast::checked) {
      Stop("mean_check failed");
    }
#else
    MicroPrintf("conv_check pattern=%u", pattern);
#if defined(CH582F_CONV_C2)
    pointwise::checked_nodes = 0;
    depthwise_fast::checked_nodes = 0;
    if (interpreter.Invoke() != kTfLiteOk ||
        pointwise::checked_nodes != pointwise::kExpectedChecks ||
        depthwise_fast::checked_nodes != depthwise_fast::kExpectedChecks) {
#elif defined(CH582F_DEPTHWISE_NODE1)
    depthwise_fast::checked_nodes = 0;
    if (interpreter.Invoke() != kTfLiteOk ||
        depthwise_fast::checked_nodes != depthwise_fast::kExpectedChecks) {
#else
    pointwise::checked = false;
    if (interpreter.Invoke() != kTfLiteOk || !pointwise::checked) {
#endif
      Stop("conv_check failed");
    }
#endif
  }
#if CH582F_FC_NODES == 2
  Stop("fc_check: all patterns passed");
#elif CH582F_MEAN_NODE7 == 2
  Stop("mean_check: all patterns passed");
#else
  Stop("conv_check: all patterns passed");
#endif
#endif

#ifdef CH582F_AB_VARIANT
  while (true) {
    mDelaymS(5000);
    if (!CDC_IsReady()) continue;
    interpreter.GetMicroAllocator().PrintAllocations();
#if CH582F_AB_TRACE
    ab::Run(interpreter, *input, *output, model, trace);
#else
    ab::Run(interpreter, *input, *output);
#endif
  }
#else
  while (true) {
    if (CDC_IsReady()) {
      RunInference(interpreter, *input, *output);
    }
    mDelaymS(1000);
  }
#endif
}
