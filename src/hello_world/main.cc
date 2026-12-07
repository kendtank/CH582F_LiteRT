#include <math.h>
#include <stdint.h>

extern "C" {
#include "CH58x_common.h"
#include "platform/ch582f/usb_cdc.h"
}

// The SDK defines min/max macros that conflict with C++ headers.
#undef min
#undef max

#include "models/hello_world_float_model_data.h"
#include "tensorflow/lite/micro/micro_log.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/micro_time.h"
#include "tensorflow/lite/micro/recording_micro_interpreter.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"
#include "tensorflow/lite/micro/system_setup.h"

namespace {
using Resolver = tflite::MicroMutableOpResolver<1>;
// RecordingMicroAllocator needs extra space for its accounting metadata.
constexpr int kArenaSize = 4096;
alignas(16) uint8_t arena[kArenaSize];

[[noreturn]] void Stop(const char* message) {
  MicroPrintf("hello_world: %s", message);
  while (true) {
    mDelaymS(1000);
  }
}

void RunInference(tflite::RecordingMicroInterpreter& interpreter) {
  constexpr float inputs[] = {0.0f, 1.0f, 3.0f, 5.0f};
  for (float x : inputs) {
    const uint32_t start = tflite::GetCurrentTimeTicks();
    interpreter.input(0)->data.f[0] = x;
    if (interpreter.Invoke() != kTfLiteOk) {
      MicroPrintf("hello_world: invoke failed");
      return;
    }
    const float y = interpreter.output(0)->data.f[0];
    const uint32_t elapsed = tflite::GetCurrentTimeTicks() - start;
    const uint32_t elapsed_us = static_cast<uint32_t>(
        (static_cast<uint64_t>(elapsed) * 1000000ULL) /
        tflite::ticks_per_second());
    const float error = fabsf(sinf(x) - y);
    MicroPrintf("hello_world x=%d y_milli=%d error_milli=%d time_us=%lu",
                (int)(x * 1000.0f), (int)(y * 1000.0f),
                (int)(error * 1000.0f),
                (unsigned long)elapsed_us);
    if (error > 0.05f) {
      MicroPrintf("hello_world: accuracy failed");
      return;
    }
  }
  MicroPrintf("hello_world: passed");
}
}  // namespace

int main() {
  SetSysClock(CLK_SOURCE_PLL_60MHz);
  CDC_Init();
  tflite::InitializeTarget();

  while (!CDC_IsReady()) {
    mDelaymS(100);
  }

  const tflite::Model* model = tflite::GetModel(g_hello_world_float_model_data);
  static Resolver resolver;
  if (model->version() != TFLITE_SCHEMA_VERSION ||
      resolver.AddFullyConnected() != kTfLiteOk) {
    Stop("model setup failed");
  }

  static tflite::RecordingMicroInterpreter interpreter(model, resolver, arena,
                                                        kArenaSize);
  if (interpreter.AllocateTensors() != kTfLiteOk) {
    Stop("tensor allocation failed");
  }
  interpreter.GetMicroAllocator().PrintAllocations();

  while (true) {
    if (CDC_IsReady()) {
      RunInference(interpreter);
    }
    mDelaymS(1000);
  }
}
