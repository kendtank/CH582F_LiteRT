#ifndef CH582F_AB_BENCHMARK_H_
#define CH582F_AB_BENCHMARK_H_

#include "tensorflow/lite/micro/kernels/kernel_util.h"
#include "tensorflow/lite/micro/micro_context.h"
#include "tensorflow/lite/micro/micro_profiler_interface.h"
namespace ab {

inline uint32_t Hash(const int8_t* data, size_t size) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < size; ++i) {
    hash = (hash ^ static_cast<uint8_t>(data[i])) * 16777619u;
  }
  return hash;
}

#if CH582F_AB_TRACE
class TraceInterpreter final : public tflite::RecordingMicroInterpreter {
 public:
  using tflite::RecordingMicroInterpreter::RecordingMicroInterpreter;

  const TfLiteEvalTensor* GetLiveTensor(int index) const {
    return tflite::micro::GetMicroContext(&context())->GetEvalTensor(index);
  }
};

class TensorTrace final : public tflite::MicroProfilerInterface {
 public:
  void Reset(TraceInterpreter& interpreter, const tflite::SubGraph& graph) {
    interpreter_ = &interpreter;
    graph_ = &graph;
    count_ = 0;
    valid_ = graph.operators()->size() == kNodes;
  }

  uint32_t BeginEvent(const char*) override { return count_++; }

  void EndEvent(uint32_t node) override {
    if (!valid_ || node >= kNodes) {
      valid_ = false;
      return;
    }
    const auto* outputs = graph_->operators()->Get(node)->outputs();
    if (outputs->size() != 1) {
      valid_ = false;
      return;
    }
    const auto* tensor = interpreter_->GetLiveTensor(outputs->Get(0));
    if (tensor == nullptr || tensor->type != kTfLiteInt8) {
      valid_ = false;
      return;
    }
    const size_t size = tflite::micro::GetTensorShape(tensor).FlatSize();
    hashes_[node] = Hash(tensor->data.int8, size);
  }

  bool Log(unsigned sample) const {
    if (!valid_ || count_ != kNodes) return false;
    for (unsigned node = 0; node < kNodes; ++node) {
      MicroPrintf("ab_node,%u,%u,%lu", sample, node,
                  static_cast<unsigned long>(hashes_[node]));
    }
    return true;
  }

 private:
  static constexpr unsigned kNodes = 11;
  TraceInterpreter* interpreter_ = nullptr;
  const tflite::SubGraph* graph_ = nullptr;
  uint32_t hashes_[kNodes] = {};
  unsigned count_ = 0;
  bool valid_ = false;
};
#endif

inline void FillInput(TfLiteTensor& input, unsigned sample) {
  uint32_t seed = sample <= 8 ? 1234u : 1234u + sample;
  for (size_t i = 0; i < input.bytes; ++i) {
    seed = seed * 1664525u + 1013904223u;
    int value = input.params.zero_point;
    if (sample == 6) value = static_cast<int>(seed >> 24) - 128;
    if (sample == 7) value = -128;
    if (sample == 8) value = 127;
    if (sample >= 9) value = static_cast<int>(seed >> 27) - 16;
    input.data.int8[i] = static_cast<int8_t>(value);
  }
}

#if CH582F_AB_TRACE
inline void Run(TraceInterpreter& interpreter, TfLiteTensor& input,
                const TfLiteTensor& output, const tflite::Model* model,
                TensorTrace& trace) {
#else
inline void Run(tflite::RecordingMicroInterpreter& interpreter,
                TfLiteTensor& input, const TfLiteTensor& output) {
#endif
  constexpr unsigned kSamples = 17;
  MicroPrintf("ab_begin,%s,%d,%u", CH582F_AB_VARIANT, CH582F_AB_TRACE, kSamples);
  for (unsigned sample = 0; sample < kSamples; ++sample) {
    FillInput(input, sample);
    const auto hash = static_cast<unsigned long>(Hash(input.data.int8, input.bytes));
#if CH582F_AB_TRACE
    trace.Reset(interpreter, *model->subgraphs()->Get(0));
#else
    const uint32_t start = tflite::GetCurrentTimeTicks();
#endif
    if (interpreter.Invoke() != kTfLiteOk) {
      MicroPrintf("ab_error,%u,invoke", sample);
      return;
    }
#if CH582F_AB_TRACE
    constexpr unsigned long elapsed = 0;
    if (!trace.Log(sample)) {
      MicroPrintf("ab_error,%u,trace", sample);
      return;
    }
#else
    const uint32_t ticks = tflite::GetCurrentTimeTicks() - start;
    const auto elapsed = static_cast<unsigned long>(
        static_cast<uint64_t>(ticks) * 1000000ULL / tflite::ticks_per_second());
#endif
    uint32_t scale_bits = 0;
    memcpy(&scale_bits, &output.params.scale, sizeof(scale_bits));
    MicroPrintf("ab_sample,%u,%lu,%d,%lu,%d,%lu", sample, hash,
                output.data.int8[0], static_cast<unsigned long>(scale_bits),
                output.params.zero_point, elapsed);
  }
  MicroPrintf("ab_end,%u", kSamples);
}

}  // namespace ab
#endif
