#ifndef CH582F_OPERATOR_PROFILER_H_
#define CH582F_OPERATOR_PROFILER_H_

#include <cstring>

#include "tensorflow/lite/micro/micro_log.h"
#include "tensorflow/lite/micro/micro_profiler_interface.h"
#include "tensorflow/lite/micro/micro_time.h"

class OperatorProfiler final : public tflite::MicroProfilerInterface {
 public:
  void Reset() {
    count_ = 0;
    completed_ = 0;
    overflow_ = false;
  }

  uint32_t BeginEvent(const char* tag) override {
    if (count_ == kCapacity) {
      overflow_ = true;
      return kCapacity;
    }
    const auto handle = count_++;
    events_[handle].tag = tag;
    events_[handle].ticks = tflite::GetCurrentTimeTicks();
    return handle;
  }

  void EndEvent(uint32_t handle) override {
    const auto end = tflite::GetCurrentTimeTicks();
    if (handle < count_) {
      events_[handle].ticks = end - events_[handle].ticks;
      ++completed_;
    }
  }

  void Log(unsigned long run, uint32_t invoke_ticks, uint32_t nodes) const {
    if (overflow_ || count_ != nodes || completed_ != count_) {
      MicroPrintf("profile_invalid,%lu,%u,%u,%u,%u", run, unsigned(nodes),
                  unsigned(count_), unsigned(completed_), unsigned(overflow_));
      return;
    }

    uint32_t total = 0;
    MicroPrintf("profile_node,run,node,op,ticks");
    for (uint32_t i = 0; i < count_; ++i) {
      const auto& event = events_[i];
      total += event.ticks;
      MicroPrintf("profile_node,%lu,%u,%s,%u", run, unsigned(i), event.tag,
                  unsigned(event.ticks));
    }
    LogTicksPerTagCsv(run);
    MicroPrintf("profile_total,run,tick_hz,invoke_ticks,node_ticks");
    MicroPrintf("profile_total,%lu,%u,%u,%u", run,
                unsigned(tflite::ticks_per_second()), unsigned(invoke_ticks),
                unsigned(total));
  }

 private:
  void LogTicksPerTagCsv(unsigned long run) const {
    MicroPrintf("profile_tag,run,op,calls,total_ticks");
    bool summarized[kCapacity] = {};
    for (uint32_t i = 0; i < count_; ++i) {
      if (summarized[i]) continue;
      const auto& event = events_[i];
      uint32_t ticks = event.ticks;
      unsigned calls = 1;
      for (uint32_t j = i + 1; j < count_; ++j) {
        if (std::strcmp(event.tag, events_[j].tag) == 0) {
          summarized[j] = true;
          ticks += events_[j].ticks;
          ++calls;
        }
      }
      MicroPrintf("profile_tag,%lu,%s,%u,%u", run, event.tag, calls,
                  unsigned(ticks));
    }
  }

  static constexpr uint32_t kCapacity = 32;
  struct Event {
    const char* tag;
    uint32_t ticks;
  };
  Event events_[kCapacity];
  uint32_t count_ = 0;
  uint32_t completed_ = 0;
  bool overflow_ = false;
};

#endif  // CH582F_OPERATOR_PROFILER_H_
