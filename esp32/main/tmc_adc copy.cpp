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

#include "esp_rom_sys.h"

#include "soc/clk_tree_defs.h"
#include <esp_err.h>

#define UART_PORT UART_NUM_2

// TMC2209 Pins

#define EN_PIN	  GPIO_NUM_13
#define DIR_PIN   GPIO_NUM_14
#define STEP_PIN  GPIO_NUM_12

#define UART_TX   GPIO_NUM_17
#define UART_RX   GPIO_NUM_16

// AS5600 I2C

#define I2C_PORT  I2C_NUM_0
#define I2C_SDA   GPIO_NUM_21
#define I2C_SCL   GPIO_NUM_22
#define I2C_FREQ  100000

#define AS5600_ADDR      0x36
#define AS5600_ANGLE_MSB 0x0E

static const char *TAG = "TMC2209";

static i2c_master_bus_handle_t i2c_bus_handle = NULL;
static i2c_master_dev_handle_t as5600_handle = NULL;
static i2c_master_dev_handle_t mcp3424_handle = NULL;

// GPIO Setup

static void setup_gpio() {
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

	gpio_set_level(EN_PIN, 0);
}

// UART Setup

static void setup_uart() {
	uart_config_t uart_config = {};

	uart_config.baud_rate = 115200;
	uart_config.data_bits = UART_DATA_8_BITS;
	uart_config.parity = UART_PARITY_DISABLE;
	uart_config.stop_bits = UART_STOP_BITS_1;
	uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
	uart_config.source_clk = UART_SCLK_DEFAULT;

	uart_param_config(UART_PORT, &uart_config);

	uart_set_pin(
		UART_PORT,
		UART_TX,
		UART_RX,
		UART_PIN_NO_CHANGE,
		UART_PIN_NO_CHANGE
	);

	uart_driver_install(UART_PORT, 256, 0, 0, NULL, 0);
}

// TMC2209 Init

static void tmc2209_init()
{
    ESP_LOGI(TAG, "Initializing TMC2209");

    gpio_set_level(EN_PIN, 0);

    ESP_LOGI(TAG, "TMC2209 enabled");
}

//MCPWM Setup

static mcpwm_cmpr_handle_t comparator = NULL;
static mcpwm_gen_handle_t generator = NULL;
static mcpwm_timer_handle_t timer = NULL;
static mcpwm_oper_handle_t oper = NULL;

static void stepper_mcpwm_init()
{
    mcpwm_timer_config_t timer_config = {};
    timer_config.group_id = 0;
    timer_config.clk_src = MCPWM_TIMER_CLK_SRC_DEFAULT;
    timer_config.resolution_hz = 1000000;
    timer_config.period_ticks = 1000;
    timer_config.count_mode = mcpwm_timer_count_mode_t::MCPWM_TIMER_COUNT_MODE_UP;
    

    ESP_ERROR_CHECK(
        mcpwm_new_timer(&timer_config, &timer)
    );

    mcpwm_operator_config_t operator_config = {
        .group_id = 0,
    };

    ESP_ERROR_CHECK(
        mcpwm_new_operator(&operator_config, &oper)
    );

    ESP_ERROR_CHECK(
        mcpwm_operator_connect_timer(oper, timer)
    );

    mcpwm_comparator_config_t cmp_config = {};

    ESP_ERROR_CHECK(
        mcpwm_new_comparator(oper,
                             &cmp_config,
                             &comparator)
    );

    ESP_ERROR_CHECK(
        mcpwm_comparator_set_compare_value(
            comparator,
            10
        )
    );

    mcpwm_generator_config_t gen_config = {
        .gen_gpio_num = STEP_PIN
    };

    ESP_ERROR_CHECK(
        mcpwm_new_generator(
            oper,
            &gen_config,
            &generator
        )
    );

    ESP_ERROR_CHECK(
        mcpwm_generator_set_action_on_timer_event(
            generator,
            MCPWM_GEN_TIMER_EVENT_ACTION(
                MCPWM_TIMER_DIRECTION_UP,
                MCPWM_TIMER_EVENT_EMPTY,
                MCPWM_GEN_ACTION_HIGH
            )
        )
    );

    ESP_ERROR_CHECK(
        mcpwm_generator_set_action_on_compare_event(
            generator,
            MCPWM_GEN_COMPARE_EVENT_ACTION(
                MCPWM_TIMER_DIRECTION_UP,
                comparator,
                MCPWM_GEN_ACTION_LOW
            )
        )
    );

    ESP_ERROR_CHECK(
        mcpwm_timer_enable(timer)
    );

    ESP_ERROR_CHECK(
        mcpwm_timer_start_stop(
            timer,
            MCPWM_TIMER_START_NO_STOP
        )
    );
}

