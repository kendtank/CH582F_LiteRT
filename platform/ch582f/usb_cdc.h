#ifndef __USB_CDC_H__
#define __USB_CDC_H__

#include <stdint.h>

void CDC_Init(void);
void CDC_Deinit(void);
int CDC_IsReady(void);
int CDC_Send(const uint8_t *buf, uint16_t len);

#endif
