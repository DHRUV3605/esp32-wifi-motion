// Include header file
#include <zephyr/kernel.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/icmp.h>
#include <zephyr/net/wifi_mgmt.h>
#include <string.h>
#include <math.h>
#include <esp_wifi.h>
#include "main.h"

// Macro definition
#define CSI_SUB_CNT           (CSI_BUF_LEN / 2)
#define CSI_WINDOW_CNT        5
// 0: print the motion score, 1: print the CSI values
#define CSI_PRINT_RAW         0

// Global variable
K_MSGQ_DEFINE(gxCsiQueue, sizeof(CsiPkt_t), CSI_QUEUE_LEN, 4);
static wifi_ap_record_t gsxApInfo;
static struct net_icmp_ctx gsxPingCtx;
static struct k_thread gsxPingThread;
K_THREAD_STACK_DEFINE(gxPingStack, 3072);

// Extern variable and function

// Function declaration
static int32_t iWifiConnect(struct net_if *pxIface);
static void_t vCsiRxCallback(void_t *pvCtx, wifi_csi_info_t *pxInfo);
static esp_err_t iCsiInit(void_t);
static int iPingReplyHandler(struct net_icmp_ctx *pxCtx,
                             struct net_pkt *pxPkt,
                             struct net_icmp_ip_hdr *pxIpHdr,
                             struct net_icmp_hdr *pxIcmpHdr,
                             void_t *pvData);
static void_t vPingTask(void_t *pvIface, void_t *pvArg2, void_t *pvArg3);
static void_t vMotionUpdate(const CsiPkt_t *pxPkt);
static void_t vCsiPrint(const CsiPkt_t *pxPkt);

// Function definition
static int32_t iWifiConnect(struct net_if *pxIface)
{
    struct wifi_connect_req_params txPara = {
        .ssid = (const uint8_t *)WIFI_SSID,
        .ssid_length = strlen(WIFI_SSID),
        .psk = (const uint8_t *)WIFI_PSWD,
        .psk_length = strlen(WIFI_PSWD),
        .security = WIFI_SECURITY_TYPE_PSK,
        .band = WIFI_FREQ_BAND_2_4_GHZ,
        .channel = WIFI_CHANNEL_ANY,
        .mfp = WIFI_MFP_OPTIONAL,
    };

    return net_mgmt(NET_REQUEST_WIFI_CONNECT, pxIface, &txPara,
                    sizeof(txPara));
}

// Runs in the Wi-Fi task, so it only copies the data
static void_t vCsiRxCallback(void_t *pvCtx, wifi_csi_info_t *pxInfo)
{
    const uint8_t *ptuRaw = (const uint8_t *)pxInfo;
    CsiPkt_t txPkt;

    // Keep only the packets sent by the router
    if (memcmp(pxInfo->mac, pvCtx, CSI_MAC_LEN) != 0)
    {
        return;
    }

    txPkt.xRxCtrl = pxInfo->rx_ctrl;
    memcpy(txPkt.uMac, pxInfo->mac, CSI_MAC_LEN);
    txPkt.uFftGain = ptuRaw[CSI_FFT_GAIN_OFFSET];
    txPkt.uAgcGain = ptuRaw[CSI_AGC_GAIN_OFFSET];
    txPkt.bFirstWordInvalid = pxInfo->first_word_invalid;
    txPkt.uLen = MIN(pxInfo->len, CSI_BUF_LEN);
    memcpy(txPkt.iBuf, pxInfo->buf, txPkt.uLen);

    // Drop the packet if the queue is full
    (void_t)k_msgq_put(&gxCsiQueue, &txPkt, K_NO_WAIT);
}

static esp_err_t iCsiInit(void_t)
{
    wifi_csi_config_t txConf = {
        .lltf_en = true,
        .htltf_en = false,
        .stbc_htltf2_en = false,
        .ltf_merge_en = true,
        .channel_filter_en = true,
        .manu_scale = true,
        .shift = 1,
    };
    esp_err_t tiRet;

    tiRet = esp_wifi_set_csi_config(&txConf);
    if (tiRet == ESP_OK)
    {
        tiRet = esp_wifi_set_csi_rx_cb(vCsiRxCallback, gsxApInfo.bssid);
    }
    if (tiRet == ESP_OK)
    {
        tiRet = esp_wifi_set_csi(true);
    }

    return tiRet;
}

// The reply only has to arrive, so there is nothing to do with it
static int iPingReplyHandler(struct net_icmp_ctx *pxCtx,
                             struct net_pkt *pxPkt,
                             struct net_icmp_ip_hdr *pxIpHdr,
                             struct net_icmp_hdr *pxIcmpHdr,
                             void_t *pvData)
{
    ARG_UNUSED(pxCtx);
    ARG_UNUSED(pxPkt);
    ARG_UNUSED(pxIpHdr);
    ARG_UNUSED(pxIcmpHdr);
    ARG_UNUSED(pvData);

    return 0;
}

