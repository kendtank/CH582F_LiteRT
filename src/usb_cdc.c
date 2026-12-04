#include "CH58x_common.h"
#include <string.h>
#include "usb_cdc.h"

#define EP0_MAX_PKT      64
#define CDC_MAX_PKT      64

static uint8_t EP0Buf[192] __attribute__((aligned(4)));
static uint8_t EP1Buf[128] __attribute__((aligned(4)));
static uint8_t EP2Buf[128] __attribute__((aligned(4)));
static uint8_t EP3Buf[128] __attribute__((aligned(4)));

static volatile uint8_t cdc_configured = 0;
static volatile uint8_t ep1_in_idle = 1;

static uint8_t line_coding[7] = {0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08};

static const uint8_t *ep0_tx_ptr;
static uint16_t ep0_tx_len;
static uint8_t ep0_t_tog;
static uint8_t ep0_out_pending;
static uint8_t set_addr_flag;
static uint8_t set_addr_val;

static const uint8_t DevDescr[18] = {
    0x12, 0x01, 0x00, 0x02, 0x02, 0x00, 0x00, 0x40,
    0x86, 0x1A, 0x40, 0x80, 0x00, 0x01,
    0x01, 0x02, 0x03, 0x01
};

static const uint8_t CfgDescr[67] = {
    0x09, 0x02, 0x43, 0x00, 0x02, 0x01, 0x00, 0x80, 0x32,
    0x09, 0x04, 0x00, 0x00, 0x01, 0x02, 0x02, 0x01, 0x00,
    0x05, 0x24, 0x00, 0x10, 0x01,
    0x05, 0x24, 0x01, 0x00, 0x01,
    0x04, 0x24, 0x02, 0x02,
    0x05, 0x24, 0x06, 0x00, 0x01,
    0x07, 0x05, 0x84, 0x03, 0x08, 0x00, 0x0A,
    0x09, 0x04, 0x01, 0x00, 0x02, 0x0A, 0x00, 0x00, 0x00,
    0x07, 0x05, 0x01, 0x02, 0x40, 0x00, 0x00,
    0x07, 0x05, 0x81, 0x02, 0x40, 0x00, 0x00
};

static const uint8_t StrLang[4] = {0x04, 0x03, 0x09, 0x04};
static const uint8_t StrManu[8] = {0x08, 0x03, 'W', 0, 'C', 0, 'H', 0};
static const uint8_t StrProd[22] = {0x16, 0x03, 'C', 0, 'H', 0, '5', 0, '8', 0, '2', 0, 'F', 0, ' ', 0, 'C', 0, 'D', 0, 'C', 0};
static const uint8_t StrSerial[10] = {0x0A, 0x03, '0', 0, '0', 0, '0', 0, '1', 0};

static void EP0_SendNext(void)
{
    uint16_t n = ep0_tx_len;

    if(n > EP0_MAX_PKT)
    {
        n = EP0_MAX_PKT;
    }
    if(n)
    {
        memcpy(pEP0_DataBuf, ep0_tx_ptr, n);
    }
    ep0_tx_ptr += n;
    ep0_tx_len -= n;
    R8_UEP0_T_LEN = (uint8_t)n;
    R8_UEP0_CTRL = (ep0_t_tog ? RB_UEP_T_TOG : 0x00) | RB_UEP_R_TOG | UEP_R_RES_ACK | UEP_T_RES_ACK;
    ep0_t_tog ^= 1;
}

static void EP0_Send(const uint8_t *buf, uint16_t len)
{
    if(len > pSetupReqPak->wLength)
    {
        len = pSetupReqPak->wLength;
    }
    ep0_tx_ptr = buf;
    ep0_tx_len = len;
    ep0_t_tog = 1;
    EP0_SendNext();
}

static void EP0_Status(void)
{
    ep0_tx_len = 0;
    R8_UEP0_T_LEN = 0;
    R8_UEP0_CTRL = RB_UEP_R_TOG | RB_UEP_T_TOG | UEP_R_RES_ACK | UEP_T_RES_ACK;
}

