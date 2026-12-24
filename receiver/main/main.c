// Include header file
#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "app_conf.h"
#include "motion_led.h"
#include "notify.h"

// Macro definition
// Global variable
static const char *pgscTag = "receiver";
static const uint8_t gsuSenderAddr[6] = {0x1a, 0x00, 0x00, 0x00, 0x00, 0x00};

// Extern variable and function

// Function declaration
static void vWifiInit(void);
static void vWifiEventCb(void *pvArg, esp_event_base_t txBase,
                         int32_t liEventId, void *pvData);
static void vWifiCsiInit(void);
static void vWifiCsiRxCb(void *pvCtx, wifi_csi_info_t *pxInfo);

// Function definition
void app_main(void)
{
    esp_err_t txErr = nvs_flash_init();

    if ((txErr == ESP_ERR_NVS_NO_FREE_PAGES) ||
        (txErr == ESP_ERR_NVS_NEW_VERSION_FOUND))
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        txErr = nvs_flash_init();
    }
    ESP_ERROR_CHECK(txErr);

    vMotionInit();
    vWifiInit();
    vWifiCsiInit();
    vNotifyInit();
}

static void vWifiInit(void)
{
    wifi_init_config_t txConf = WIFI_INIT_CONFIG_DEFAULT();
    wifi_config_t txStaConf = {
        .sta = {
            .ssid = WIFI_SSID_NAME,
            .password = WIFI_PSWD_VAL,
        },
    };

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               vWifiEventCb, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               vWifiEventCb, NULL));
    ESP_ERROR_CHECK(esp_wifi_init(&txConf));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &txStaConf));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
}

static void vWifiEventCb(void *pvArg, esp_event_base_t txBase,
                         int32_t liEventId, void *pvData)
{
    if (txBase == IP_EVENT)
    {
        wifi_ap_record_t txRecord = {0};

        if (esp_wifi_sta_get_ap_info(&txRecord) == ESP_OK)
        {
            ESP_LOGI(pgscTag, "Wi-Fi connected on channel %d",
                     txRecord.primary);
        }
    }
    else if ((liEventId == WIFI_EVENT_STA_START) ||
             (liEventId == WIFI_EVENT_STA_DISCONNECTED))
    {
        ESP_LOGI(pgscTag, "Connecting to Wi-Fi");
        esp_wifi_connect();
    }
}

static void vWifiCsiInit(void)
{
    wifi_csi_config_t txCsiConf = {
        .lltf_en = true,
        .htltf_en = true,
        .stbc_htltf2_en = true,
        .ltf_merge_en = true,
        .channel_filter_en = true,
        .manu_scale = false,
        .shift = false,
    };

    ESP_ERROR_CHECK(esp_wifi_set_promiscuous(true));
    ESP_ERROR_CHECK(esp_wifi_set_csi_config(&txCsiConf));
    ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(vWifiCsiRxCb, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_csi(true));
}

static void vWifiCsiRxCb(void *pvCtx, wifi_csi_info_t *pxInfo)
{
    if ((pxInfo == NULL) || (pxInfo->buf == NULL))
    {
        return;
    }

    if (memcmp(pxInfo->mac, gsuSenderAddr, sizeof(gsuSenderAddr)) != 0)
    {
        return;
    }

    vMotionUpdate(pxInfo->buf, pxInfo->len);
}