static void set_step_frequency(float steps_per_sec)
{
    if (steps_per_sec < 1)
        steps_per_sec = 1;

    uint32_t period =
        (uint32_t)(1000000.0f / steps_per_sec);

    ESP_ERROR_CHECK(
        mcpwm_timer_set_period(timer, period)
    );
}

static float current_speed = 0;

void update_motion(float target_speed)
{
	float accel = 5000.0f; // steps/s^2 // 1000.0f next time

	if (current_speed < target_speed) {
		current_speed += accel * 0.01f; // assuming this function is called every 10 ms
		if (current_speed > target_speed) {
			current_speed = target_speed;
		}
	} else if (current_speed > target_speed) {
		current_speed -= accel * 0.01f;
		if (current_speed < target_speed) {
			current_speed = target_speed;
		}
	}

	set_step_frequency(current_speed);
}

void motion_task(void *arg)
{
    gpio_set_level(DIR_PIN, 1);

    float target_speed = 1000;

    while (1)
    {
        update_motion(target_speed);

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// I2C Setup

static void setup_i2c() {
	i2c_master_bus_config_t bus_config = {};

	bus_config.i2c_port = I2C_PORT;
	bus_config.sda_io_num = I2C_SDA;
	bus_config.scl_io_num = I2C_SCL;
	bus_config.clk_source = I2C_CLK_SRC_DEFAULT;

	i2c_bus_handle = NULL;

	ESP_ERROR_CHECK(
		i2c_new_master_bus(
			&bus_config, 
			&i2c_bus_handle
		)
	);

	ESP_LOGI(TAG, "I2C bus created");

	// Scan bus
	// ESP_LOGI(TAG, "Scanning I2C bus...");

	// for(uint8_t addr = 1; addr < 127; addr++) {
	// 	esp_err_t err =
	// 		i2c_master_probe(
	// 			i2c_bus_handle,
	// 			addr,
	// 			pdMS_TO_TICKS(50)
	// 		);

	// 	if (err == ESP_OK) {
	// 		ESP_LOGI(
	// 			TAG,
	// 			"Found device at 0x%02X",
	// 			addr
	// 		);
	// 	}
	// }

	// AS5600 Initialization
	i2c_device_config_t dev_config = {};

	dev_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
	dev_config.device_address = AS5600_ADDR;
	dev_config.scl_speed_hz = I2C_FREQ;

	i2c_device_config_t adc_config = {};

	adc_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
	adc_config.device_address = 0x68;
	adc_config.scl_speed_hz = I2C_FREQ;

	ESP_ERROR_CHECK(
		i2c_master_bus_add_device(
			i2c_bus_handle,
			&dev_config,
			&as5600_handle
		)
	);

	ESP_ERROR_CHECK(
		i2c_master_bus_add_device(
			i2c_bus_handle,
			&adc_config,
			&mcp3424_handle
		)
	);

	ESP_LOGI(
		TAG,
		"AS5600 handle=%p",
		as5600_handle
	);

	// Verify AS5600
	{
		uint8_t reg = 0x0c;
		uint8_t data = 0;

		esp_err_t err =
			i2c_master_transmit_receive(
				as5600_handle,
				&reg,
				1,
				&data,
				1,
				pdMS_TO_TICKS(100)
			);
		
		ESP_LOGI(
			TAG,
			"AS5600: err=%s data=0x%02X",
			esp_err_to_name(err),
			data
		);
	}
}

// AS5600 Read

static bool read_angle_degrees(float *angle_out) {
	uint8_t reg = AS5600_ANGLE_MSB;
	uint8_t data[2];

		for (int i = 0; i < 3; i++) {
			esp_err_t err = i2c_master_transmit_receive(
				as5600_handle,
				&reg,
				1,
				data,
				2,
				pdMS_TO_TICKS(100)
			);

			if (err == ESP_OK) {
				uint16_t raw = 
					((uint16_t)data[0] << 8) |
					data[1];

				raw &= 0x0FFF;

				*angle_out = (raw * 360.0f) / 4096.0f;
				return true;
			} 
			
			ESP_LOGW(TAG, "AS5600 read failed (attempt %d): %s", i+1, esp_err_to_name(err));
			vTaskDelay(pdMS_TO_TICKS(10));
		}
		
		return false;
}

// Angle read task

void as5600_task(void *arg) {
	float angle;

	while (1) {
		if (read_angle_degrees(&angle)) {
			int64_t t = esp_timer_get_time();
			printf("ANGLE,%lld,%.3f\n", t, angle);
		}

		vTaskDelay(pdMS_TO_TICKS(50));
	}
}

// MCP3424 Read

bool read_mcp3424(float *voltage)
// bool read_mcp3424(uint8_t data[3])
{
	uint8_t cfg =
		(1 << 7) | // Start conversion
		(1 << 5) | // Channel 2
		(1 << 4) | // Single-Shot mode
		(2 << 2) | // 16-bit resolution (15 SPS)
		(0 << 0);  // PGA Gain = 1

	esp_err_t err = i2c_master_transmit(
			mcp3424_handle,
			&cfg,
			1,
			pdMS_TO_TICKS(100)
		);

	if (err != ESP_OK) {
		ESP_LOGW(TAG, "ADC config write failed");
		return false;
	}

	vTaskDelay(pdMS_TO_TICKS(50)); // Wait for conversion to complete

	uint8_t data[3];

	err = i2c_master_receive(
			mcp3424_handle,
			data,
			3,
			pdMS_TO_TICKS(100)
		);

	if (err != ESP_OK) {
		ESP_LOGW(TAG, "ADC read failed");
		return false;
	}

	// Debug print
	ESP_LOGI(
		TAG,
		"ADC bytes: %02X %02X %02X",
		data[0],
		data[1],
		data[2]
	);

	// RDY check
	if (data[2] & 0x80){
		ESP_LOGW(TAG, "ADC not ready");
		return false;
	}

	int16_t raw = ((int16_t)data[0] << 8) | data[1];

	*voltage = raw * (2.048f / 32768.0f);
	
	return true;
}

// Collect MCP3424 data task

void adc_task(void *arg)
{
	float voltage;
	// uint8_t data[3];

	while (1) {
		if (read_mcp3424(&voltage)) {
		// if (read_mcp3424(data)) {
			int64_t t = esp_timer_get_time();
			printf("ADC,%lld,%.6f\n", t, voltage);
			// printf(
			// 	"ADC,%lld,0x%02X,0x%02X,0x%02X\n", 
			// 	t, 
			// 	data[0], 
			// 	data[1], 
			// 	data[2] 
			// );
		}

		vTaskDelay(pdMS_TO_TICKS(50));
	}
}

// Main

extern "C" void app_main(void) {
	setup_gpio();
	setup_uart();
	tmc2209_init();
	setup_i2c();
	stepper_mcpwm_init();

	xTaskCreate(
		as5600_task, 
		"as5600_task", 
		4096, 
		NULL, 
		5, 
		NULL
	);

	xTaskCreate(
		motion_task, 
		"motion_task", 
		4096, 
		NULL, 
		5, 
		NULL
	);

	xTaskCreate(
		adc_task, 
		"adc_task", 
		4096, 
		NULL, 
		5, 
		NULL
	);

	while(1) {
		vTaskDelay(pdMS_TO_TICKS(1000));
	}
}

