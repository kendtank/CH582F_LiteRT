#include "CH58x_common.h"
#include "platform/ch582f/usb_cdc.h"
#include <stdio.h>

extern volatile int cpp_constructor_check;
extern long cpp_language_version(void);
extern void tflm_log_check_init(void);
extern void tflm_log_check_print(void);
extern void test_model_check_run(void);

void cdc_cpp_check_run(void)
{
    char message[96];

    CDC_Init();
    tflm_log_check_init();
    while (1) {
        if (CDC_IsReady()) {
            int len = snprintf(message, sizeof(message),
                               "C++ __cplusplus=%ld constructor=%d\r\n",
                               cpp_language_version(), cpp_constructor_check);
            if (len > 0 && len < (int)sizeof(message)) {
                CDC_Send((const uint8_t *)message, (uint16_t)len);
                tflm_log_check_print();
                test_model_check_run();
            }
        }
        mDelaymS(1000);
    }
}
