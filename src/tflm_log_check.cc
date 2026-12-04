#include "tensorflow/lite/micro/micro_log.h"
#include "tensorflow/lite/micro/system_setup.h"

extern "C" void tflm_log_check_init(void) {
  tflite::InitializeTarget();
}

extern "C" void tflm_log_check_print(void) {
  MicroPrintf("TFLM CDC log: %d", 17);
}
