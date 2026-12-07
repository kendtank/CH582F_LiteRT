#include <cstdio>
#include "tensorflow/lite/micro/micro_time.h"
#include "tensorflow/lite/micro/system_setup.h"

extern "C" {
#include "CH58x_common.h"
#include "platform/ch582f/usb_cdc.h"
}

int main() {
  SetSysClock(CLK_SOURCE_PLL_60MHz);
  CDC_Init();
  tflite::InitializeTarget();

  const auto hz = tflite::ticks_per_second();
  unsigned long sequence = 0;
  while (true) {
    if (CDC_IsReady()) {
      char marker[64];
      const auto ticks = tflite::GetCurrentTimeTicks();
      const int length = std::snprintf(
          marker, sizeof(marker), "TICK %lu %lu %lu\r\n", sequence++,
          static_cast<unsigned long>(ticks), static_cast<unsigned long>(hz));
      if (length > 0 && length < static_cast<int>(sizeof(marker))) {
        CDC_Send(reinterpret_cast<const uint8_t*>(marker), length);
      }
      mDelaymS(1000);
    } else {
      mDelaymS(100);
    }
  }
}
