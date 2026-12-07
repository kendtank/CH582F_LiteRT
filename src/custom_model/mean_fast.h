#ifndef CH582F_MEAN_FAST_H_
#define CH582F_MEAN_FAST_H_

#include "tensorflow/lite/micro/kernels/internal/common.h"
#include "tensorflow/lite/micro/kernels/kernel_util.h"
#include "tensorflow/lite/micro/kernels/reduce.h"

namespace mean_fast {

inline bool checked = false;

template <bool Compare>
TfLiteStatus Eval(TfLiteContext* context, TfLiteNode* node) {
  using namespace tflite::micro;
  const auto reference = tflite::Register_MEAN().invoke;
  if (node->inputs->size != 2 || node->outputs->size != 1 ||
      node->inputs->data[0] != 24 || node->inputs->data[1] != 1 ||
      node->outputs->data[0] != 25) {
    return reference(context, node);
  }

  constexpr int kChannels = 48;
  constexpr int kPixels = 4 * 5;
  constexpr int32_t kInputDims[] = {1, 4, 5, kChannels};
  constexpr int32_t kAxisDims[] = {2};
  constexpr int32_t kOutputDims[] = {1, kChannels};
  const auto* input = GetEvalInput(context, node, kReduceInputTensor);
  const auto* axis = GetEvalInput(context, node, kReduceAxisTensor);
  auto* output = GetEvalOutput(context, node, kReduceOutputTensor);
  const auto& data = *static_cast<const OpDataReduce*>(node->user_data);
  const auto& params = *static_cast<const TfLiteReducerParams*>(node->builtin_data);
  if (input->type != kTfLiteInt8 || axis->type != kTfLiteInt32 ||
      output->type != kTfLiteInt8 || params.keep_dims ||
      !(GetTensorShape(input) == RuntimeShape(4, kInputDims)) ||
      !(GetTensorShape(axis) == RuntimeShape(1, kAxisDims)) ||
      !(GetTensorShape(output) == RuntimeShape(2, kOutputDims)) ||
      GetTensorData<int32_t>(axis)[0] != 1 ||
      GetTensorData<int32_t>(axis)[1] != 2 || data.shift < -31) {
    if constexpr (Compare) {
      MicroPrintf("mean_check: node 7 did not meet fast path conditions");
      return kTfLiteError;
    }
    return reference(context, node);
  }
  if constexpr (Compare) {
    const auto status = reference(context, node);
    if (status != kTfLiteOk) return status;
  }

  // Reuse the reference kernel's accumulator scratch buffer.
  auto* sums = static_cast<int32_t*>(
      context->GetScratchBuffer(context, data.scratch_accumulator_idx));
  std::fill_n(sums, kChannels, 0);
  const auto* pixel = GetTensorData<int8_t>(input);
  for (int i = 0; i < kPixels; ++i, pixel += kChannels) {
    for (int channel = 0; channel < kChannels; ++channel) {
      sums[channel] += pixel[channel];
    }
  }

  // Same multiplier adjustment as QuantizedMeanOrSum for 20 samples.
  constexpr int kFloorLog2Pixels = 4;
  const int shift = std::min(kFloorLog2Pixels, 31 + data.shift);
  const auto multiplier = static_cast<int32_t>(
      (static_cast<int64_t>(data.multiplier) << shift) / kPixels);
  auto* output_data = GetTensorData<int8_t>(output);
  int max_abs_diff = 0;
  for (int channel = 0; channel < kChannels; ++channel) {
    const int32_t shifted_sum = sums[channel] - data.input_zp * kPixels;
    const int32_t scaled = tflite::MultiplyByQuantizedMultiplier(
        shifted_sum, multiplier, data.shift - shift) + data.output_zp;
    const int32_t value = std::clamp<int32_t>(scaled, -128, 127);
    if constexpr (Compare) {
      const int diff = value - output_data[channel];
      max_abs_diff = std::max(max_abs_diff, diff < 0 ? -diff : diff);
    } else {
      output_data[channel] = static_cast<int8_t>(value);
    }
  }
  if constexpr (Compare) {
    MicroPrintf("mean_check node=7 elements=%d max_abs_diff=%d", kChannels,
                max_abs_diff);
    if (max_abs_diff != 0) return kTfLiteError;
    checked = true;
  }
  return kTfLiteOk;
}

inline TFLMRegistration Registration() {
  auto registration = tflite::Register_MEAN();
  registration.invoke = Eval<CH582F_MEAN_NODE7 == 2>;
  return registration;
}

}  // namespace mean_fast

#endif  // CH582F_MEAN_FAST_H_
