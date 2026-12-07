#include <stdint.h>

#include "models/test_model/model_int8_data.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_log.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/micro_time.h"
#include "tensorflow/lite/micro/recording_micro_interpreter.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"

namespace {
using Resolver = tflite::MicroMutableOpResolver<5>;
constexpr int kArenaSize = 16 * 1024;
alignas(16) static uint8_t arena[kArenaSize];
static Resolver resolver;
static tflite::RecordingMicroInterpreter* interpreter;
static bool initialized;
static bool setup_attempted;

bool Setup() {
  if (initialized) return true;
  if (setup_attempted) return false;
  setup_attempted = true;
  if (resolver.AddConv2D() != kTfLiteOk ||
      resolver.AddDepthwiseConv2D() != kTfLiteOk ||
      resolver.AddMean() != kTfLiteOk ||
      resolver.AddFullyConnected() != kTfLiteOk ||
      resolver.AddLogistic() != kTfLiteOk) {
    return false;
  }

  const tflite::Model* model = tflite::GetModel(g_model_int8_data);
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

extern "C" void test_model_check_run(void) {
  if (!Setup()) {
    MicroPrintf("test_model: setup failed");
    return;
  }

  TfLiteTensor* input = interpreter->input(0);
  TfLiteTensor* output = interpreter->output(0);
  if (input == nullptr || output == nullptr) {
    MicroPrintf("test_model: tensor lookup failed");
    return;
  }

  const int8_t input_zero_point =
      static_cast<int8_t>(input->params.zero_point);
  for (int index = 0; index < 53 * 40; ++index) {
    input->data.int8[index] = input_zero_point;
  }

  const uint32_t start = tflite::GetCurrentTimeTicks();
  if (interpreter->Invoke() != kTfLiteOk) {
    MicroPrintf("test_model: invoke failed");
    return;
  }
  const uint32_t elapsed = tflite::GetCurrentTimeTicks() - start;
  const uint32_t elapsed_us = static_cast<uint32_t>(
      (static_cast<uint64_t>(elapsed) * 1000000ULL) /
      tflite::ticks_per_second());

  MicroPrintf("test_model input_zp=%d output=%d output_scale_u=%lu "
              "output_zp=%d time_us=%lu",
              input->params.zero_point, output->data.int8[0],
              static_cast<unsigned long>(output->params.scale * 1000000.0f),
              output->params.zero_point, static_cast<unsigned long>(elapsed_us));
  MicroPrintf("test_model: passed");
}
