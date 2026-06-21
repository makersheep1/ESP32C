
#include "esp_log.h"
#include "esp_task_wdt.h"

#include "hal/gpio_ll.h"
#include "driver/gpio.h"

#include "common.hpp"
#include "multi_servo.hpp"
#include "protocol.hpp"
#include "storage.hpp"
#include "esp_lua.hpp"
#include "display.hpp"


// 舵机初始化
static const MultiServo::ServoData g_servos[] = {
    { GPIO_NUM_3, LEDC_CHANNEL_0, 60, 210, 135 },
    { GPIO_NUM_4, LEDC_CHANNEL_1, 0, 50, 0 },
};

MultiServo *g_servo_controller = new MultiServo(g_servos, 2, 270, SERVO_MIN_US, SERVO_MAX_US, SERVO_FREQ_HZ);


extern "C" void app_main(void)
{

#ifdef ENABLE_WATCHDOG
    esp_task_wdt_config_t wdt = {
        .timeout_ms = 2000,
        .idle_core_mask = 0,
        .trigger_panic = true
    };
    esp_task_wdt_reconfigure(&wdt);
    esp_task_wdt_add(NULL);
#else
    esp_task_wdt_deinit();
#endif

    gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT);

#ifdef ENABLE_DISPLAY
    ESP_ERROR_CHECK(display_init());
#endif

    ESP_ERROR_CHECK(g_servo_controller->init());
    ESP_ERROR_CHECK(littlefs_init());
    ESP_ERROR_CHECK(lua_init());

    ESP_ERROR_CHECK(board_uart_init());
    configASSERT(xTaskCreate(&board_uart_task, "board_uart", 4096, NULL, 10, NULL) == pdPASS);

    ESP_ERROR_CHECK(wakeup_uart_init());
    configASSERT(xTaskCreate(&wakeup_uart_task, "wakeup_uart", 4096, NULL, 10, NULL) == pdPASS);

    configASSERT(xTaskCreate(&servo_update_task, "servo_update", 4096, NULL, 15, NULL) == pdPASS);
    configASSERT(xTaskCreate(&display_update_task, "display_update", 2048, NULL, 10, NULL) == pdPASS);

    esp_log_level_set("*", ESP_LOG_NONE);

    for (;;) {

#ifdef ENABLE_WATCHDOG
        esp_task_wdt_reset();
#endif

        GPIO.out.val ^= (1 << LED_GPIO);

        vTaskDelay(pdMS_TO_TICKS(500));

    }

}
