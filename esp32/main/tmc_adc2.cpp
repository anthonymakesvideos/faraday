#include <stdio.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/i2c_master.h"
#include "driver/mcpwm_prelude.h"

static const char *TAG = "TMC2209";

// ==================== PIN DEFINITIONS ====================
#define EN_PIN      GPIO_NUM_13
#define DIR_PIN     GPIO_NUM_14
#define STEP_PIN    GPIO_NUM_12

#define UART_TX     GPIO_NUM_17
#define UART_RX     GPIO_NUM_16
#define UART_PORT   UART_NUM_2

#define I2C_SDA     GPIO_NUM_21
#define I2C_SCL     GPIO_NUM_22
#define I2C_PORT    I2C_NUM_0

// TMC2209 Registers
#define TMC2209_REG_GCONF      0x00
#define TMC2209_REG_IHOLD_IRUN 0x10
#define TMC2209_REG_CHOPCONF   0x6C
#define TMC2209_REG_PWMCONF    0x70

static i2c_master_bus_handle_t i2c_bus = NULL;
static i2c_master_dev_handle_t as5600_handle = NULL;
static i2c_master_dev_handle_t mcp3424_handle = NULL;

// MCPWM handles
static mcpwm_timer_handle_t mcpwm_timer = NULL;
static mcpwm_oper_handle_t mcpwm_oper = NULL;
static mcpwm_cmpr_handle_t mcpwm_cmp = NULL;
static mcpwm_gen_handle_t mcpwm_gen = NULL;

// ====================== GPIO ======================
static void setup_gpio() {
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL<<EN_PIN) | (1ULL<<DIR_PIN) | (1ULL<<STEP_PIN),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io_conf);
    gpio_set_level(EN_PIN, 0);   // Enable TMC2209
    gpio_set_level(DIR_PIN, 1);  // Direction
}

// ====================== UART ======================
static void setup_uart() {
    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    uart_param_config(UART_PORT, &uart_config);
    uart_set_pin(UART_PORT, UART_TX, UART_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    uart_driver_install(UART_PORT, 512, 0, 0, NULL, 0);
}

// ====================== TMC2209 ======================
static void tmc2209_write_reg(uint8_t reg, uint32_t value) {
    uint8_t data[8] = {0x05, 0x00, reg | 0x80};
    data[3] = (value >> 24) & 0xFF;
    data[4] = (value >> 16) & 0xFF;
    data[5] = (value >> 8) & 0xFF;
    data[6] = value & 0xFF;

    uint8_t crc = 0;
    for (int i = 0; i < 7; i++) crc ^= data[i];
    data[7] = crc;

    uart_write_bytes(UART_PORT, data, 8);
    vTaskDelay(pdMS_TO_TICKS(2));
}

static void tmc2209_init() {
    ESP_LOGI(TAG, "Initializing TMC2209...");

    tmc2209_write_reg(TMC2209_REG_GCONF,      0x00000004); // Basic settings
    tmc2209_write_reg(TMC2209_REG_IHOLD_IRUN, 0x00001F1F); // Max current
    tmc2209_write_reg(TMC2209_REG_CHOPCONF,   0x00010053); // 256 microsteps
    tmc2209_write_reg(TMC2209_REG_PWMCONF,    0x00050480); // StealthChop

    ESP_LOGI(TAG, "TMC2209 configured (256 microsteps)");
}

// ====================== MCPWM ======================
static void stepper_mcpwm_init() {
    mcpwm_timer_config_t timer_cfg = {
        .group_id = 0,
        .clk_src = MCPWM_TIMER_CLK_SRC_DEFAULT,
        .resolution_hz = 1'000'000,
        .period_ticks = 2000,
        .count_mode = MCPWM_TIMER_COUNT_MODE_UP,
    };
    ESP_ERROR_CHECK(mcpwm_new_timer(&timer_cfg, &mcpwm_timer));

    mcpwm_operator_config_t oper_cfg = {.group_id = 0};
    ESP_ERROR_CHECK(mcpwm_new_operator(&oper_cfg, &mcpwm_oper));
    ESP_ERROR_CHECK(mcpwm_operator_connect_timer(mcpwm_oper, mcpwm_timer));

    mcpwm_comparator_config_t cmp_cfg = {};
    ESP_ERROR_CHECK(mcpwm_new_comparator(mcpwm_oper, &cmp_cfg, &mcpwm_cmp));

    mcpwm_generator_config_t gen_cfg = {.gen_gpio_num = STEP_PIN};
    ESP_ERROR_CHECK(mcpwm_new_generator(mcpwm_oper, &gen_cfg, &mcpwm_gen));

    ESP_ERROR_CHECK(mcpwm_generator_set_action_on_timer_event(mcpwm_gen,
        MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, MCPWM_TIMER_EVENT_EMPTY, MCPWM_GEN_ACTION_HIGH)));

    ESP_ERROR_CHECK(mcpwm_generator_set_action_on_compare_event(mcpwm_gen,
        MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP, mcpwm_cmp, MCPWM_GEN_ACTION_LOW)));

    ESP_ERROR_CHECK(mcpwm_timer_enable(mcpwm_timer));
    ESP_ERROR_CHECK(mcpwm_timer_start_stop(mcpwm_timer, MCPWM_TIMER_START_NO_STOP));
}

