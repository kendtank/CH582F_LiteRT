#ifndef CH582F_POINTWISE_CONV_H_
#define CH582F_POINTWISE_CONV_H_

#include "tensorflow/lite/micro/kernels/conv.h"
#include "tensorflow/lite/micro/kernels/internal/common.h"
#include "tensorflow/lite/micro/kernels/kernel_util.h"
#include "tensorflow/lite/micro/micro_log.h"

namespace pointwise {

inline bool checked = false;

inline bool Matches(const TfLiteNode& node, int input, int weights, int bias,
                    int output) {
  return node.inputs->size == 3 && node.outputs->size == 1 &&
         node.inputs->data[0] == input && node.inputs->data[1] == weights &&
         node.inputs->data[2] == bias && node.outputs->data[0] == output;
}

// NHWC input with one channel. The interior needs no bounds checks.
inline int32_t StemDot(const int8_t* input, const int8_t* weights, int y,
                       int x, int32_t offset) {
  constexpr int kHeight = 53;
  constexpr int kWidth = 40;
  int32_t sum = 0;
  if (y >= 0 && y + 2 < kHeight && x >= 0 && x + 2 < kWidth) {
    const auto* row = input + y * kWidth + x;
    for (int ky = 0; ky < 3; ++ky) {
      const auto* input_row = row + ky * kWidth;
      sum += weights[3 * ky] * (input_row[0] + offset);
      sum += weights[3 * ky + 1] * (input_row[1] + offset);
      sum += weights[3 * ky + 2] * (input_row[2] + offset);
    }
  } else {
    for (int ky = 0; ky < 3; ++ky) {
      if (y + ky < 0 || y + ky >= kHeight) continue;
      for (int kx = 0; kx < 3; ++kx) {
        if (x + kx < 0 || x + kx >= kWidth) continue;
        sum += weights[3 * ky + kx] *
               (input[(y + ky) * kWidth + x + kx] + offset);
      }
    }
  }
  return sum;
}

template <int Node, int kInputDepth, int kOutputDepth, bool Compare>
TfLiteStatus EvalConv(TfLiteContext* context, TfLiteNode* node) {
  using namespace tflite::micro;
  const auto reference = Register_CONV_2D().invoke;

  const auto* input = GetEvalInput(context, node, kConvInputTensor);
  const auto* weights = GetEvalInput(context, node, kConvWeightsTensor);
  const auto* bias = GetEvalInput(context, node, kConvBiasTensor);
  auto* output = GetEvalOutput(context, node, kConvOutputTensor);
  const auto& data = *static_cast<const OpDataConv*>(node->user_data);
  const auto params = ConvParamsQuantized(
      *static_cast<const TfLiteConvParams*>(node->builtin_data), data);
  const auto in = GetTensorShape(input);
  const auto filter = GetTensorShape(weights);
  const auto out = GetTensorShape(output);
  constexpr bool kStem = Node == 0;
  constexpr int kWindow = kStem ? 3 : 1;
  constexpr int kStride = kStem ? 2 : 1;
  const bool valid_ranks = in.DimensionsCount() == 4 &&
                           filter.DimensionsCount() == 4 &&
                           out.DimensionsCount() == 4;
  if (input->type != kTfLiteInt8 || weights->type != kTfLiteInt8 ||
      bias->type != kTfLiteInt32 || output->type != kTfLiteInt8 ||
      !valid_ranks || GetTensorShape(bias).FlatSize() != kOutputDepth ||
      in.Dims(3) != kInputDepth || out.Dims(3) != kOutputDepth ||
      filter.Dims(0) != kOutputDepth || filter.Dims(1) != kWindow ||
      filter.Dims(2) != kWindow || filter.Dims(3) != kInputDepth ||
      in.Dims(0) != out.Dims(0) ||
      (kStem ? (in.Dims(0) != 1 || in.Dims(1) != 53 || in.Dims(2) != 40 ||
                out.Dims(1) != 27 || out.Dims(2) != 20)
             : (in.Dims(1) != out.Dims(1) || in.Dims(2) != out.Dims(2))) ||
      params.stride_height != kStride || params.stride_width != kStride ||
      params.dilation_height_factor != 1 || params.dilation_width_factor != 1 ||
      params.padding_values.height != (kStem ? 1 : 0) ||
      params.padding_values.width != 0 || params.weights_offset != 0) {
    if constexpr (Compare) {
      MicroPrintf("conv_check: node %d did not meet fast path conditions",
                  Node);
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
  const int pixels = out.Dims(0) * out.Dims(1) * out.Dims(2);
  int max_abs_diff = 0;
  for (int pixel = 0; pixel < pixels; ++pixel) {
    for (int channel = 0; channel < kOutputDepth; ++channel) {
      int32_t acc = 0;
      if constexpr (kStem) {
        acc = StemDot(input_data, weight_data + channel * 9,
                      2 * (pixel / 20) - 1, 2 * (pixel % 20),
                      params.input_offset);
      } else {
        const auto* input_pixel = input_data + pixel * kInputDepth;
        const auto* weight_row = weight_data + channel * kInputDepth;
        for (int i = 0; i < kInputDepth; ++i) {
          acc += weight_row[i] * (input_pixel[i] + params.input_offset);
        }
      }
      acc += bias_data[channel];
      acc = tflite::MultiplyByQuantizedMultiplier(
          acc, data.per_channel_output_multiplier[channel],
          data.per_channel_output_shift[channel]);
      acc += params.output_offset;
      acc = std::max(acc, params.quantized_activation_min);
      acc = std::min(acc, params.quantized_activation_max);
      const int index = pixel * kOutputDepth + channel;
      if constexpr (Compare) {
        const int diff = acc - output_data[index];
        max_abs_diff = std::max(max_abs_diff, diff < 0 ? -diff : diff);
      } else {
        output_data[index] = static_cast<int8_t>(acc);
      }
    }
  }
  if constexpr (Compare) {
    MicroPrintf("conv_check node=%d elements=%d max_abs_diff=%d", Node,
                pixels * kOutputDepth, max_abs_diff);
    if (max_abs_diff != 0) return kTfLiteError;
    checked = true;
  }
  return kTfLiteOk;
}

template <bool Compare>
TfLiteStatus Eval(TfLiteContext* context, TfLiteNode* node) {
#ifdef CH582F_STEM_CONV
  if (Matches(*node, 0, 17, 15, 18)) {
    return EvalConv<0, 1, 12, Compare>(context, node);
  }
  constexpr bool kCompareNode6 = false;
#elif defined(CH582F_POINTWISE_NODE6)
  constexpr bool kCompareNode6 = Compare;
#endif
#ifdef CH582F_POINTWISE_NODE6
  if (Matches(*node, 23, 5, 4, 24)) {
    return EvalConv<6, 32, 48, kCompareNode6>(context, node);
  }
  constexpr bool kCompareNode4 = false;
#elif defined(CH582F_POINTWISE_NODE4)
  constexpr bool kCompareNode4 = Compare;
#endif
#ifdef CH582F_POINTWISE_NODE4
  if (Matches(*node, 21, 9, 7, 22)) {
    return EvalConv<4, 24, 32, kCompareNode4>(context, node);
  }
  constexpr bool kCompareNode2 = false;
#else
  constexpr bool kCompareNode2 = Compare;
#endif
  if (Matches(*node, 19, 13, 11, 20)) {
    return EvalConv<2, 12, 24, kCompareNode2>(context, node);
  }
  return tflite::Register_CONV_2D().invoke(context, node);
}

inline TFLMRegistration Registration() {
  auto registration = tflite::Register_CONV_2D();
#ifdef CH582F_DEPTHWISE_NODE1
  registration.invoke = Eval<false>;
#else
  registration.invoke = Eval<CH582F_POINTWISE_MODE == 2>;
#endif
  return registration;
}

}  // namespace pointwise

#endif  // CH582F_POINTWISE_CONV_H_
