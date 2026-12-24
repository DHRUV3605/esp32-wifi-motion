// Include header file
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "app_conf.h"

// Macro definition
#define WIFI_DFLT_CHANNEL   11      // Used if the router is not found
#define ESPNOW_TX_PERIOD_MS 10

// Global variable
static const char *pgscTag = "sender";
static uint8_t gsuChannelNum = WIFI_DFLT_CHANNEL;
// The receiver accepts packets from this address only
static const uint8_t gsuSenderAddr[6] = {0x1a, 0x00, 0x00, 0x00, 0x00, 0x00};
static const uint8_t gsuBcastAddr[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

// Extern variable and function

// Function declaration
static void vWifiInit(void);
static uint8_t uWifiFindChannel(void);
static void vEspNowInit(void);

// Function definition
void app_main(void)
{
    uint32_t tuPktCnt = 0;
    esp_err_t txErr = nvs_flash_init();

    if ((txErr == ESP_ERR_NVS_NO_FREE_PAGES) ||
        (txErr == ESP_ERR_NVS_NEW_VERSION_FOUND))
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        txErr = nvs_flash_init();
    }
    ESP_ERROR_CHECK(txErr);

    vWifiInit();
    vEspNowInit();
    ESP_LOGI(pgscTag, "Sending on channel %d", gsuChannelNum);

    while (1)
    {
        esp_now_send(gsuBcastAddr, (const uint8_t *)&tuPktCnt,
                     sizeof(tuPktCnt));
        tuPktCnt++;
        vTaskDelay(pdMS_TO_TICKS(ESPNOW_TX_PERIOD_MS));
    }
}

static void vWifiInit(void)
{
    wifi_init_config_t txConf = WIFI_INIT_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_wifi_init(&txConf));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    gsuChannelNum = uWifiFindChannel();
    ESP_ERROR_CHECK(esp_wifi_set_channel(gsuChannelNum,
                                         WIFI_SECOND_CHAN_NONE));
    ESP_ERROR_CHECK(esp_wifi_set_mac(WIFI_IF_STA, gsuSenderAddr));
}

static uint8_t uWifiFindChannel(void)
{
    wifi_scan_config_t txScanConf = {
        .ssid = (uint8_t *)WIFI_SSID_NAME,
    };
    wifi_ap_record_t txRecord = {0};
    uint16_t tuRecordNum = 1;

    ESP_ERROR_CHECK(esp_wifi_scan_start(&txScanConf, true));
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&tuRecordNum, &txRecord));

    if (tuRecordNum == 0)
    {
        ESP_LOGW(pgscTag, "Router not found, using default channel");
        return WIFI_DFLT_CHANNEL;
    }

    return txRecord.primary;
}

static void vEspNowInit(void)
{
    esp_now_peer_info_t txPeer = {
        .channel = gsuChannelNum,
        .ifidx = WIFI_IF_STA,
        .encrypt = false,
        .peer_addr = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff},
    };
    // CSI needs an OFDM rate; the default ESP-NOW rate gives none
    esp_now_rate_config_t txRate = {
        .phymode = WIFI_PHY_MODE_HT20,
        .rate = WIFI_PHY_RATE_MCS0_LGI,
    };

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_add_peer(&txPeer));
    ESP_ERROR_CHECK(esp_now_set_peer_rate_config(gsuBcastAddr, &txRate));
}
