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
  if (model->version() != TFLITE_SCHEMA_VERSION ||
      resolver.AddConv2D() != kTfLiteOk ||
      resolver.AddDepthwiseConv2D() != kTfLiteOk ||
      resolver.AddMean() != kTfLiteOk ||
      resolver.AddFullyConnected() != kTfLiteOk ||
      resolver.AddLogistic() != kTfLiteOk) {
    Stop("model setup failed");
  }

  static tflite::RecordingMicroInterpreter interpreter(
      model, resolver, arena, kArenaSize, nullptr,
#ifdef CH582F_MODEL_PROFILE
      &profiler
#else
      nullptr
#endif
  );
  if (interpreter.AllocateTensors() != kTfLiteOk) {
    Stop("tensor allocation failed");
  }
  interpreter.GetMicroAllocator().PrintAllocations();

  TfLiteTensor* input = interpreter.input(0);
  const TfLiteTensor* output = interpreter.output(0);
  if (input == nullptr || output == nullptr || input->type != kTfLiteInt8 ||
      output->type != kTfLiteInt8 || input->bytes == 0 ||
      output->bytes != sizeof(int8_t)) {
    Stop("expected INT8 input and a single INT8 output value");
  }

  while (true) {
    if (CDC_IsReady()) {
      RunInference(interpreter, *input, *output);
    }
    mDelaymS(1000);
  }
}
