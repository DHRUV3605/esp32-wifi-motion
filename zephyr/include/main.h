#ifndef MAIN_H
#define MAIN_H

// Include header file
#include <zephyr/kernel.h>
#include <esp_wifi.h>

// Macro definition
#define WIFI_SSID             "YourWiFiName"
#define WIFI_PSWD             "YourWiFiPassword"

#define CSI_BUF_LEN           128
#define CSI_QUEUE_LEN         8
#define CSI_MAC_LEN           6
#define CSI_PING_PERIOD_MS    100
#define CSI_WAIT_MS           1000

// Set to 1 to lock the receiver gain after the first packets
#define CSI_FORCE_GAIN        0
#define CSI_GAIN_PKT_CNT      100
#define CSI_FFT_GAIN_OFFSET   22
#define CSI_AGC_GAIN_OFFSET   23

// Structure and enum declaration
typedef void void_t;
typedef char char_t;
typedef bool boolean_t;

typedef struct
{
    wifi_pkt_rx_ctrl_t xRxCtrl;
    uint8_t uMac[CSI_MAC_LEN];
    uint8_t uFftGain;
    uint8_t uAgcGain;
    boolean_t bFirstWordInvalid;
    uint16_t uLen;
    int8_t iBuf[CSI_BUF_LEN];
} CsiPkt_t;

// Function declaration

#endif // MAIN_H
