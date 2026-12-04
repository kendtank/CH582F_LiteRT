#include <math.h>
#include <stdint.h>

#include "models/hello_world_float_model_data.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_log.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/micro_time.h"
#include "tensorflow/lite/micro/recording_micro_interpreter.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"

namespace {
using Resolver = tflite::MicroMutableOpResolver<1>;
// RecordingMicroAllocator needs extra space for its accounting metadata.
constexpr int kArenaSize = 4096;
alignas(16) static uint8_t arena[kArenaSize];
static Resolver resolver;
static tflite::RecordingMicroInterpreter* interpreter;
static bool initialized;

bool Setup() {
  if (initialized) return true;
  if (resolver.AddFullyConnected() != kTfLiteOk) return false;
  const tflite::Model* model = tflite::GetModel(g_hello_world_float_model_data);
  if (model->version() != TFLITE_SCHEMA_VERSION) return false;
  static tflite::RecordingMicroInterpreter instance(model, resolver, arena,
                                                   kArenaSize);
  interpreter = &instance;
  if (interpreter->AllocateTensors() != kTfLiteOk) return false;
  interpreter->GetMicroAllocator().PrintAllocations();
  initialized = true;
  return true;
}
}  // namespace

extern "C" void hello_world_check_run(void) {
  static const float inputs[] = {0.0f, 1.0f, 3.0f, 5.0f};
  if (!Setup()) {
    MicroPrintf("hello_world: setup failed");
    return;
  }
  for (float x : inputs) {
    const uint32_t start = tflite::GetCurrentTimeTicks();
    interpreter->input(0)->data.f[0] = x;
    if (interpreter->Invoke() != kTfLiteOk) {
      MicroPrintf("hello_world: invoke failed");
      return;
    }
    const float y = interpreter->output(0)->data.f[0];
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
