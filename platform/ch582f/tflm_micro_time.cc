#include "tensorflow/lite/micro/micro_time.h"

extern "C" {
#include "CH58x_common.h"
}

namespace tflite {
namespace micro {

// SysTick 使用当前系统时钟作为计数源。
// 在芯片处于运行状态时，每个计数单位对应一个系统时钟周期。
uint32_t ticks_per_second() { return GetSysClock(); }

uint32_t GetCurrentTimeTicks() {
  // TFLM 对外提供 32 位计时接口。只要单次测量时间小于 32 位计数器的
  // 回绕周期，无符号减法在计数器回绕后仍然可以得到正确的时间差。
  return static_cast<uint32_t>(SysTick->CNT);
}

}  // namespace micro
}  // namespace tflite
