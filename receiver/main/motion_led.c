// Include header file
#include <math.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "motion_led.h"

// Macro definition
#define MOTION_SUBCARRIER_NUM   64
#define MOTION_FIRST_SUBCARRIER 2       // First 4 bytes can be invalid
#define MOTION_SETTLE_PKT_NUM   100
#define MOTION_CALIB_PKT_NUM    300
#define MOTION_MEAN_FACTOR      0.05f   // Recent average of each subcarrier
#define MOTION_SMOOTH_FACTOR    0.08f   // Smoothing of the score
#define MOTION_ON_GAIN          1.40f   // LED on above quiet level x this
#define MOTION_OFF_GAIN         1.15f   // Motion ends below quiet level x this
#define MOTION_ON_PKT_CNT       8       // Readings in a row needed to turn on
#define MOTION_ADAPT_FACTOR     0.002f  // Slow update of the quiet level
#define MOTION_STUCK_TIME_MS    10000   // Recalibrate if on longer than this
#define MOTION_HOLD_TIME_MS     700
#define MOTION_PRINT_PKT_NUM    25

// Global variable
static const char *pgscTag = "motion";
static float_t gsfMeanAmp[MOTION_SUBCARRIER_NUM];
static float_t gsfScore;
static float_t gsfQuietSum;
static float_t gsfQuiet;
static uint32_t gsuPktCnt;
static uint32_t gsuAboveCnt;
static uint32_t gsuMotionStartTick;
static boolean_t gsbActive;
static volatile uint32_t gsuLastMotionTick;
static volatile boolean_t gsbMotionSeen;

// Extern variable and function

// Function declaration
static void_t vMotionDetect(void_t);
static void_t vMotionLedTask(void *pvArg);

// Function definition
void_t vMotionInit(void_t)
{
    ESP_ERROR_CHECK(gpio_reset_pin(MOTION_LED_GPIO));
    ESP_ERROR_CHECK(gpio_set_direction(MOTION_LED_GPIO, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(gpio_set_level(MOTION_LED_GPIO, 0));
    xTaskCreate(vMotionLedTask, "motion_led", 3072, NULL, 4, NULL);
}

void_t vMotionUpdate(const int8_t *piCsiBuf, uint16_t uLen)
{
    float_t tfAmp[MOTION_SUBCARRIER_NUM] = {0};
    float_t tfSum = 0.0f;
    float_t tfDiff = 0.0f;

    if (uLen < (MOTION_SUBCARRIER_NUM * 2))
    {
        return;
    }

    for (uint16_t tuIdx = MOTION_FIRST_SUBCARRIER;
         tuIdx < MOTION_SUBCARRIER_NUM; tuIdx++)
    {
        tfAmp[tuIdx] = (float_t)(abs(piCsiBuf[2 * tuIdx]) +
                                 abs(piCsiBuf[(2 * tuIdx) + 1]));
        tfSum += tfAmp[tuIdx];
    }

    if (tfSum <= 0.0f)
    {
        return;
    }

    // Divide by the mean so that receiver gain changes are ignored.
    // Then measure how far each subcarrier is from its recent average
    for (uint16_t tuIdx = MOTION_FIRST_SUBCARRIER;
         tuIdx < MOTION_SUBCARRIER_NUM; tuIdx++)
    {
        tfAmp[tuIdx] *= (float_t)MOTION_SUBCARRIER_NUM / tfSum;
        if (gsuPktCnt == 0)
        {
            gsfMeanAmp[tuIdx] = tfAmp[tuIdx];
        }
        tfDiff += fabsf(tfAmp[tuIdx] - gsfMeanAmp[tuIdx]);
        gsfMeanAmp[tuIdx] += MOTION_MEAN_FACTOR *
                             (tfAmp[tuIdx] - gsfMeanAmp[tuIdx]);
    }
    tfDiff /= (float_t)MOTION_SUBCARRIER_NUM;

    gsuPktCnt++;
    gsfScore += MOTION_SMOOTH_FACTOR * (tfDiff - gsfScore);
    vMotionDetect();
}

static void_t vMotionDetect(void_t)
{
    uint32_t tuNow = xTaskGetTickCount();

    if (gsuPktCnt <= MOTION_SETTLE_PKT_NUM)
    {
        return;
    }

    // Learn the quiet room level
    if (gsuPktCnt <= (MOTION_SETTLE_PKT_NUM + MOTION_CALIB_PKT_NUM))
    {
        gsfQuietSum += gsfScore;
        if (gsuPktCnt == (MOTION_SETTLE_PKT_NUM + MOTION_CALIB_PKT_NUM))
        {
            gsfQuiet = gsfQuietSum / MOTION_CALIB_PKT_NUM;
            ESP_LOGI(pgscTag, "Calibration done");
        }
        return;
    }

    if (!gsbActive)
    {
        gsuAboveCnt = (gsfScore > (gsfQuiet * MOTION_ON_GAIN)) ?
                      (gsuAboveCnt + 1) : 0;
        if (gsuAboveCnt >= MOTION_ON_PKT_CNT)
        {
            gsbActive = true;
            gsuMotionStartTick = tuNow;
        }
        else
        {
            // Follow slow changes in the room while nothing moves
            gsfQuiet += MOTION_ADAPT_FACTOR * (gsfScore - gsfQuiet);
        }
    }
    else if (gsfScore < (gsfQuiet * MOTION_OFF_GAIN))
    {
        gsbActive = false;
        gsuAboveCnt = 0;
    }
    else if ((tuNow - gsuMotionStartTick) >
             pdMS_TO_TICKS(MOTION_STUCK_TIME_MS))
    {
        // On for too long, so the quiet level itself has changed
        gsfQuiet = gsfScore;
        gsbActive = false;
        gsuAboveCnt = 0;
        ESP_LOGI(pgscTag, "Quiet level updated");
    }

    if (gsbActive)
    {
        gsuLastMotionTick = tuNow;
        gsbMotionSeen = true;
    }

    if ((gsuPktCnt % MOTION_PRINT_PKT_NUM) == 0)
    {
        ESP_LOGI(pgscTag, "Score %.3f, on above %.3f, motion %d", gsfScore,
                 gsfQuiet * MOTION_ON_GAIN, (int)gsbActive);
    }
}

boolean_t bMotionIsActive(void_t)
{
    return gsbMotionSeen &&
           ((xTaskGetTickCount() - gsuLastMotionTick) <
            pdMS_TO_TICKS(MOTION_HOLD_TIME_MS));
}

static void_t vMotionLedTask(void *pvArg)
{
    boolean_t tbLedOn = false;

    while (1)
    {
        boolean_t tbMotion = bMotionIsActive();

        if (tbMotion != tbLedOn)
        {
            tbLedOn = tbMotion;
            gpio_set_level(MOTION_LED_GPIO, tbLedOn);
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