static void_t vPingTask(void_t *pvIface, void_t *pvArg2, void_t *pvArg3)
{
    struct net_if *ptxIface = pvIface;
    struct net_sockaddr_in txDst = { .sin_family = NET_AF_INET };
    struct net_icmp_ping_params txPara = { .data_size = 1 };

    ARG_UNUSED(pvArg2);
    ARG_UNUSED(pvArg3);

    txDst.sin_addr = net_if_ipv4_get_gw(ptxIface);

    while (1)
    {
        txPara.sequence++;
        (void_t)net_icmp_send_echo_request(&gsxPingCtx, ptxIface,
                                           (struct net_sockaddr *)&txDst,
                                           &txPara, NULL);
        k_msleep(CSI_PING_PERIOD_MS);
    }
}

// Prints how much the signal shape changed over one window of packets
static void_t vMotionUpdate(const CsiPkt_t *pxPkt)
{
    static float_t sfSum[CSI_SUB_CNT];
    static float_t sfSqSum[CSI_SUB_CNT];
    static uint32_t suCnt = 0;
    float_t tfAmp[CSI_SUB_CNT];
    float_t tfMean = 0.0f;
    float_t tfScore = 0.0f;
    float_t tfAvg;
    int32_t tiImag;
    int32_t tiReal;
    uint32_t uSub;

    if (pxPkt->uLen < CSI_BUF_LEN)
    {
        return;
    }

    // Skip the first two pairs, which can be invalid
    for (uSub = 2; uSub < CSI_SUB_CNT; uSub++)
    {
        tiImag = pxPkt->iBuf[2 * uSub];
        tiReal = pxPkt->iBuf[(2 * uSub) + 1];
        tfAmp[uSub] = sqrtf((float_t)((tiImag * tiImag) + (tiReal * tiReal)));
        tfMean += tfAmp[uSub];
    }

    tfMean /= (CSI_SUB_CNT - 2);
    if (tfMean <= 0.0f)
    {
        return;
    }

    for (uSub = 2; uSub < CSI_SUB_CNT; uSub++)
    {
        tfAmp[uSub] /= tfMean;
        sfSum[uSub] += tfAmp[uSub];
        sfSqSum[uSub] += tfAmp[uSub] * tfAmp[uSub];
    }

    suCnt++;
    if (suCnt < CSI_WINDOW_CNT)
    {
        return;
    }

    // Average variance over all subcarriers
    for (uSub = 2; uSub < CSI_SUB_CNT; uSub++)
    {
        tfAvg = sfSum[uSub] / suCnt;
        tfScore += (sfSqSum[uSub] / suCnt) - (tfAvg * tfAvg);
        sfSum[uSub] = 0.0f;
        sfSqSum[uSub] = 0.0f;
    }
    suCnt = 0;

    printk("Motion score: %d\n",
           (int)((tfScore * 10000.0f) / (CSI_SUB_CNT - 2)));
}

// One line per packet: imaginary and real value for each subcarrier
static void_t vCsiPrint(const CsiPkt_t *pxPkt)
{
    uint16_t uIndex;

    printk("CSI");
    for (uIndex = 0; uIndex < pxPkt->uLen; uIndex++)
    {
        printk(",%d", pxPkt->iBuf[uIndex]);
    }
    printk("\n");
}

int main(void)
{
    struct net_if *ptxIface = net_if_get_wifi_sta();
    CsiPkt_t txPkt;
    esp_err_t tiRet;

    // Give the Wi-Fi driver time to start
    k_msleep(CSI_WAIT_MS);

    while (iWifiConnect(ptxIface) != 0)
    {
        printk("Connect request failed, retrying\n");
        k_msleep(CSI_WAIT_MS);
    }

    // Wait until connected and DHCP has given a gateway
    while ((esp_wifi_sta_get_ap_info(&gsxApInfo) != ESP_OK) ||
           (net_if_ipv4_get_gw(ptxIface).s_addr == 0))
    {
        printk("Waiting for router\n");
        k_msleep(CSI_WAIT_MS);
    }

    tiRet = iCsiInit();
    printk("CSI init %d\n", tiRet);

    tiRet = esp_wifi_set_ps(WIFI_PS_NONE);
    printk("Power save off %d\n", tiRet);

    tiRet = esp_wifi_set_promiscuous(true);
    printk("Sniffer on %d\n", tiRet);

    (void_t)net_icmp_init_ctx(&gsxPingCtx, NET_AF_INET,
                              NET_ICMPV4_ECHO_REPLY, 0, iPingReplyHandler);
    (void_t)k_thread_create(&gsxPingThread, gxPingStack,
                            K_THREAD_STACK_SIZEOF(gxPingStack), vPingTask,
                            ptxIface, NULL, NULL, K_PRIO_PREEMPT(7), 0,
                            K_NO_WAIT);

    while (1)
    {
        k_msgq_get(&gxCsiQueue, &txPkt, K_FOREVER);
#if CSI_PRINT_RAW
        vCsiPrint(&txPkt);
        ARG_UNUSED(vMotionUpdate);
#else
        vMotionUpdate(&txPkt);
        ARG_UNUSED(vCsiPrint);
#endif // CSI_PRINT_RAW
    }

    return 0;
}
