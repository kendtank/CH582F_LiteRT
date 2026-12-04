#include "tensorflow/lite/micro/debug_log.h"
#include <cstdio>

extern "C" {
#include "src/usb_cdc.h"
}

extern "C" void DebugLog(const char* format, va_list args) {
  char buffer[256];
  int length = vsnprintf(buffer, sizeof(buffer), format, args);
  if (length <= 0 || !CDC_IsReady()) return;
  size_t count = static_cast<size_t>(length);
  if (count >= sizeof(buffer)) count = sizeof(buffer) - 1;
  CDC_Send(reinterpret_cast<const uint8_t*>(buffer), static_cast<uint16_t>(count));
}

extern "C" int DebugVsnprintf(char* buffer, size_t size, const char* format,
                              va_list args) {
  return vsnprintf(buffer, size, format, args);
}
