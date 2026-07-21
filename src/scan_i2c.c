/**
 * @file scan_i2c.c
 */
#include "scan_i2c.h"
#include "sniff_i2c.h"
#include "sniff_app.h"
#include "sniffer_config.h"
#include "watchdog.h"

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

static bool i2c_hw_init(void)
{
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
        sniff_i2c_enable((sniff_app_channels() & SNIFF_CH_I2C) != 0);
        return false;
    }
    return true;
}

static void i2c_hw_restore(void)
{
    i2c_hw_deinit();
    sniff_i2c_pins_to_exti();
    /* не шумить EXTI, если I2C-канал выключен */
    sniff_i2c_enable((sniff_app_channels() & SNIFF_CH_I2C) != 0);
}

bool scan_i2c_run(uint8_t start, uint8_t end, uint8_t *found, uint8_t *count, uint8_t max_found,
                  scan_i2c_progress_fn prog, void *prog_ctx)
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

    if (!i2c_hw_init()) {
        return false;
    }

    for (uint8_t addr = start; addr <= end; addr++) {
        bool hit = (HAL_I2C_IsDeviceReady(&hi2c_scan, (uint16_t)(addr << 1), 2, 5) == HAL_OK);
        if (hit) {
            if (*count < max_found) {
                found[(*count)++] = addr;
            }
        }
        if (prog) {
            prog(addr, hit, prog_ctx);
        }
        if ((addr & 0x0Fu) == 0) {
            HAL_Delay(1);
            watchdog_kick();
        }
    }

    i2c_hw_restore();
    return true;
}

bool scan_i2c_sess_begin(scan_i2c_sess_t *s)
{
    if (!s) {
        return false;
    }
    s->open = 0;
    if (!i2c_hw_init()) {
        return false;
    }
    s->open = 1;
    return true;
}

void scan_i2c_sess_end(scan_i2c_sess_t *s)
{
    if (s && s->open) {
        i2c_hw_restore();
        s->open = 0;
    }
}

bool scan_i2c_sess_probe(scan_i2c_sess_t *s, uint8_t addr7)
{
    if (!s || !s->open) {
        return false;
    }
    if (addr7 < SCAN_I2C_ADDR_MIN || addr7 > SCAN_I2C_ADDR_MAX) {
        return false;
    }
    return HAL_I2C_IsDeviceReady(&hi2c_scan, (uint16_t)(addr7 << 1), 2, 5) == HAL_OK;
}

bool scan_i2c_read_regs(uint8_t addr7, uint8_t width, uint16_t reg_start,
                        uint8_t *buf, uint16_t len)
{
    if (!buf || len == 0 || addr7 < SCAN_I2C_ADDR_MIN || addr7 > SCAN_I2C_ADDR_MAX) {
        return false;
    }
    if (width != SCAN_I2C_REG_WIDTH_8 && width != SCAN_I2C_REG_WIDTH_16) {
        return false;
    }
    if (width == SCAN_I2C_REG_WIDTH_8 && reg_start > 0xFFu) {
        return false;
    }

    if (!i2c_hw_init()) {
        return false;
    }

    uint16_t mem_add_size = (width == SCAN_I2C_REG_WIDTH_16)
                                ? I2C_MEMADD_SIZE_16BIT
                                : I2C_MEMADD_SIZE_8BIT;
    /* Читаем кусками до 64 байт — меньше риск таймаута на длинных EEPROM */
    uint16_t off = 0;
    bool ok = true;
    while (off < len) {
        uint16_t chunk = (uint16_t)(len - off);
        if (chunk > 64u) {
            chunk = 64u;
        }
        uint16_t reg = (uint16_t)(reg_start + off);
        if (HAL_I2C_Mem_Read(&hi2c_scan, (uint16_t)(addr7 << 1), reg, mem_add_size,
                             buf + off, chunk, 200) != HAL_OK) {
            ok = false;
            break;
        }
        off = (uint16_t)(off + chunk);
        watchdog_kick();
    }

    i2c_hw_restore();
    return ok;
}
