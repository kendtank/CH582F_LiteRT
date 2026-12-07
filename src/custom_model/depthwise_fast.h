#ifndef CH582F_DEPTHWISE_FAST_H_
#define CH582F_DEPTHWISE_FAST_H_

#include "pointwise_conv.h"
#include "tensorflow/lite/micro/kernels/depthwise_conv.h"

namespace depthwise_fast {

template <bool Compare>
TfLiteStatus Eval(TfLiteContext* context, TfLiteNode* node) {
  using namespace tflite::micro;
  const auto reference = Register_DEPTHWISE_CONV_2D().invoke;
  if (!pointwise::Matches(*node, 18, 14, 16, 19)) {
    return reference(context, node);
  }
  const auto* input = GetEvalInput(context, node, 0);
  const auto* weights = GetEvalInput(context, node, 1);
  const auto* bias = GetEvalInput(context, node, 2);
  auto* output = GetEvalOutput(context, node, 0);
  const auto& data = *static_cast<const OpDataConv*>(node->user_data);
  const auto params = DepthwiseConvParamsQuantized(
      *static_cast<const TfLiteDepthwiseConvParams*>(node->builtin_data), data);
  constexpr int kHeight = 27;
  constexpr int kWidth = 20;
  constexpr int kChannels = 12;
  constexpr int kOutputHeight = 14;
  constexpr int32_t input_dims[] = {1, kHeight, kWidth, kChannels};
  constexpr int32_t weight_dims[] = {1, 3, 3, kChannels};
  constexpr int32_t output_dims[] = {1, kOutputHeight, kWidth, kChannels};
  if (input->type != kTfLiteInt8 || weights->type != kTfLiteInt8 ||
      bias->type != kTfLiteInt32 || output->type != kTfLiteInt8 ||
      !(GetTensorShape(input) == RuntimeShape(4, input_dims)) ||
      !(GetTensorShape(weights) == RuntimeShape(4, weight_dims)) ||
      GetTensorShape(bias).FlatSize() != kChannels ||
      !(GetTensorShape(output) == RuntimeShape(4, output_dims)) ||
      params.stride_height != 2 || params.stride_width != 1 ||
      params.dilation_height_factor != 1 || params.dilation_width_factor != 1 ||
      params.padding_values.height != 1 || params.padding_values.width != 1 ||
      params.depth_multiplier != 1 || params.weights_offset != 0) {
    if constexpr (Compare) {
      MicroPrintf("conv_check: node 1 did not meet fast path conditions");
      return kTfLiteError;
    }
    return reference(context, node);
  }
  if constexpr (Compare) {
    const auto status = reference(context, node);
    if (status != kTfLiteOk) return status;
  }

  const auto* input_data = GetTensorData<int8_t>(input);
  const auto* weight_data = GetTensorData<int8_t>(weights);
  const auto* bias_data = GetTensorData<int32_t>(bias);
  auto* output_data = GetTensorData<int8_t>(output);
  int max_abs_diff = 0;
  for (int y = 0; y < kOutputHeight; ++y) {
    const int origin_y = 2 * y - 1;
    const int first_y = std::max(0, -origin_y);
    const int end_y = std::min(3, kHeight - origin_y);
    for (int x = 0; x < kWidth; ++x) {
      const int origin_x = x - 1;
      const int first_x = std::max(0, -origin_x);
      const int end_x = std::min(3, kWidth - origin_x);
      int32_t sums[kChannels] = {};
      // Clip the window once per pixel, then traverse contiguous channels.
      for (int ky = first_y; ky < end_y; ++ky) {
        for (int kx = first_x; kx < end_x; ++kx) {
          const auto* pixel = input_data +
              ((origin_y + ky) * kWidth + origin_x + kx) * kChannels;
          const auto* kernel = weight_data + (ky * 3 + kx) * kChannels;
          for (int channel = 0; channel < kChannels; ++channel) {
            sums[channel] += kernel[channel] * (pixel[channel] + params.input_offset);
          }
        }
      }
      for (int channel = 0; channel < kChannels; ++channel) {
        int32_t acc = tflite::MultiplyByQuantizedMultiplier(
            sums[channel] + bias_data[channel],
            data.per_channel_output_multiplier[channel],
            data.per_channel_output_shift[channel]);
        acc += params.output_offset;
        acc = std::max(acc, params.quantized_activation_min);
        acc = std::min(acc, params.quantized_activation_max);
        const int index = (y * kWidth + x) * kChannels + channel;
        if constexpr (Compare) {
          const int diff = acc - output_data[index];
          max_abs_diff = std::max(max_abs_diff, diff < 0 ? -diff : diff);
        } else {
          output_data[index] = static_cast<int8_t>(acc);
        }
      }
    }
  }
  if constexpr (Compare) {
    MicroPrintf("conv_check node=1 elements=%d max_abs_diff=%d",
                kOutputHeight * kWidth * kChannels, max_abs_diff);
    if (max_abs_diff != 0) return kTfLiteError;
    pointwise::checked = true;
  }
  return kTfLiteOk;
}

inline TFLMRegistration Registration() {
  auto registration = tflite::Register_DEPTHWISE_CONV_2D();
  registration.invoke = Eval<CH582F_POINTWISE_MODE == 2>;
  return registration;
}

}  // namespace depthwise_fast

#endif  // CH582F_DEPTHWISE_FAST_H_
