#ifndef CH582F_POINTWISE_CONV_H_
#define CH582F_POINTWISE_CONV_H_

#include "tensorflow/lite/micro/kernels/conv.h"
#include "tensorflow/lite/micro/kernels/internal/common.h"
#include "tensorflow/lite/micro/kernels/kernel_util.h"
#include "tensorflow/lite/micro/micro_log.h"

namespace pointwise {

// Tensor indices of node 2 in the bundled INT8 model.
inline constexpr int kInput = 19;
inline constexpr int kWeights = 13;
inline constexpr int kBias = 11;
inline constexpr int kOutput = 20;
inline bool checked = false;

inline bool IsTarget(const TfLiteNode& node) {
  return node.inputs->size == 3 && node.outputs->size == 1 &&
         node.inputs->data[0] == kInput && node.inputs->data[1] == kWeights &&
         node.inputs->data[2] == kBias && node.outputs->data[0] == kOutput;
}

template <bool Compare>
TfLiteStatus Eval(TfLiteContext* context, TfLiteNode* node) {
  using namespace tflite::micro;
  const auto reference = Register_CONV_2D().invoke;
  if (!IsTarget(*node)) return reference(context, node);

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
  constexpr int kInputDepth = 12;
  constexpr int kOutputDepth = 24;
  if (input->type != kTfLiteInt8 || weights->type != kTfLiteInt8 ||
      bias->type != kTfLiteInt32 || output->type != kTfLiteInt8 ||
      in.DimensionsCount() != 4 || filter.DimensionsCount() != 4 ||
      out.DimensionsCount() != 4 || GetTensorShape(bias).FlatSize() != kOutputDepth ||
      in.Dims(3) != kInputDepth || out.Dims(3) != kOutputDepth ||
      filter.Dims(0) != kOutputDepth || filter.Dims(1) != 1 ||
      filter.Dims(2) != 1 || filter.Dims(3) != kInputDepth ||
      in.Dims(0) != out.Dims(0) || in.Dims(1) != out.Dims(1) ||
      in.Dims(2) != out.Dims(2) || params.stride_height != 1 ||
      params.stride_width != 1 || params.dilation_height_factor != 1 ||
      params.dilation_width_factor != 1 || params.padding_values.height != 0 ||
      params.padding_values.width != 0 || params.weights_offset != 0) {
    if constexpr (Compare) {
      MicroPrintf("conv_check: node 2 did not meet fast path conditions");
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
  const int pixels = in.Dims(0) * in.Dims(1) * in.Dims(2);
  int max_abs_diff = 0;
  for (int pixel = 0; pixel < pixels; ++pixel) {
    const auto* input_pixel = input_data + pixel * kInputDepth;
    for (int channel = 0; channel < kOutputDepth; ++channel) {
      const auto* weight_row = weight_data + channel * kInputDepth;
      int32_t acc = 0;
      for (int i = 0; i < kInputDepth; ++i) {
        acc += weight_row[i] * (input_pixel[i] + params.input_offset);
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
    MicroPrintf("conv_check node=2 elements=%d max_abs_diff=%d",
                pixels * kOutputDepth, max_abs_diff);
    if (max_abs_diff != 0) return kTfLiteError;
    checked = true;
  }
  return kTfLiteOk;
}

inline TFLMRegistration Registration() {
  auto registration = tflite::Register_CONV_2D();
  registration.invoke = Eval<CH582F_POINTWISE_MODE == 2>;
  return registration;
}

}  // namespace pointwise

#endif  // CH582F_POINTWISE_CONV_H_
