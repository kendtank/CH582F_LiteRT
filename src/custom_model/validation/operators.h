#ifndef CH582F_CUSTOM_MODEL_VALIDATION_OPERATORS_H_
#define CH582F_CUSTOM_MODEL_VALIDATION_OPERATORS_H_

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "src/custom_model/depthwise_fast.h"
#include "src/custom_model/mean_fast.h"
#include "src/custom_model/pointwise_conv.h"
#include "tensorflow/lite/micro/kernels/fully_connected.h"
#include "tensorflow/lite/micro/kernels/micro_ops.h"
#include "tensorflow/lite/micro/micro_time.h"

namespace validation {

enum class KernelSet { kBaseline, kOptimized, kCompare };
inline KernelSet active_kernel_set = KernelSet::kBaseline;
inline unsigned pattern = 0;
inline unsigned node_count = 0;
inline bool profile_nodes = false;
inline uint32_t node_ticks[11] = {};
#if !defined(CH582F_VALIDATION_SIZE_BASELINE) && !defined(CH582F_VALIDATION_SIZE_OPTIMIZED)
// Largest output is node 2, [1, 14, 20, 24]. Reused at every node.
inline int8_t reference_output[6720];
inline unsigned compared_elements = 0;
#endif

using Invoke = TfLiteStatus (*)(TfLiteContext*, TfLiteNode*);

template <Invoke Baseline, Invoke Optimized>
TfLiteStatus Dispatch(TfLiteContext* context, TfLiteNode* node) {
#if defined(CH582F_VALIDATION_SIZE_BASELINE)
  return Baseline(context, node);
#elif defined(CH582F_VALIDATION_SIZE_OPTIMIZED)
  return Optimized(context, node);
#else
  const unsigned index = node_count++;
  if (index >= 11) return kTfLiteError;
  if (active_kernel_set == KernelSet::kCompare) {
    if (Baseline(context, node) != kTfLiteOk) return kTfLiteError;
    if (node->outputs->size != 1) return kTfLiteError;
    auto* output = tflite::micro::GetEvalOutput(context, node, 0);
    const int count = tflite::micro::GetTensorShape(output).FlatSize();
    if (output->type != kTfLiteInt8 || count <= 0 ||
        count > static_cast<int>(sizeof(reference_output))) return kTfLiteError;
    // The fixed model has no in-place operator outputs. Both kernels read the
    // same live input tensor and share the reference Prepare/user_data layout.
    for (int i = 0; i < node->inputs->size; ++i) {
      const int tensor_index = node->inputs->data[i];
      if (tensor_index < 0) continue;
      const auto* input = context->GetEvalTensor(context, tensor_index);
      if (input->data.raw == output->data.raw) return kTfLiteError;
    }
    std::memcpy(reference_output, output->data.int8, count);
    if (Optimized(context, node) != kTfLiteOk) return kTfLiteError;
    unsigned mismatches = 0;
    int max_diff = 0;
    int first = -1;
    for (int i = 0; i < count; ++i) {
      const int diff = std::abs(static_cast<int>(reference_output[i]) - output->data.int8[i]);
      if (diff == 0) continue;
      if (first < 0) first = i;
      ++mismatches;
      max_diff = std::max(max_diff, diff);
    }
    compared_elements += count;
    MicroPrintf("validation_node,%u,%u,%d,%u,%d,%d", pattern, index,
                count, mismatches, max_diff, first);
    return mismatches == 0 ? kTfLiteOk : kTfLiteError;
  }
  const auto invoke = active_kernel_set == KernelSet::kBaseline ? Baseline : Optimized;
  if (!profile_nodes) return invoke(context, node);
  const uint32_t start = tflite::GetCurrentTimeTicks();
  const auto status = invoke(context, node);
  node_ticks[index] = tflite::GetCurrentTimeTicks() - start;
  return status;
#endif
}

inline TfLiteStatus BaselineConv(TfLiteContext* c, TfLiteNode* n) {
  return tflite::Register_CONV_2D().invoke(c, n);
}
inline TfLiteStatus BaselineDepthwise(TfLiteContext* c, TfLiteNode* n) {
  return tflite::Register_DEPTHWISE_CONV_2D().invoke(c, n);
}
inline TfLiteStatus BaselineMean(TfLiteContext* c, TfLiteNode* n) {
  return tflite::Register_MEAN().invoke(c, n);
}
inline TfLiteStatus BaselineFullyConnected(TfLiteContext* c, TfLiteNode* n) {
  return tflite::Register_FULLY_CONNECTED().invoke(c, n);
}
inline TfLiteStatus BaselineLogistic(TfLiteContext* c, TfLiteNode* n) {
  return tflite::Register_LOGISTIC().invoke(c, n);
}

template <Invoke Baseline, Invoke Optimized>
TFLMRegistration Wrap(TFLMRegistration registration) {
  registration.invoke = Dispatch<Baseline, Optimized>;
  return registration;
}
inline TFLMRegistration ConvRegistration() {
  return Wrap<BaselineConv, pointwise::Eval<false>>(tflite::Register_CONV_2D());
}
inline TFLMRegistration DepthwiseRegistration() {
  return Wrap<BaselineDepthwise, depthwise_fast::Eval<false>>(tflite::Register_DEPTHWISE_CONV_2D());
}
inline TFLMRegistration MeanRegistration() {
  return Wrap<BaselineMean, mean_fast::Eval<false>>(tflite::Register_MEAN());
}
inline TFLMRegistration FullyConnectedRegistration() {
  return Wrap<BaselineFullyConnected, BaselineFullyConnected>(tflite::Register_FULLY_CONNECTED());
}
inline TFLMRegistration LogisticRegistration() {
  return Wrap<BaselineLogistic, BaselineLogistic>(tflite::Register_LOGISTIC());
}

}  // namespace validation
#endif
