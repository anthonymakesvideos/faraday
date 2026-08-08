#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_rom_sys.h"
#include "esp_log.h"

// -------------------- Pins --------------------
#define EN_PIN   GPIO_NUM_13
#define DIR_PIN  GPIO_NUM_14
#define STEP_PIN GPIO_NUM_12

// UART pins (same as Serial2 in Arduino)
#define UART_PORT      UART_NUM_2
#define UART_TX_PIN    GPIO_NUM_17
#define UART_RX_PIN    GPIO_NUM_16

static const char *TAG = "TMC2209";

// -------------------- GPIO SETUP --------------------
static void setup_gpio()
{
    gpio_config_t io_conf = {};

    io_conf.pin_bit_mask =
        (1ULL << EN_PIN) |
        (1ULL << DIR_PIN) |
        (1ULL << STEP_PIN);

    io_conf.mode = GPIO_MODE_OUTPUT;
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io_conf.intr_type = GPIO_INTR_DISABLE;

    gpio_config(&io_conf);

    gpio_set_level(EN_PIN, 0); // enable driver
}

// -------------------- UART SETUP --------------------
static void setup_uart()
{
    uart_config_t uart_config = {};
    uart_config.baud_rate = 115200;
    uart_config.data_bits = UART_DATA_8_BITS;
    uart_config.parity    = UART_PARITY_DISABLE;
    uart_config.stop_bits = UART_STOP_BITS_1;
    uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_config.source_clk = UART_SCLK_DEFAULT;

    uart_param_config(UART_PORT, &uart_config);

    uart_set_pin(UART_PORT,
                 UART_TX_PIN,
                 UART_RX_PIN,
                 UART_PIN_NO_CHANGE,
                 UART_PIN_NO_CHANGE);

    uart_driver_install(UART_PORT, 256, 0, 0, NULL, 0);
}

// -------------------- TMC2209 INIT (minimal placeholder) --------------------
// NOTE: This replaces TMCStepper ONLY at a basic level.
// Full register protocol is optional later.
static void tmc2209_init()
{
    ESP_LOGI(TAG, "Initializing TMC2209 (UART ready)");

    // In real TMCStepper you would configure registers here.
    // For now we just confirm UART works.

    uint8_t test[] = {0x05, 0x00, 0x00, 0x00};
    uart_write_bytes(UART_PORT, (const char*)test, sizeof(test));
}

// -------------------- STEP PULSE --------------------
static inline void step_pulse()
{
    gpio_set_level(STEP_PIN, 1);
    esp_rom_delay_us(500);
    gpio_set_level(STEP_PIN, 0);
    esp_rom_delay_us(500);
}

// -------------------- MAIN --------------------
extern "C" void app_main(void)
{
    setup_gpio();
    setup_uart();
    tmc2209_init();

    ESP_LOGI(TAG, "TMC2209 Initialized");

    while (1)
    {
        // Forward
        gpio_set_level(DIR_PIN, 1);

        for (int i = 0; i < 3200; i++) {
            step_pulse();
        }

        // vTaskDelay(pdMS_TO_TICKS(1000));

        // Reverse
        // gpio_set_level(DIR_PIN, 0);

        // for (int i = 0; i < 3200; i++) {
        //     step_pulse();
        // }

        // vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
