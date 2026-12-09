#ifndef CH582F_DEPTHWISE_FAST_H_
#define CH582F_DEPTHWISE_FAST_H_

#include "pointwise_conv.h"
#include "tensorflow/lite/micro/kernels/depthwise_conv.h"

namespace depthwise_fast {

inline unsigned checked_nodes = 0;
#if defined(CH582F_CONV_C2)
inline constexpr unsigned kExpectedChecks = (1u << 1) | (1u << 3) | (1u << 5);
#elif defined(CH582F_DEPTHWISE_ALL)
inline constexpr unsigned kExpectedChecks = (1u << 3) | (1u << 5);
#else
inline constexpr unsigned kExpectedChecks = 1u << 1;
#endif

template <bool Compare, int Node, int kHeight, int kWidth, int kChannels,
          int kStrideWidth>
TfLiteStatus EvalNode(TfLiteContext* context, TfLiteNode* node) {
  using namespace tflite::micro;
  const auto reference = Register_DEPTHWISE_CONV_2D().invoke;
  const auto* input = GetEvalInput(context, node, 0);
  const auto* weights = GetEvalInput(context, node, 1);
  const auto* bias = GetEvalInput(context, node, 2);
  auto* output = GetEvalOutput(context, node, 0);
  const auto& data = *static_cast<const OpDataConv*>(node->user_data);
  const auto params = DepthwiseConvParamsQuantized(
      *static_cast<const TfLiteDepthwiseConvParams*>(node->builtin_data), data);
  constexpr int kOutputHeight = (kHeight + 1) / 2;
  constexpr int kOutputWidth = (kWidth + kStrideWidth - 1) / kStrideWidth;
  constexpr int kPadTop = ((kOutputHeight - 1) * 2 + 3 - kHeight) / 2;
  constexpr int kPadLeft = ((kOutputWidth - 1) * kStrideWidth + 3 - kWidth) / 2;
  constexpr int32_t input_dims[] = {1, kHeight, kWidth, kChannels};
  constexpr int32_t weight_dims[] = {1, 3, 3, kChannels};
  constexpr int32_t output_dims[] = {1, kOutputHeight, kOutputWidth, kChannels};
  if (input->type != kTfLiteInt8 || weights->type != kTfLiteInt8 ||
      bias->type != kTfLiteInt32 || output->type != kTfLiteInt8 ||
      !(GetTensorShape(input) == RuntimeShape(4, input_dims)) ||
      !(GetTensorShape(weights) == RuntimeShape(4, weight_dims)) ||
      GetTensorShape(bias).FlatSize() != kChannels ||
      !(GetTensorShape(output) == RuntimeShape(4, output_dims)) ||
      params.stride_height != 2 || params.stride_width != kStrideWidth ||
      params.dilation_height_factor != 1 || params.dilation_width_factor != 1 ||
      params.padding_values.height != kPadTop ||
      params.padding_values.width != kPadLeft ||
      params.depth_multiplier != 1 || params.weights_offset != 0) {
    if constexpr (Compare) {
      MicroPrintf("conv_check: node %d did not meet fast path conditions", Node);
      return kTfLiteError;
    }
#ifdef CH582F_CONV_C2
    MicroPrintf("conv_c2: node %d did not meet fast path conditions", Node);
    return kTfLiteError;
#else
    return reference(context, node);
#endif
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
#ifdef CH582F_CONV_C2
  static_assert(kChannels % 2 == 0);
  // For a full window, distribute the input zero point across the weights
  // once per channel. Padded pixels use the clipped path below.
  int32_t correction[kChannels] = {};
  for (int tap = 0; tap < 9; ++tap) {
    for (int ch = 0; ch < kChannels; ++ch) {
      correction[ch] += weight_data[tap * kChannels + ch];
    }
  }
  for (auto& value : correction) value *= params.input_offset;
#endif
  for (int y = 0; y < kOutputHeight; ++y) {
    const int origin_y = 2 * y - kPadTop;
    const int first_y = std::max(0, -origin_y);
    const int end_y = std::min(3, kHeight - origin_y);
    for (int x = 0; x < kOutputWidth; ++x) {
      const int origin_x = x * kStrideWidth - kPadLeft;
      const int first_x = std::max(0, -origin_x);
      const int end_x = std::min(3, kWidth - origin_x);
#ifdef CH582F_CONV_C2
      if (first_y == 0 && end_y == 3 && first_x == 0 && end_x == 3) {
        constexpr int kRow = kWidth * kChannels;
        const auto* patch = input_data + (origin_y * kWidth + origin_x) * kChannels;
        auto* result = output_data + (y * kOutputWidth + x) * kChannels;
        const auto finish = [&](int ch, int32_t sum, int output_index) {
          int32_t acc = tflite::MultiplyByQuantizedMultiplier(
              sum + bias_data[ch], data.per_channel_output_multiplier[ch],
              data.per_channel_output_shift[ch]);
          acc += params.output_offset;
          acc = std::max(acc, params.quantized_activation_min);
          acc = std::min(acc, params.quantized_activation_max);
          if constexpr (Compare) {
            const int diff = acc - result[output_index];
            max_abs_diff = std::max(max_abs_diff, diff < 0 ? -diff : diff);
          } else {
            result[output_index] = static_cast<int8_t>(acc);
          }
        };
#ifdef CH582F_DEPTHWISE_SPATIAL_PAIR
        static_assert(kStrideWidth == 1 || kStrideWidth == 2);
        // The first window is in bounds. Pair only with another full window.
        if (x + 1 < kOutputWidth && origin_x + kStrideWidth + 2 < kWidth) {
          for (int ch = 0; ch < kChannels; ++ch) {
            const auto* in = patch + ch;
            const auto* w = weight_data + ch;
            int32_t left = correction[ch];
            int32_t right = left;
            const auto row = [&](int input_row, int weight_row) {
              const auto* p = in + input_row;
              const auto* f = w + weight_row;
              const int32_t w0 = f[0];
              const int32_t w1 = f[kChannels];
              const int32_t w2 = f[2 * kChannels];
              const int32_t v1 = p[kChannels];
              const int32_t v2 = p[2 * kChannels];
              left += p[0] * w0 + v1 * w1 + v2 * w2;
              if constexpr (kStrideWidth == 1) {
                right += v1 * w0 + v2 * w1 + p[3 * kChannels] * w2;
              } else {
                right += v2 * w0 + p[3 * kChannels] * w1 +
                         p[4 * kChannels] * w2;
              }
            };
            row(0, 0);
            row(kRow, 3 * kChannels);
            row(2 * kRow, 6 * kChannels);
            finish(ch, left, ch);
            finish(ch, right, kChannels + ch);
          }
          ++x;
          continue;
        }
#endif
        // Keep two sums in registers for all nine taps instead of updating an
        // array of partial sums after every tap.
        for (int ch = 0; ch < kChannels; ch += 2) {
          const auto* in = patch + ch;
          const auto* w = weight_data + ch;
          int32_t acc0 = correction[ch];
          int32_t acc1 = correction[ch + 1];
          const auto tap = [&](int input_offset, int weight_offset) {
            acc0 += in[input_offset] * w[weight_offset];
            acc1 += in[input_offset + 1] * w[weight_offset + 1];
          };
          tap(0, 0);
          tap(kChannels, kChannels);
          tap(2 * kChannels, 2 * kChannels);
          tap(kRow, 3 * kChannels);
          tap(kRow + kChannels, 4 * kChannels);
          tap(kRow + 2 * kChannels, 5 * kChannels);
          tap(2 * kRow, 6 * kChannels);
          tap(2 * kRow + kChannels, 7 * kChannels);
          tap(2 * kRow + 2 * kChannels, 8 * kChannels);
          finish(ch, acc0, ch);
          finish(ch + 1, acc1, ch + 1);
        }
        continue;
      }
#endif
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
        const int index = (y * kOutputWidth + x) * kChannels + channel;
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
    MicroPrintf("conv_check node=%d elements=%d max_abs_diff=%d", Node,
                kOutputHeight * kOutputWidth * kChannels, max_abs_diff);
    if (max_abs_diff != 0) return kTfLiteError;
    checked_nodes |= 1u << Node;
  }
  return kTfLiteOk;
}

template <bool Compare>
TfLiteStatus Eval(TfLiteContext* context, TfLiteNode* node) {
#ifdef CH582F_DEPTHWISE_ALL
  if (pointwise::Matches(*node, 20, 10, 12, 21)) {
    return EvalNode<Compare, 3, 14, 20, 24, 2>(context, node);
  }
  if (pointwise::Matches(*node, 22, 6, 8, 23)) {
    return EvalNode<Compare, 5, 7, 10, 32, 2>(context, node);
  }
#endif
#if defined(CH582F_DEPTHWISE_ALL) && !defined(CH582F_CONV_C2)
  constexpr bool kCompareNode1 = false;
#else
  constexpr bool kCompareNode1 = Compare;
#endif
  if (pointwise::Matches(*node, 18, 14, 16, 19)) {
    return EvalNode<kCompareNode1, 1, 27, 20, 12, 1>(context, node);
  }
#ifdef CH582F_CONV_C2
  MicroPrintf("conv_c2: unsupported DEPTHWISE_CONV_2D node");
  return kTfLiteError;
#else
  return tflite::Register_DEPTHWISE_CONV_2D().invoke(context, node);
#endif
}

inline TFLMRegistration Registration() {
  auto registration = tflite::Register_DEPTHWISE_CONV_2D();
  registration.invoke = Eval<CH582F_POINTWISE_MODE == 2>;
  return registration;
}

}  // namespace depthwise_fast

#endif  // CH582F_DEPTHWISE_FAST_H_
