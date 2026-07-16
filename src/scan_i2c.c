/**
 * @file scan_i2c.c
 */
#include "scan_i2c.h"
#include "sniff_i2c.h"
#include "sniffer_config.h"
#include "main.h"

static I2C_HandleTypeDef hi2c_scan;

static void i2c_gpio_af(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = SNIFF_I2C_SCL_PIN | SNIFF_I2C_SDA_PIN;
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &gpio);
}

static void i2c_hw_deinit(void)
{
    HAL_I2C_DeInit(&hi2c_scan);
    __HAL_RCC_I2C1_CLK_DISABLE();
}

bool scan_i2c_run(uint8_t start, uint8_t end, uint8_t *found, uint8_t *count, uint8_t max_found)
{
    if (!found || !count || max_found == 0) {
        return false;
    }
    *count = 0;
    if (start < SCAN_I2C_ADDR_MIN) {
        start = SCAN_I2C_ADDR_MIN;
    }
    if (end > SCAN_I2C_ADDR_MAX) {
        end = SCAN_I2C_ADDR_MAX;
    }
    if (start > end) {
        return false;
    }

    sniff_i2c_enable(false);
    sniff_i2c_pins_to_idle();

    i2c_gpio_af();
    hi2c_scan.Instance = I2C1;
    hi2c_scan.Init.ClockSpeed = 100000;
    hi2c_scan.Init.DutyCycle = I2C_DUTYCYCLE_2;
    hi2c_scan.Init.OwnAddress1 = 0;
    hi2c_scan.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c_scan.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c_scan.Init.OwnAddress2 = 0;
    hi2c_scan.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c_scan.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&hi2c_scan) != HAL_OK) {
        sniff_i2c_pins_to_exti();
        sniff_i2c_enable(true);
        return false;
    }

    for (uint8_t addr = start; addr <= end; addr++) {
        if (HAL_I2C_IsDeviceReady(&hi2c_scan, (uint16_t)(addr << 1), 2, 5) == HAL_OK) {
            if (*count < max_found) {
                found[(*count)++] = addr;
            }
        }
        /* yield a little for host UART */
        if ((addr & 0x0Fu) == 0) {
            HAL_Delay(1);
        }
    }

    i2c_hw_deinit();
    sniff_i2c_pins_to_exti();
    sniff_i2c_enable(true);
    return true;
}
