#ifndef CH582F_FULLY_CONNECTED_FAST_H_
#define CH582F_FULLY_CONNECTED_FAST_H_

#include <algorithm>

#include "pointwise_conv.h"
#include "tensorflow/lite/micro/kernels/fully_connected.h"
#include "tensorflow/lite/micro/kernels/internal/common.h"
#include "tensorflow/lite/micro/kernels/kernel_util.h"
#include "tensorflow/lite/micro/micro_log.h"

namespace fully_connected_fast {

inline unsigned checked_nodes = 0;
inline constexpr unsigned kExpectedChecks = (1u << 8) | (1u << 9);

template <bool Compare, bool PerChannel, int Node, int Inputs, int Outputs>
TfLiteStatus EvalNode(TfLiteContext* context, TfLiteNode* node) {
  using namespace tflite::micro;
  constexpr int32_t kInputDims[] = {1, Inputs};
  constexpr int32_t kWeightDims[] = {Outputs, Inputs};
  constexpr int32_t kOutputDims[] = {1, Outputs};
  const auto* input = GetEvalInput(context, node, 0);
  const auto* weights = GetEvalInput(context, node, 1);
  auto* output = GetEvalOutput(context, node, 0);
  const auto& data = *static_cast<const OpDataFullyConnected*>(node->user_data);
  const auto reference = Register_FULLY_CONNECTED().invoke;
  if (input->type != kTfLiteInt8 || weights->type != kTfLiteInt8 ||
      output->type != kTfLiteInt8 || data.filter_zero_point != 0 ||
      data.is_per_channel != PerChannel ||
      !(GetTensorShape(input) == RuntimeShape(2, kInputDims)) ||
      !(GetTensorShape(weights) == RuntimeShape(2, kWeightDims)) ||
      !(GetTensorShape(output) == RuntimeShape(2, kOutputDims))) {
    if constexpr (Compare) {
      MicroPrintf("fc_check: node %d did not meet fast path conditions", Node);
      return kTfLiteError;
    }
    return reference(context, node);
  }
  if constexpr (Compare) {
    const auto status = reference(context, node);
    if (status != kTfLiteOk) return status;
  }

  const auto* input_data = GetTensorData<int8_t>(input);
  const auto* weight_row = GetTensorData<int8_t>(weights);
  auto* output_data = GetTensorData<int8_t>(output);
  int16_t centered[Inputs];
  for (int i = 0; i < Inputs; ++i) {
    centered[i] = input_data[i] - data.input_zero_point;
  }

  static_assert(Inputs % 4 == 0, "Dot product uses groups of four inputs");
  int max_abs_diff = 0;
  for (int channel = 0; channel < Outputs; ++channel, weight_row += Inputs) {
    int32_t sum0 = 0, sum1 = 0, sum2 = 0, sum3 = 0;
    for (int i = 0; i < Inputs; i += 4) {
      sum0 += centered[i] * weight_row[i];
      sum1 += centered[i + 1] * weight_row[i + 1];
      sum2 += centered[i + 2] * weight_row[i + 2];
      sum3 += centered[i + 3] * weight_row[i + 3];
    }
    const int32_t multiplier = PerChannel
        ? data.per_channel_output_multiplier[channel] : data.output_multiplier;
    const int shift = PerChannel
        ? data.per_channel_output_shift[channel] : data.output_shift;
    const int32_t scaled = tflite::MultiplyByQuantizedMultiplier(
        sum0 + sum1 + sum2 + sum3, multiplier, shift) + data.output_zero_point;
    const int32_t value = std::clamp(scaled, data.output_activation_min,
                                    data.output_activation_max);
    if constexpr (Compare) {
      const int diff = value - output_data[channel];
      max_abs_diff = std::max(max_abs_diff, diff < 0 ? -diff : diff);
    } else {
      output_data[channel] = static_cast<int8_t>(value);
    }
  }
  if constexpr (Compare) {
    MicroPrintf("fc_check node=%d elements=%d max_abs_diff=%d", Node, Outputs,
                max_abs_diff);
    if (max_abs_diff != 0) return kTfLiteError;
    checked_nodes |= 1u << Node;
  }
  return kTfLiteOk;
}

template <bool Compare>
TfLiteStatus Eval(TfLiteContext* context, TfLiteNode* node) {
  if (pointwise::Matches(*node, 25, 3, kTfLiteOptionalTensor, 26)) {
    return EvalNode<Compare, true, 8, 48, 24>(context, node);
  }
  if (pointwise::Matches(*node, 26, 2, kTfLiteOptionalTensor, 27)) {
    return EvalNode<Compare, false, 9, 24, 1>(context, node);
  }
  return tflite::Register_FULLY_CONNECTED().invoke(context, node);
}

inline TFLMRegistration Registration() {
  auto registration = tflite::Register_FULLY_CONNECTED();
  registration.invoke = Eval<CH582F_FC_NODES == 2>;
  return registration;
}

}  // namespace fully_connected_fast

#endif  // CH582F_FULLY_CONNECTED_FAST_H_
