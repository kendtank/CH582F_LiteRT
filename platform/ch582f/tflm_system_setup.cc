#include "tensorflow/lite/micro/system_setup.h"

extern "C" {
#include "CH58x_common.h"
}

namespace tflite {
namespace micro {

void InitializeTarget() {
  // 配置 SysTick 作为运行状态下的自由运行计数器，用于性能测量。
  // 使用最大比较值避免在正常推理时间范围内周期性重载，并且不启用中断，
  // 因此计时不会额外产生 SysTick 中断。
  SysTick->CMP = UINT64_MAX;
  SysTick->CTLR = SysTick_CTLR_INIT | SysTick_CTLR_STRE |
                  SysTick_CTLR_STCLK | SysTick_CTLR_STE;
}

}  // namespace micro
}  // namespace tflite