static void set_step_frequency(float freq_hz) {
    if (freq_hz < 1.0f) freq_hz = 1.0f;
    uint32_t period_ticks = (uint32_t)(1'000'000.0f / freq_hz);
    if (period_ticks < 10) period_ticks = 10;
    mcpwm_timer_set_period(mcpwm_timer, period_ticks);
}

// ====================== I2C ======================
static void setup_i2c() {
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_PORT,
        .sda_io_num = I2C_SDA,
        .scl_io_num = I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &i2c_bus));

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .scl_speed_hz = 400000,
    };

    dev_cfg.device_address = 0x36;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(i2c_bus, &dev_cfg, &as5600_handle));

    dev_cfg.device_address = 0x68;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(i2c_bus, &dev_cfg, &mcp3424_handle));
}

// ====================== TASKS ======================
void as5600_task(void *arg) {
    while (1) {
        uint8_t reg = 0x0E;
        uint8_t data[2];
        if (i2c_master_transmit_receive(as5600_handle, &reg, 1, data, 2, pdMS_TO_TICKS(50)) == ESP_OK) {
            uint16_t raw = ((uint16_t)data[0] << 8) | data[1];
            float angle = (raw & 0x0FFF) * 360.0f / 4096.0f;
            int64_t t = esp_timer_get_time();
            printf("ANGLE,%lld,%.3f\n", t, angle);
        }
        vTaskDelay(pdMS_TO_TICKS(40));
    }
}

void adc_task(void *arg) {
    while (1) {
        // TODO: Replace with your real MCP3424 read if needed
        int64_t t = esp_timer_get_time();
        printf("ADC,%lld,0.071234\n", t);
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void motion_task(void *arg) {
    gpio_set_level(DIR_PIN, 1);
    float target_freq = 800.0f;     // Adjust to your liking
    float current_freq = 0.0f;

    while (1) {
        if (current_freq < target_freq) {
            current_freq += 600.0f * 0.02f;   // Smooth ramp
            if (current_freq > target_freq) current_freq = target_freq;
        }
        set_step_frequency(current_freq);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

// ====================== MAIN ======================
extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Starting TMC2209 System");

    setup_gpio();
    setup_uart();           
    setup_i2c();
    tmc2209_init();
    stepper_mcpwm_init();

    xTaskCreate(as5600_task, "as5600", 4096, NULL, 6, NULL);
    xTaskCreate(adc_task,    "adc",    4096, NULL, 5, NULL);
    xTaskCreate(motion_task, "motion", 4096, NULL, 5, NULL);

    while (1) vTaskDelay(pdMS_TO_TICKS(1000));
}