// Include header file
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "app_conf.h"
#include "motion_led.h"
#include "notify.h"

// Macro definition
#define NOTIFY_POLL_TIME_MS     100
#define NOTIFY_REPEAT_TIME_MS   1000

// Global variable
static const char *pgscTag = "notify";

// Extern variable and function

// Function declaration
static void vNotifySend(void);
static void vNotifyTask(void *pvArg);

// Function definition
void vNotifyInit(void)
{
    xTaskCreate(vNotifyTask, "notify", 8192, NULL, 3, NULL);
}

static void vNotifySend(void)
{
    esp_http_client_config_t txConf = {
        .url = SERVER_URL,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 5000,
    };
    esp_http_client_handle_t txClient = esp_http_client_init(&txConf);
    esp_err_t txErr;

    if (txClient == NULL)
    {
        return;
    }

    esp_http_client_set_post_field(txClient, "motion", strlen("motion"));
    txErr = esp_http_client_perform(txClient);

    if ((txErr == ESP_OK) &&
        (esp_http_client_get_status_code(txClient) == 200))
    {
        ESP_LOGI(pgscTag, "Event sent to the website");
    }
    else
    {
        ESP_LOGW(pgscTag, "Send failed: %s, status %d", esp_err_to_name(txErr),
                 esp_http_client_get_status_code(txClient));
    }

    esp_http_client_cleanup(txClient);
}

static void vNotifyTask(void *pvArg)
{
    bool tbSentOnce = false;
    TickType_t tuLastSentTick = 0;

    ESP_LOGI(pgscTag, "Website address: %s", SERVER_URL);

    while (1)
    {
        // Keep reporting for as long as the LED is on
        if (bMotionIsActive() &&
            (!tbSentOnce || ((xTaskGetTickCount() - tuLastSentTick) >=
                             pdMS_TO_TICKS(NOTIFY_REPEAT_TIME_MS))))
        {
            ESP_LOGI(pgscTag, "Motion, sending to website");
            vNotifySend();
            tuLastSentTick = xTaskGetTickCount();
            tbSentOnce = true;
        }

        vTaskDelay(pdMS_TO_TICKS(NOTIFY_POLL_TIME_MS));
    }
}
