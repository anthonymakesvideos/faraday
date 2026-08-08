#include <stdio.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/i2c_master.h"
#include "esp_adc/adc_oneshot.h"

#include "esp_log.h"

#include "esp_rom_sys.h"
#include "esp_err.h"

// TMC2209 Pins
#define EN_PIN	  GPIO_NUM_13
#define DIR_PIN   GPIO_NUM_14
#define STEP_PIN  GPIO_NUM_12

#define UART_TX   GPIO_NUM_17
#define UART_RX   GPIO_NUM_16

#define UART_PORT UART_NUM_2

// I2C / AS5600
#define I2C_PORT          I2C_NUM_0
#define I2C_SDA           GPIO_NUM_21
#define I2C_SCL           GPIO_NUM_22
#define I2C_FREQ          100000

#define AS5600_ADDR       0x36
#define AS5600_ANGLE_MSB  0x0E

static i2c_master_dev_handle_t as5600_handle = NULL;

// ADC INPUTS
#define HALL_ADC_CHANNEL ADC_CHANNEL_6   // GPIO34
#define EMF_ADC_CHANNEL  ADC_CHANNEL_7   // GPIO35

static adc_oneshot_unit_handle_t adc_handle;

// LOG TAG
static const char *TAG = "STREAM";

// =====================================================
// GPIO Setup
// =====================================================

static void setup_gpio() {
    gpio_config_t io_conf = {};

    io_conf.pin_bit_mask = 
        (1ULL << EN_PIN) |
        (1ULL << DIR_PIN) |
        (1ULL << STEP_PIN);

    io_conf.mode = GPIO_MODE_OUTPUT;

    gpio_config(&io_conf);

    gpio_set_level(EN_PIN, 0);
}

// =====================================================
// UART Setup
// =====================================================

static void setup_uart() {
    uart_config_t uart_config = {};

    uart_config.baud_rate = 115200;
    uart_config.data_bits = UART_DATA_8_BITS;
    uart_config.parity = UART_PARITY_DISABLE;
    uart_config.stop_bits = UART_STOP_BITS_1;
    uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;

    ESP_ERROR_CHECK(
        uart_param_config(UART_PORT, &uart_config)
    );

    ESP_ERROR_CHECK(
        uart_set_pin(
            UART_PORT,
            UART_TX,
            UART_RX,
            UART_PIN_NO_CHANGE,
            UART_PIN_NO_CHANGE
        )
    );

    ESP_ERROR_CHECK(
        uart_driver_install(UART_PORT, 256, 0, 0, NULL, 0)
    );
}

// =====================================================
// I2C SETUP
// =====================================================

static void setup_i2c()
{
    i2c_master_bus_config_t bus_config = {};

    bus_config.i2c_port = I2C_PORT;
    bus_config.sda_io_num = I2C_SDA;
    bus_config.scl_io_num = I2C_SCL;
    bus_config.clk_source = I2C_CLK_SRC_DEFAULT;

    i2c_master_bus_handle_t bus_handle;

    ESP_ERROR_CHECK(
        i2c_new_master_bus(&bus_config, &bus_handle)
    );

    i2c_device_config_t dev_config = {};

    dev_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_config.device_address = AS5600_ADDR;
    dev_config.scl_speed_hz = I2C_FREQ;

    ESP_ERROR_CHECK(
        i2c_master_bus_add_device(
            bus_handle, 
            &dev_config, 
            &as5600_handle
        )
    );
}

// =====================================================
// ADC SETUP
// =====================================================

static void setup_adc()
{
    adc_oneshot_unit_init_cfg_t adc_config = {
        .unit_id = ADC_UNIT_1,
        .clk_src = (adc_oneshot_clk_src_t)0, // ADC_CLK_SRC_DEFAULT
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };  

    ESP_ERROR_CHECK(
        adc_oneshot_new_unit(&adc_config, &adc_handle)
    );

    adc_oneshot_chan_cfg_t chan_config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };

    ESP_ERROR_CHECK(
        adc_oneshot_config_channel(
            adc_handle, 
            HALL_ADC_CHANNEL, 
            &chan_config)
    );

    ESP_ERROR_CHECK(
        adc_oneshot_config_channel(
            adc_handle, 
            EMF_ADC_CHANNEL, 
            &chan_config)
    );
}

// =====================================================
// AS5600 READ
// =====================================================

static float read_as5600_degrees()
{
    uint8_t reg = AS5600_ANGLE_MSB;
    uint8_t data[2];

    esp_err_t err = i2c_master_transmit_receive(
        as5600_handle,
        &reg, 
        1,
        data, 
        2,
        pdMS_TO_TICKS(100)
    );

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to read AS5600: %s", esp_err_to_name(err));
        return -1.0f;
    }

    uint16_t raw = ((uint16_t)data[0] << 8) | data[1];

    raw &= 0x0FFF; // 12 bits

    return (raw * 360.0f) / 4096.0f;
}

// =====================================================
// ADC READS
// =====================================================

static float read_hall_adc()
{
    int value;

    adc_oneshot_read(
        adc_handle, 
        HALL_ADC_CHANNEL, 
        &value
    );

    return value;
}

static int read_emf_adc()
{
    int value;

    adc_oneshot_read(
        adc_handle, 
        EMF_ADC_CHANNEL, 
        &value
    );

    return value;
}

// =====================================================
// STEPPER CONTROL
// =====================================================

static inline void step_pulse()
{
    gpio_set_level(STEP_PIN, 1);
    esp_rom_delay_us(500);

    // gpio_set_level(STEP_PIN, 0);
    // esp_rom_delay_us(500);
}

// =====================================================
// MAIN
// =====================================================

extern "C" void app_main()
{
    setup_gpio();
    setup_uart();
    setup_i2c();
    setup_adc();

    ESP_LOGI(TAG, "Setup complete, starting main loop...");

    while (true)
    {
        gpio_set_level(DIR_PIN, 1);

        for (int i = 0; i < 200; i++)
        {
            step_pulse();
        }

        float angle = read_as5600_degrees();
        float hall = read_hall_adc();
        float emf = read_emf_adc();

        printf("%.2f,%.2f,%.2f\n", 
            angle, 
            hall, 
            emf);

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}