static void EP0_Stall(void)
{
    ep0_tx_len = 0;
    R8_UEP0_CTRL = RB_UEP_R_TOG | RB_UEP_T_TOG | UEP_R_RES_STALL | UEP_T_RES_STALL;
}

static void CDC_Setup(void)
{
    uint8_t type = pSetupReqPak->bRequestType;
    uint8_t req = pSetupReqPak->bRequest;

    R8_UEP0_T_LEN = 0;
    R8_UEP0_CTRL = RB_UEP_R_TOG | RB_UEP_T_TOG | UEP_R_RES_ACK | UEP_T_RES_NAK;

    if((type & 0x60) == 0x20)
    {
        if(req == 0x20)
        {
            ep0_out_pending = 1;
        }
        else if(req == 0x21)
        {
            EP0_Send(line_coding, 7);
        }
        else if(req == 0x22)
        {
            EP0_Status();
        }
        else
        {
            EP0_Stall();
        }
        return;
    }

    switch(req)
    {
        case 0x00:
        {
            uint8_t st[2] = {0x00, 0x00};
            EP0_Send(st, 2);
            break;
        }
        case 0x01:
        case 0x03:
        case 0x0B:
            EP0_Status();
            break;
        case 0x05:
            set_addr_val = (uint8_t)(pSetupReqPak->wValue & MASK_USB_ADDR);
            set_addr_flag = 1;
            EP0_Status();
            break;
        case 0x06:
        {
            uint8_t dtype = (uint8_t)(pSetupReqPak->wValue >> 8);
            uint8_t idx = (uint8_t)(pSetupReqPak->wValue & 0xFF);

            switch(dtype)
            {
                case 0x01:
                    EP0_Send(DevDescr, sizeof(DevDescr));
                    break;
                case 0x02:
                    EP0_Send(CfgDescr, sizeof(CfgDescr));
                    break;
                case 0x03:
                    if(idx == 0)
                    {
                        EP0_Send(StrLang, sizeof(StrLang));
                    }
                    else if(idx == 1)
                    {
                        EP0_Send(StrManu, sizeof(StrManu));
                    }
                    else if(idx == 2)
                    {
                        EP0_Send(StrProd, sizeof(StrProd));
                    }
                    else if(idx == 3)
                    {
                        EP0_Send(StrSerial, sizeof(StrSerial));
                    }
                    else
                    {
                        EP0_Stall();
                    }
                    break;
                default:
                    EP0_Stall();
                    break;
            }
            break;
        }
        case 0x08:
        {
            uint8_t cfg = cdc_configured ? 1 : 0;
            EP0_Send(&cfg, 1);
            break;
        }
        case 0x09:
            if(pSetupReqPak->wValue)
            {
                cdc_configured = 1;
                ep1_in_idle = 1;
                R8_UEP1_CTRL = RB_UEP_AUTO_TOG | UEP_R_RES_ACK | UEP_T_RES_NAK;
                R8_UEP4_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
            }
            else
            {
                cdc_configured = 0;
                R8_UEP1_CTRL = RB_UEP_AUTO_TOG | UEP_R_RES_NAK | UEP_T_RES_NAK;
            }
            EP0_Status();
            break;
        case 0x0A:
        {
            uint8_t itf = 0;
            EP0_Send(&itf, 1);
            break;
        }
        default:
            EP0_Stall();
            break;
    }
}

