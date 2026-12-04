#include "CH58x_common.h"
#include "usb_cdc.h"
#include <stdio.h>

extern volatile int cpp_constructor_check;
extern long cpp_language_version(void);

void cdc_cpp_check_run(void)
{
    char message[96];

    CDC_Init();
    while (1) {
        if (CDC_IsReady()) {
            int len = snprintf(message, sizeof(message),
                               "C++ __cplusplus=%ld constructor=%d\r\n",
                               cpp_language_version(), cpp_constructor_check);
            if (len > 0 && len < (int)sizeof(message)) {
                CDC_Send((const uint8_t *)message, (uint16_t)len);
            }
        }
        mDelaymS(1000);
    }
}
