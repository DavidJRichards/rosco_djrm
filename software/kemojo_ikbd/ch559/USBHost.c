#include "CH559.h"
#include "USBHost.h"
#include "util.h"
#include "uart.h"
#include <string.h>

SBIT(LED, 0x90, 6);

typedef const unsigned char __code *PUINT8C;

__code unsigned char GetDeviceDescriptorRequest[] = {
    USB_REQ_TYP_IN, USB_GET_DESCRIPTOR, 0, USB_DESCR_TYP_DEVICE, 0, 0, sizeof(USB_DEV_DESCR), 0};
__code unsigned char GetConfigurationDescriptorRequest[] = {
    USB_REQ_TYP_IN, USB_GET_DESCRIPTOR, 0, USB_DESCR_TYP_CONFIG, 0, 0, sizeof(USB_DEV_DESCR), 0};
__code unsigned char GetInterfaceDescriptorRequest[] = {
    USB_REQ_TYP_IN | USB_REQ_RECIP_INTERF, USB_GET_DESCRIPTOR, 0, USB_DESCR_TYP_INTERF, 0, 0, sizeof(USB_ITF_DESCR), 0};
__code unsigned char SetUSBAddressRequest[] = {USB_REQ_TYP_OUT, USB_SET_ADDRESS, USB_DEVICE_ADDR, 0, 0, 0, 0, 0};
__code unsigned char GetDeviceStringRequest[] = {USB_REQ_TYP_IN, USB_GET_DESCRIPTOR, 2, 3, 9, 4, 2, 4};
__code unsigned char SetupSetUsbConfig[] = {USB_REQ_TYP_OUT, USB_SET_CONFIGURATION, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

__code unsigned char SetHIDIdleRequest[] = {
    USB_REQ_TYP_CLASS | USB_REQ_RECIP_INTERF, HID_SET_IDLE, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
__code unsigned char SetHIDBootProtocolRequest[] = {
    USB_REQ_TYP_CLASS | USB_REQ_RECIP_INTERF, HID_SET_PROTOCOL, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
__code unsigned char GetHIDReport[] = {
    USB_REQ_TYP_IN | USB_REQ_RECIP_INTERF, USB_GET_DESCRIPTOR, 0x00, USB_DESCR_TYP_REPORT, 0, 0x00, 0xff, 0x00};

/* USB Hub Class Requests */
__code unsigned char GetHubDescriptorRequest[] = {0xA0, USB_GET_DESCRIPTOR, 0x00, 0x29, 0x00, 0x00, 0x08, 0x00};
__code unsigned char GetHubPortStatusRequest[] = {0xA3, USB_GET_STATUS, 0x00, 0x00, 0x01, 0x00, 0x04, 0x00};
__code unsigned char SetHubPortFeatureRequest[] = {0x23, USB_SET_FEATURE, 0x08, 0x00, 0x01, 0x00, 0x00, 0x00};
__code unsigned char ClearHubPortFeatureRequest[] = {0x23, USB_CLEAR_FEATURE, 0x10, 0x00, 0x01, 0x00, 0x00, 0x00};

__at(0x0000) unsigned char __xdata RxBuffer[MAX_PACKET_SIZE];
__at(0x0100) unsigned char __xdata TxBuffer[MAX_PACKET_SIZE];

__xdata uint8_t endpoint0Size;
unsigned char SetPort = 0;

#define RECEIVE_BUFFER_LEN 512
__xdata unsigned char receiveDataBuffer[RECEIVE_BUFFER_LEN];

struct _RootHubDevice {
    unsigned char status;
    unsigned char address;
    unsigned char speed;
} __xdata rootHubDevice[ROOT_HUB_COUNT];

void disableRootHubPort(unsigned char index) {
    rootHubDevice[index].status = ROOT_DEVICE_DISCONNECT;
    rootHubDevice[index].address = 0;
    if (index)
        UHUB1_CTRL = 0;
    else
        UHUB0_CTRL = 0;
}

void initUSB_Host() {
    IE_USB = 0;
    USB_CTRL = bUC_HOST_MODE;
    USB_DEV_AD = 0x00;
    UH_EP_MOD = bUH_EP_TX_EN | bUH_EP_RX_EN;
    UH_RX_DMA = 0x0000;
    UH_TX_DMA = 0x0001;
    UH_RX_CTRL = 0x00;
    UH_TX_CTRL = 0x00;
    USB_CTRL = bUC_HOST_MODE | bUC_INT_BUSY | bUC_DMA_EN;
    UH_SETUP = bUH_SOF_EN;
    USB_INT_FG = 0xFF;

    disableRootHubPort(0);
    disableRootHubPort(1);
    USB_INT_EN = bUIE_TRANSFER | bUIE_DETECT;
}

void setHostUsbAddr(unsigned char addr) {
    USB_DEV_AD = USB_DEV_AD & bUDA_GP_BIT | addr & 0x7F;
}

void setUsbSpeed(unsigned char fullSpeed) {
    if (fullSpeed) {
        USB_CTRL &= ~bUC_LOW_SPEED;
        UH_SETUP &= ~bUH_PRE_PID_EN;
    } else {
        USB_CTRL |= bUC_LOW_SPEED;
        UH_SETUP |= bUH_PRE_PID_EN; /* Required for Low-Speed devices behind a Full-Speed Hub! */
    }
}

void resetRootHubPort(unsigned char rootHubIndex) {
    endpoint0Size = DEFAULT_ENDP0_SIZE;
    setHostUsbAddr(0);
    setUsbSpeed(1);
    if (rootHubIndex == 0) {
        UHUB0_CTRL = UHUB0_CTRL & ~bUH_LOW_SPEED | bUH_BUS_RESET;
        delay(15);
        UHUB0_CTRL = UHUB0_CTRL & ~bUH_BUS_RESET;
    } else if (rootHubIndex == 1) {
        UHUB1_CTRL = UHUB1_CTRL & ~bUH_LOW_SPEED | bUH_BUS_RESET;
        delay(15);
        UHUB1_CTRL = UHUB1_CTRL & ~bUH_BUS_RESET;
    }
    delayUs(250);
    UIF_DETECT = 0;
}

unsigned char enableRootHubPort(unsigned char rootHubIndex) {
    if (rootHubDevice[rootHubIndex].status < 1) {
        rootHubDevice[rootHubIndex].status = 1;
    }
    if (rootHubIndex == 0) {
        if (USB_HUB_ST & bUHS_H0_ATTACH) {
            if ((UHUB0_CTRL & bUH_PORT_EN) == 0x00) {
                if (USB_HUB_ST & bUHS_DM_LEVEL) {
                    rootHubDevice[rootHubIndex].speed = 0;
                    UHUB0_CTRL |= bUH_LOW_SPEED;
                } else
                    rootHubDevice[rootHubIndex].speed = 1;
            }
            UHUB0_CTRL |= bUH_PORT_EN;
            return ERR_SUCCESS;
        }
    } else if (rootHubIndex == 1) {
        if (USB_HUB_ST & bUHS_H1_ATTACH) {
            if ((UHUB1_CTRL & bUH_PORT_EN) == 0x00) {
                if (USB_HUB_ST & bUHS_HM_LEVEL) {
                    rootHubDevice[rootHubIndex].speed = 0;
                    UHUB1_CTRL |= bUH_LOW_SPEED;
                } else
                    rootHubDevice[rootHubIndex].speed = 1;
            }
            UHUB1_CTRL |= bUH_PORT_EN;
            return ERR_SUCCESS;
        }
    }
    return ERR_USB_DISCON;
}

void selectHubPort(unsigned char rootHubIndex, unsigned char HubPortIndex) {
    (void)HubPortIndex;
    setHostUsbAddr(rootHubDevice[rootHubIndex].address);
    setUsbSpeed(rootHubDevice[rootHubIndex].speed);
}

unsigned char hostTransfer(unsigned char endp_pid, unsigned char tog, unsigned short timeout) {
    unsigned short retries;
    unsigned char r;
    unsigned short i;
    UH_RX_CTRL = tog;
    UH_TX_CTRL = tog;
    retries = 0;
    do {
        UH_EP_PID = endp_pid;
        UIF_TRANSFER = 0;
        for (i = 200; i != 0 && UIF_TRANSFER == 0; i--)
            delayUs(1);
        UH_EP_PID = 0x00;
        if (UIF_TRANSFER == 0) {
            return ERR_USB_UNKNOWN;
        }
        if (UIF_TRANSFER) {
            if (U_TOG_OK) {
                return (ERR_SUCCESS);
            }
            r = USB_INT_ST & MASK_UIS_H_RES;
            if (r == USB_PID_STALL) {
                return (r | ERR_USB_TRANSFER);
            }
            if (r == USB_PID_NAK) {
                if (timeout == 0) {
                    return (r | ERR_USB_TRANSFER);
                }
                if (timeout < 0xFFFF) {
                    timeout--;
                }
                retries--;
            } else
                switch (endp_pid >> 4) {
                case USB_PID_SETUP:
                case USB_PID_OUT:
                    if (U_TOG_OK) return (ERR_SUCCESS);
                    if (r == USB_PID_ACK) return (ERR_SUCCESS);
                    if (r) return (r | ERR_USB_TRANSFER);
                    break;
                case USB_PID_IN:
                    if (U_TOG_OK) return (ERR_SUCCESS);
                    if (tog ? r == USB_PID_DATA1 : r == USB_PID_DATA0) return (ERR_SUCCESS);
                    if (r) return (r | ERR_USB_TRANSFER);
                    break;
                default:
                    return (ERR_USB_UNKNOWN);
                }
        } else {
            USB_INT_FG = 0xFF;
        }
        delayUs(15);
    } while (++retries < 200);
    return (ERR_USB_TRANSFER);
}

unsigned char hostCtrlTransfer(unsigned char __xdata *DataBuf, unsigned short *RetLen, unsigned short maxLenght) {
    (void)maxLenght;
    unsigned short RemLen;
    unsigned char s, RxLen, i;
    unsigned char __xdata *pBuf;
    unsigned short *pLen;
    PXUSB_SETUP_REQ pSetupReq = ((PXUSB_SETUP_REQ)TxBuffer);
    pBuf = DataBuf;
    pLen = RetLen;
    delayUs(200);
    if (pLen) *pLen = 0;
    UH_TX_LEN = sizeof(USB_SETUP_REQ);
    s = hostTransfer((unsigned char)(USB_PID_SETUP << 4), 0, 10000);
    if (s != ERR_SUCCESS) return (s);
    UH_RX_CTRL = UH_TX_CTRL = bUH_R_TOG | bUH_R_AUTO_TOG | bUH_T_TOG | bUH_T_AUTO_TOG;
    UH_TX_LEN = 0x01;
    RemLen = (pSetupReq->wLengthH << 8) | (pSetupReq->wLengthL);
    if (RemLen && pBuf) {
        if (pSetupReq->bRequestType & USB_REQ_TYP_IN) {
            while (RemLen) {
                delayUs(300);
                s = hostTransfer((unsigned char)(USB_PID_IN << 4), UH_RX_CTRL, 10000);
                if (s != ERR_SUCCESS) return (s);
                RxLen = USB_RX_LEN < RemLen ? USB_RX_LEN : RemLen;
                RemLen -= RxLen;
                if (pLen) *pLen += RxLen;
                for (i = 0; i < RxLen; i++)
                    pBuf[i] = RxBuffer[i];
                pBuf += RxLen;
                if (USB_RX_LEN == 0 || (USB_RX_LEN < endpoint0Size)) break;
            }
            UH_TX_LEN = 0x00;
        } else {
            while (RemLen) {
                delayUs(200);
                UH_TX_LEN = RemLen >= endpoint0Size ? endpoint0Size : RemLen;
                memcpy(TxBuffer, pBuf, UH_TX_LEN);
                pBuf += UH_TX_LEN;
                s = hostTransfer(USB_PID_OUT << 4, UH_TX_CTRL, 10000);
                if (s != ERR_SUCCESS) return (s);
                RemLen -= UH_TX_LEN;
                if (pLen) *pLen += UH_TX_LEN;
            }
        }
    }
    delayUs(200);
    s = hostTransfer((UH_TX_LEN ? USB_PID_IN << 4 : USB_PID_OUT << 4), bUH_R_TOG | bUH_T_TOG, 10000);
    if (s != ERR_SUCCESS) return (s);
    if (UH_TX_LEN == 0) return (ERR_SUCCESS);
    if (USB_RX_LEN == 0) return (ERR_SUCCESS);
    return (ERR_USB_BUF_OVER);
}

void fillTxBuffer(PUINT8C data, unsigned char len) {
    unsigned char i;
    for (i = 0; i < len; i++)
        TxBuffer[i] = data[i];
}

unsigned char getDeviceDescriptor() {
    unsigned char s;
    unsigned short len;
    endpoint0Size = DEFAULT_ENDP0_SIZE;
    fillTxBuffer(GetDeviceDescriptorRequest, sizeof(GetDeviceDescriptorRequest));
    s = hostCtrlTransfer(receiveDataBuffer, &len, RECEIVE_BUFFER_LEN);
    if (s != ERR_SUCCESS) return s;

    endpoint0Size = ((PXUSB_DEV_DESCR)receiveDataBuffer)->bMaxPacketSize0;
    if (len < ((PUSB_SETUP_REQ)GetDeviceDescriptorRequest)->wLengthL) return ERR_USB_BUF_OVER;
    return ERR_SUCCESS;
}

unsigned char setUsbAddress(unsigned char addr) {
    unsigned char s;
    PXUSB_SETUP_REQ pSetupReq = ((PXUSB_SETUP_REQ)TxBuffer);
    fillTxBuffer(SetUSBAddressRequest, sizeof(SetUSBAddressRequest));
    pSetupReq->wValueL = addr;
    s = hostCtrlTransfer(0, 0, 0);
    if (s != ERR_SUCCESS) return s;
    setHostUsbAddr(addr);
    delay(50);
    return ERR_SUCCESS;
}

unsigned char setUsbConfig(unsigned char cfg) {
    PXUSB_SETUP_REQ pSetupReq = ((PXUSB_SETUP_REQ)TxBuffer);
    fillTxBuffer(SetupSetUsbConfig, sizeof(SetupSetUsbConfig));
    pSetupReq->wValueL = cfg;
    return (hostCtrlTransfer(0, 0, 0));
}

unsigned char getDeviceString() {
    fillTxBuffer(GetDeviceStringRequest, sizeof(GetDeviceStringRequest));
    return hostCtrlTransfer(receiveDataBuffer, 0, RECEIVE_BUFFER_LEN);
}

char convertStringDescriptor(unsigned char __xdata *usbBuffer, unsigned char __xdata *strBuffer,
                             unsigned short bufferLength, unsigned char index) {
    unsigned char i = 0, len = (usbBuffer[0] - 2) >> 1;
    if (usbBuffer[1] != 3) return 0;
    for (; (i < len) && (i < bufferLength - 1); i++)
        if (usbBuffer[2 + 1 + (i << 1)])
            strBuffer[i] = '?';
        else
            strBuffer[i] = usbBuffer[2 + (i << 1)];
    strBuffer[i] = 0;
    sendProtocolMSG(MSG_TYPE_DEVICE_STRING, (unsigned short)len, index + 1, 0x34, 0x56, strBuffer);
    return 1;
}

unsigned char getConfigurationDescriptor() {
    unsigned char s;
    unsigned short len, total;
    fillTxBuffer(GetConfigurationDescriptorRequest, sizeof(GetConfigurationDescriptorRequest));
    s = hostCtrlTransfer(receiveDataBuffer, &len, RECEIVE_BUFFER_LEN);
    if (s != ERR_SUCCESS) return s;
    if (len < ((PUSB_SETUP_REQ)GetConfigurationDescriptorRequest)->wLengthL) return ERR_USB_BUF_OVER;

    total = ((PXUSB_CFG_DESCR)receiveDataBuffer)->wTotalLengthL +
            (((PXUSB_CFG_DESCR)receiveDataBuffer)->wTotalLengthH << 8);
    if (total > RECEIVE_BUFFER_LEN) total = RECEIVE_BUFFER_LEN;
    fillTxBuffer(GetConfigurationDescriptorRequest, sizeof(GetConfigurationDescriptorRequest));
    ((PUSB_SETUP_REQ)TxBuffer)->wLengthL = (unsigned char)(total & 255);
    ((PUSB_SETUP_REQ)TxBuffer)->wLengthH = (unsigned char)(total >> 8);
    s = hostCtrlTransfer(receiveDataBuffer, &len, RECEIVE_BUFFER_LEN);
    return s;
}

unsigned char getInterfaceDescriptor(unsigned char index) {
    (void)index;
    unsigned short len;
    fillTxBuffer(GetInterfaceDescriptorRequest, sizeof(GetInterfaceDescriptorRequest));
    return hostCtrlTransfer(receiveDataBuffer, &len, RECEIVE_BUFFER_LEN);
}

#define REPORT_USAGE_PAGE 0x04
#define REPORT_USAGE 0x08
#define REPORT_COLLECTION 0xA0
#define REPORT_COLLECTION_END 0xC0

#define REPORT_USAGE_UNKNOWN 0x00
#define REPORT_USAGE_POINTER 0x01
#define REPORT_USAGE_MOUSE 0x02
#define REPORT_USAGE_JOYSTICK 0x04
#define REPORT_USAGE_GAMEPAD 0x05
#define REPORT_USAGE_KEYBOARD 0x06
#define REPORT_USAGE_KEYPAD 0x07

#define MAX_HID_DEVICES 8
struct {
    unsigned char connected;
    unsigned char rootHub;
    unsigned char address;
    unsigned char speed;
    unsigned char ep0Size;
    unsigned char interface;
    unsigned char endPoint;
    unsigned long type;
} __xdata HIDdevice[MAX_HID_DEVICES];

struct {
    unsigned long idVendorL;
    unsigned long idVendorH;
    unsigned long idProductL;
    unsigned long idProductH;
} __xdata VendorProductID[2];

void resetHubDevices(unsigned char hubindex) {
    __xdata unsigned char hiddevice;
    VendorProductID[hubindex].idVendorL = 0;
    VendorProductID[hubindex].idVendorH = 0;
    VendorProductID[hubindex].idProductL = 0;
    VendorProductID[hubindex].idProductH = 0;
    for (hiddevice = 0; hiddevice < MAX_HID_DEVICES; hiddevice++) {
        if (HIDdevice[hiddevice].rootHub == hubindex) {
            HIDdevice[hiddevice].connected = 0;
            HIDdevice[hiddevice].rootHub = 0;
            HIDdevice[hiddevice].address = 0;
            HIDdevice[hiddevice].speed = 1;
            HIDdevice[hiddevice].ep0Size = DEFAULT_ENDP0_SIZE;
            HIDdevice[hiddevice].interface = 0;
            HIDdevice[hiddevice].endPoint = 0;
            HIDdevice[hiddevice].type = 0;
        }
    }
}

void pollHIDdevice() {
    __xdata unsigned char s, hiddevice, len;
    for (hiddevice = 0; hiddevice < MAX_HID_DEVICES; hiddevice++) {
        if (HIDdevice[hiddevice].connected) {
            setHostUsbAddr(HIDdevice[hiddevice].address);
            setUsbSpeed(HIDdevice[hiddevice].speed);
            s = hostTransfer(USB_PID_IN << 4 | (HIDdevice[hiddevice].endPoint & 0x7F),
                             (HIDdevice[hiddevice].endPoint & 0x80) ? (bUH_R_TOG | bUH_T_TOG) : 0, 0);
            if (s == ERR_SUCCESS) {
                HIDdevice[hiddevice].endPoint ^= 0x80;
                len = USB_RX_LEN;
                if (len) {
                    LED = !LED;
                    sendHidPollMSG(MSG_TYPE_DEVICE_POLL, len, HIDdevice[hiddevice].type, hiddevice,
                                   HIDdevice[hiddevice].endPoint & 0x7F, RxBuffer,
                                   VendorProductID[HIDdevice[hiddevice].rootHub].idVendorL,
                                   VendorProductID[HIDdevice[hiddevice].rootHub].idVendorH,
                                   VendorProductID[HIDdevice[hiddevice].rootHub].idProductL,
                                   VendorProductID[HIDdevice[hiddevice].rootHub].idProductH);
                }
            }
        }
    }
}

void setHIDKeyboardLEDs(unsigned char led_mask) {
    static __xdata uint8_t led_out;
    unsigned char hiddevice;
    PXUSB_SETUP_REQ pSetupReq = ((PXUSB_SETUP_REQ)TxBuffer);

    led_out = led_mask;
    for (hiddevice = 0; hiddevice < MAX_HID_DEVICES; hiddevice++) {
        if (HIDdevice[hiddevice].connected && HIDdevice[hiddevice].type == REPORT_USAGE_KEYBOARD) {
            setHostUsbAddr(HIDdevice[hiddevice].address);
            setUsbSpeed(HIDdevice[hiddevice].speed);
            endpoint0Size = HIDdevice[hiddevice].ep0Size;
            pSetupReq->bRequestType = USB_REQ_TYP_CLASS | USB_REQ_RECIP_INTERF;
            pSetupReq->bRequest = HID_SET_REPORT;
            pSetupReq->wValueL = 0x00;
            pSetupReq->wValueH = 0x02;
            pSetupReq->wIndexL = HIDdevice[hiddevice].interface;
            pSetupReq->wIndexH = 0x00;
            pSetupReq->wLengthL = 0x01;
            pSetupReq->wLengthH = 0x00;
            hostCtrlTransfer(&led_out, 0, 1);
        }
    }
}

void parseHIDDeviceReport(unsigned char __xdata *report, unsigned short length, unsigned char CurrentDevive) {
    unsigned short i = 0;
    unsigned char level = 0;
    unsigned char isUsageSet =
        (HIDdevice[CurrentDevive].type == REPORT_USAGE_KEYBOARD || HIDdevice[CurrentDevive].type == REPORT_USAGE_MOUSE);
    while (i < length) {
        unsigned char j;
        unsigned char id = report[i] & 0b11111100;
        unsigned char size = report[i] & 0b00000011;
        unsigned long data = 0;
        if (size == 3) size++;
        for (j = 0; j < size; j++)
            data |= ((unsigned long)report[i + 1 + j]) << (j * 8);

        if (id == REPORT_USAGE) {
            if (!isUsageSet || (level == 0 && (data == REPORT_USAGE_MOUSE || data == REPORT_USAGE_KEYBOARD))) {
                HIDdevice[CurrentDevive].type = data;
                isUsageSet = 1;
            }
        } else if (id == REPORT_COLLECTION) {
            level++;
        } else if (id == REPORT_COLLECTION_END) {
            if (level > 0) level--;
        }
        i += size + 1;
    }
}

unsigned char getHIDDeviceReport(unsigned char CurrentDevive) {
    unsigned char s;
    unsigned short len, reportLen = RECEIVE_BUFFER_LEN;

    setHostUsbAddr(HIDdevice[CurrentDevive].address);
    setUsbSpeed(HIDdevice[CurrentDevive].speed);
    endpoint0Size = HIDdevice[CurrentDevive].ep0Size;

    fillTxBuffer(SetHIDIdleRequest, sizeof(SetHIDIdleRequest));
    ((PXUSB_SETUP_REQ)TxBuffer)->wIndexL = HIDdevice[CurrentDevive].interface;
    s = hostCtrlTransfer(receiveDataBuffer, &len, 0);

    fillTxBuffer(SetHIDBootProtocolRequest, sizeof(SetHIDBootProtocolRequest));
    ((PXUSB_SETUP_REQ)TxBuffer)->wIndexL = HIDdevice[CurrentDevive].interface;
    s = hostCtrlTransfer(receiveDataBuffer, &len, 0);

    fillTxBuffer(GetHIDReport, sizeof(GetHIDReport));
    ((PXUSB_SETUP_REQ)TxBuffer)->wIndexL = HIDdevice[CurrentDevive].interface;
    ((PXUSB_SETUP_REQ)TxBuffer)->wLengthL = (unsigned char)(reportLen & 255);
    ((PXUSB_SETUP_REQ)TxBuffer)->wLengthH = (unsigned char)(reportLen >> 8);
    s = hostCtrlTransfer(receiveDataBuffer, &len, RECEIVE_BUFFER_LEN);
    if (s != ERR_SUCCESS) return s;

    sendProtocolMSG(MSG_TYPE_HID_INFO, len, CurrentDevive, HIDdevice[CurrentDevive].interface,
                    HIDdevice[CurrentDevive].rootHub, receiveDataBuffer);
    parseHIDDeviceReport(receiveDataBuffer, len, CurrentDevive);
    return (ERR_SUCCESS);
}

/* Parse configuration descriptors and register all HID interfaces/endpoints for a device */
static void registerDeviceHIDInterfaces(unsigned char rootHubIndex, unsigned char devAddr, unsigned char devSpeed,
                                        unsigned char devEp0) {
    unsigned short i, total;
    unsigned char __xdata temp[512];
    PXUSB_ITF_DESCR currentInterface = 0;

    total = ((PXUSB_CFG_DESCR)receiveDataBuffer)->wTotalLengthL +
            (((PXUSB_CFG_DESCR)receiveDataBuffer)->wTotalLengthH << 8);
    if (total > sizeof(temp)) total = sizeof(temp);
    for (i = 0; i < total; i++)
        temp[i] = receiveDataBuffer[i];

    i = ((PXUSB_CFG_DESCR)receiveDataBuffer)->bLength;
    while (i < total) {
        unsigned char __xdata *desc = &(temp[i]);
        if (desc[0] == 0) break;

        if (desc[1] == USB_DESCR_TYP_INTERF) {
            currentInterface = ((PXUSB_ITF_DESCR)desc);
        } else if (desc[1] == USB_DESCR_TYP_ENDP) {
            if (currentInterface && currentInterface->bInterfaceClass == USB_DEV_CLASS_HID) {
                PXUSB_ENDP_DESCR d = (PXUSB_ENDP_DESCR)desc;
                if (d->bEndpointAddress & 0x80) {
                    unsigned char hiddevice;
                    for (hiddevice = 0; hiddevice < MAX_HID_DEVICES; hiddevice++) {
                        if (HIDdevice[hiddevice].connected == 0) break;
                    }
                    if (hiddevice < MAX_HID_DEVICES) {
                        HIDdevice[hiddevice].endPoint = d->bEndpointAddress & 0x7F;
                        HIDdevice[hiddevice].connected = 1;
                        HIDdevice[hiddevice].interface = currentInterface->bInterfaceNumber;
                        HIDdevice[hiddevice].rootHub = rootHubIndex;
                        HIDdevice[hiddevice].address = devAddr;
                        HIDdevice[hiddevice].speed = devSpeed;
                        HIDdevice[hiddevice].ep0Size = devEp0;
                        HIDdevice[hiddevice].type = 0;
                        {
                            if (currentInterface->bInterfaceProtocol == 1)
                                HIDdevice[hiddevice].type = REPORT_USAGE_KEYBOARD;
                            else if (currentInterface->bInterfaceProtocol == 2)
                                HIDdevice[hiddevice].type = REPORT_USAGE_MOUSE;
                        }
                        getHIDDeviceReport(hiddevice);
                    }
                }
            }
        }
        i += desc[0];
    }
}

/* Enumerate downstream ports 1..N of a 1-level USB Hub (e.g. HHKB Lite 2, Packard Bell keyboard) */
static void enumerateHubDownstreamPorts(unsigned char rootHubIndex, unsigned char hubAddr, unsigned char hubSpeed,
                                        unsigned char hubEp0) {
    unsigned char s, port, numPorts;
    unsigned short len;
    PXUSB_SETUP_REQ pSetupReq = ((PXUSB_SETUP_REQ)TxBuffer);

    setHostUsbAddr(hubAddr);
    setUsbSpeed(hubSpeed);
    endpoint0Size = hubEp0;

    fillTxBuffer(GetHubDescriptorRequest, sizeof(GetHubDescriptorRequest));
    s = hostCtrlTransfer(receiveDataBuffer, &len, RECEIVE_BUFFER_LEN);
    if (s != ERR_SUCCESS || len < 3) return;

    numPorts = receiveDataBuffer[2];
    if (numPorts > 6) numPorts = 6;

    /* Power on all downstream hub ports (PORT_POWER = 8) */
    for (port = 1; port <= numPorts; port++) {
        setHostUsbAddr(hubAddr);
        setUsbSpeed(hubSpeed);
        endpoint0Size = hubEp0;
        fillTxBuffer(SetHubPortFeatureRequest, sizeof(SetHubPortFeatureRequest));
        pSetupReq->wValueL = 0x08; /* PORT_POWER */
        pSetupReq->wIndexL = port;
        hostCtrlTransfer(0, 0, 0);
    }
    delay(100);

    /* Check each downstream port for connected devices (internal keyboard + external mouse/kbd) */
    for (port = 1; port <= numPorts; port++) {
        unsigned char devSpeed, devAddr, devEp0, cfg;

        setHostUsbAddr(hubAddr);
        setUsbSpeed(hubSpeed);
        endpoint0Size = hubEp0;

        fillTxBuffer(GetHubPortStatusRequest, sizeof(GetHubPortStatusRequest));
        pSetupReq->wIndexL = port;
        s = hostCtrlTransfer(receiveDataBuffer, &len, RECEIVE_BUFFER_LEN);
        if (s != ERR_SUCCESS || len < 4) continue;

        /* Bit 0 of byte 0 = PORT_CONNECTION */
        if ((receiveDataBuffer[0] & 0x01) == 0) continue;

        /* Reset downstream port (PORT_RESET = 4) */
        fillTxBuffer(SetHubPortFeatureRequest, sizeof(SetHubPortFeatureRequest));
        pSetupReq->wValueL = 0x04; /* PORT_RESET */
        pSetupReq->wIndexL = port;
        s = hostCtrlTransfer(0, 0, 0);
        if (s != ERR_SUCCESS) continue;
        delay(60);

        /* Re-read port status to detect Low-Speed (bit 1 of byte 1 = 0x02) */
        fillTxBuffer(GetHubPortStatusRequest, sizeof(GetHubPortStatusRequest));
        pSetupReq->wIndexL = port;
        s = hostCtrlTransfer(receiveDataBuffer, &len, RECEIVE_BUFFER_LEN);
        if (s != ERR_SUCCESS || len < 4) continue;
        if ((receiveDataBuffer[0] & 0x01) == 0) continue;

        devSpeed = (receiveDataBuffer[1] & 0x02) ? 0 : 1;

        /* Clear C_PORT_RESET (feature 20 = 0x14) */
        fillTxBuffer(ClearHubPortFeatureRequest, sizeof(ClearHubPortFeatureRequest));
        pSetupReq->wValueL = 0x14; /* C_PORT_RESET */
        pSetupReq->wIndexL = port;
        hostCtrlTransfer(0, 0, 0);
        delay(20);

        /* Address 0 at downstream device speed to read device descriptor & assign unique address */
        setHostUsbAddr(0);
        setUsbSpeed(devSpeed);
        s = getDeviceDescriptor();
        if (s != ERR_SUCCESS) continue;

        devEp0 = endpoint0Size;
        devAddr = (unsigned char)(4 + (rootHubIndex * 6) + port);
        s = setUsbAddress(devAddr);
        if (s != ERR_SUCCESS) continue;

        s = getConfigurationDescriptor();
        if (s != ERR_SUCCESS) continue;

        cfg = ((PXUSB_CFG_DESCR)receiveDataBuffer)->bConfigurationValue;
        s = setUsbConfig(cfg);
        if (s != ERR_SUCCESS) continue;

        registerDeviceHIDInterfaces(rootHubIndex, devAddr, devSpeed, devEp0);
    }
}

unsigned char initializeRootHubConnection(unsigned char rootHubIndex) {
    unsigned char retry, i, s = ERR_SUCCESS, cfg, dv_cls, addr, devEp0;

    for (retry = 0; retry < 10; retry++) {
        delay(150);
        resetHubDevices(rootHubIndex);
        resetRootHubPort(rootHubIndex);
        for (i = 0; i < 100; i++) {
            delay(1);
            if (enableRootHubPort(rootHubIndex) == ERR_SUCCESS) break;
        }
        if (i == 100) {
            disableRootHubPort(rootHubIndex);
            continue;
        }

        selectHubPort(rootHubIndex, 0);
        s = getDeviceDescriptor();
        if (s == ERR_SUCCESS) {
            devEp0 = endpoint0Size;
            dv_cls = ((PXUSB_DEV_DESCR)receiveDataBuffer)->bDeviceClass;
            VendorProductID[rootHubIndex].idVendorL = ((PXUSB_DEV_DESCR)receiveDataBuffer)->idVendorL;
            VendorProductID[rootHubIndex].idVendorH = ((PXUSB_DEV_DESCR)receiveDataBuffer)->idVendorH;
            VendorProductID[rootHubIndex].idProductL = ((PXUSB_DEV_DESCR)receiveDataBuffer)->idProductL;
            VendorProductID[rootHubIndex].idProductH = ((PXUSB_DEV_DESCR)receiveDataBuffer)->idProductH;

            addr = rootHubIndex + ((PUSB_SETUP_REQ)SetUSBAddressRequest)->wValueL;
            s = setUsbAddress(addr);
            if (s == ERR_SUCCESS) {
                rootHubDevice[rootHubIndex].address = addr;
                s = getConfigurationDescriptor();
                if (s == ERR_SUCCESS) {
                    unsigned char itf_cls = ((PXUSB_CFG_DESCR_LONG)receiveDataBuffer)->itf_descr.bInterfaceClass;
                    cfg = ((PXUSB_CFG_DESCR)receiveDataBuffer)->bConfigurationValue;
                    s = setUsbConfig(cfg);

                    if (dv_cls == USB_DEV_CLASS_HUB || itf_cls == USB_DEV_CLASS_HUB) {
                        /* USB Hub detected (e.g. HHKB Lite 2, Packard Bell keyboard hub) */
                        enumerateHubDownstreamPorts(rootHubIndex, addr, rootHubDevice[rootHubIndex].speed, devEp0);
                    } else {
                        /* Direct USB HID device or wireless combo dongle */
                        registerDeviceHIDInterfaces(rootHubIndex, addr, rootHubDevice[rootHubIndex].speed, devEp0);
                    }
                    return ERR_SUCCESS;
                }
            }
        }
        rootHubDevice[rootHubIndex].status = ROOT_DEVICE_FAILED;
        setUsbSpeed(1);
    }
    return s;
}

unsigned char checkRootHubConnections() {
    unsigned char s = ERR_SUCCESS;
    if (UIF_DETECT) {
        UIF_DETECT = 0;
        if (USB_HUB_ST & bUHS_H0_ATTACH) {
            if (rootHubDevice[0].status == ROOT_DEVICE_DISCONNECT || (UHUB0_CTRL & bUH_PORT_EN) == 0x00) {
                disableRootHubPort(0);
                rootHubDevice[0].status = ROOT_DEVICE_CONNECTED;
                sendProtocolMSG(MSG_TYPE_CONNECTED, 0, 0x01, 0x01, 0x01, 0);
                s = initializeRootHubConnection(0);
            }
        } else if (rootHubDevice[0].status >= ROOT_DEVICE_CONNECTED) {
            resetHubDevices(0);
            disableRootHubPort(0);
            sendProtocolMSG(MSG_TYPE_DISCONNECTED, 0, 0x01, 0x01, 0x01, 0);
            s = ERR_USB_DISCON;
        }

        if (USB_HUB_ST & bUHS_H1_ATTACH) {
            if (rootHubDevice[1].status == ROOT_DEVICE_DISCONNECT || (UHUB1_CTRL & bUH_PORT_EN) == 0x00) {
                disableRootHubPort(1);
                rootHubDevice[1].status = ROOT_DEVICE_CONNECTED;
                sendProtocolMSG(MSG_TYPE_CONNECTED, 0, 0x02, 0x02, 0x02, 0);
                s = initializeRootHubConnection(1);
            }
        } else if (rootHubDevice[1].status >= ROOT_DEVICE_CONNECTED) {
            resetHubDevices(1);
            disableRootHubPort(1);
            sendProtocolMSG(MSG_TYPE_DISCONNECTED, 0, 0x02, 0x02, 0x02, 0);
            s = ERR_USB_DISCON;
        }
    }
    return s;
}