__INTERRUPT
__HIGH_CODE
void USB_IRQHandler(void)
{
    uint8_t intflag = R8_USB_INT_FG;

    if(intflag & RB_UIF_TRANSFER)
    {
        uint8_t intst = R8_USB_INT_ST;
        uint8_t token = intst & MASK_UIS_TOKEN;

        if(token == UIS_TOKEN_SETUP)
        {
            if(intst & RB_UIS_SETUP_ACT)
            {
                CDC_Setup();
            }
        }
        else if(token == UIS_TOKEN_IN)
        {
            uint8_t ep = intst & MASK_UIS_ENDP;

            if(ep == 0x00)
            {
                if(ep0_tx_len)
                {
                    EP0_SendNext();
                }
                else if(set_addr_flag)
                {
                    R8_USB_DEV_AD = set_addr_val;
                    set_addr_flag = 0;
                }
            }
            else if(ep == 0x01)
            {
                ep1_in_idle = 1;
                R8_UEP1_CTRL = (R8_UEP1_CTRL & ~MASK_UEP_T_RES) | UEP_T_RES_NAK;
            }
            else if(ep == 0x04)
            {
                R8_UEP4_CTRL = (R8_UEP4_CTRL & ~MASK_UEP_T_RES) | UEP_T_RES_NAK;
            }
        }
        else if(token == UIS_TOKEN_OUT)
        {
            uint8_t ep = intst & MASK_UIS_ENDP;

            if(ep == 0x00)
            {
                if(ep0_out_pending)
                {
                    uint8_t l = R8_USB_RX_LEN;

                    if(l > 7)
                    {
                        l = 7;
                    }
                    memcpy(line_coding, pEP0_DataBuf, l);
                    ep0_out_pending = 0;
                    EP0_Status();
                }
            }
            else if(ep == 0x01)
            {
                R8_UEP1_CTRL = (R8_UEP1_CTRL & ~MASK_UEP_R_RES) | UEP_R_RES_ACK;
            }
        }

        R8_USB_INT_FG = RB_UIF_TRANSFER;
    }

    if(intflag & RB_UIF_BUS_RST)
    {
        R8_USB_DEV_AD = 0;
        cdc_configured = 0;
        ep1_in_idle = 1;
        ep0_tx_len = 0;
        ep0_out_pending = 0;
        set_addr_flag = 0;
        R8_UEP0_T_LEN = 0;
        R8_UEP0_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
        R8_UEP1_CTRL = RB_UEP_AUTO_TOG | UEP_R_RES_ACK | UEP_T_RES_NAK;
        R8_UEP4_CTRL = UEP_R_RES_ACK | UEP_T_RES_NAK;
        R8_USB_INT_FG = RB_UIF_BUS_RST;
    }

    if(intflag & RB_UIF_SUSPEND)
    {
        R8_USB_INT_FG = RB_UIF_SUSPEND;
    }
}

void CDC_Init(void)
{
    pEP0_RAM_Addr = EP0Buf;
    pEP1_RAM_Addr = EP1Buf;
    pEP2_RAM_Addr = EP2Buf;
    pEP3_RAM_Addr = EP3Buf;

    cdc_configured = 0;
    ep1_in_idle = 1;
    ep0_tx_len = 0;
    ep0_out_pending = 0;

    USB_DeviceInit();
    PFIC_EnableIRQ(USB_IRQn);
}

int CDC_IsReady(void)
{
    return cdc_configured ? 1 : 0;
}

void CDC_Deinit(void)
{
    PFIC_DisableIRQ(USB_IRQn);
    R8_USB_INT_EN = 0;
    /* USB_DeviceInit forces the D+ pull-up on even in sleep.  Remove it
       explicitly so the host sees a detach and can enumerate on reconnect. */
    R16_PIN_ANALOG_IE &= ~(RB_PIN_USB_DP_PU | RB_PIN_USB_IE);
    R8_UDEV_CTRL = 0;
    R8_USB_CTRL = 0;
    R8_USB_INT_FG = 0xff;
    cdc_configured = 0;
    ep1_in_idle = 1;
}

int CDC_Send(const uint8_t *buf, uint16_t len)
{
    uint16_t off = 0;

    if(!cdc_configured)
    {
        return 0;
    }

    while(off < len)
    {
        uint16_t n = (uint16_t)(len - off);
        uint32_t guard = 2000000;

        if(n > CDC_MAX_PKT)
        {
            n = CDC_MAX_PKT;
        }
        while(!ep1_in_idle && guard)
        {
            guard--;
        }
        if(!ep1_in_idle)
        {
            break;
        }
        memcpy(pEP1_IN_DataBuf, buf + off, n);
        ep1_in_idle = 0;
        DevEP1_IN_Deal((uint8_t)n);
        off += n;
    }

    return (int)off;
}

