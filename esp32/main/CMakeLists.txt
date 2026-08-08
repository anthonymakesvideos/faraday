idf_component_register(
	SRCS "tmc_adc copy.cpp" 
        INCLUDE_DIRS "."
	REQUIRES 
		driver
	PRIV_REQUIRES
		esp_driver_gpio
		esp_driver_uart
		esp_driver_i2c
		esp_driver_mcpwm
		esp_timer
)
