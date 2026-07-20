/**
 * @file usb_msc.c
 * @brief TinyUSB MSC на W25Q128; RS485 (USART6/PA11-12) отключается на время режима.
 *
 * BlackPill: VBUS не разведён → NOVBUSSENS обязателен (см. TinyUSB board.h).
 */
#include "usb_msc.h"
#include "storage_msc.h"
#include "storage_log_queue.h"
#include "storage_owner.h"
#include "w25q128.h"
#include "spi1_bus.h"
#include "sniff_app.h"
#include "sniffer_config.h"
#include "main.h"
#include "tusb.h"
#include <stdio.h>
#include <string.h>

extern UART_HandleTypeDef huart6;

static uint8_t s_active;
static uint8_t s_mounted;
static uint8_t s_readonly;
static char s_diag[48];

const char *usb_msc_diag(void)
{
    return s_diag;
}

static void restore_usart6(void)
{
    huart6.Instance = USART6;
    huart6.Init.BaudRate = SNIFF_RS485_BAUD;
    huart6.Init.WordLength = UART_WORDLENGTH_8B;
    huart6.Init.StopBits = UART_STOPBITS_1;
    huart6.Init.Parity = UART_PARITY_NONE;
    huart6.Init.Mode = UART_MODE_TX_RX;
    huart6.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart6.Init.OverSampling = UART_OVERSAMPLING_16;
    (void)HAL_UART_Init(&huart6);
    sniff_app_resume_rs485();
}

/* TinyUSB: hw/bsp/stm32f4/boards/stm32f411blackpill/board.h */
static void blackpill_vbus_sense_off(void)
{
    USB_OTG_FS->GCCFG |= (USB_OTG_GCCFG_PWRDWN | USB_OTG_GCCFG_NOVBUSSENS);
    USB_OTG_FS->GCCFG &= ~(USB_OTG_GCCFG_VBUSBSEN | USB_OTG_GCCFG_VBUSASEN);
}

static uint32_t usb_gsnpsid(void)
{
    /* На F411 в CMSIS нет GSNPSID — читаем offset 0x40 */
    return *(volatile uint32_t *)((uint32_t)USB_OTG_FS_PERIPH_BASE + 0x40u);
}

static void usb_gpio_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USB_OTG_FS_CLK_ENABLE();
    /* дать такту стабилизироваться */
    for (volatile int i = 0; i < 2000; i++) {
    }

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_11 | GPIO_PIN_12;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF10_OTG_FS;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* TinyUSB family.c: PA9 как VBUS input (на BlackPill VBUS не разведён) */
    gpio.Pin = GPIO_PIN_9;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = 0;
    HAL_GPIO_Init(GPIOA, &gpio);

    HAL_NVIC_SetPriority(OTG_FS_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
}

static void usb_gpio_deinit(void)
{
    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_9);
    __HAL_RCC_USB_OTG_FS_CLK_DISABLE();
}

bool usb_msc_start(void)
{
    if (s_active) {
        return true;
    }

    SystemCoreClockUpdate();
    snprintf(s_diag, sizeof(s_diag), "CLK=%lu", (unsigned long)SystemCoreClock);

    storage_log_q_reset_error();
    (void)storage_log_q_flush();
    (void)storage_log_end();
    (void)storage_log_repair_fat();
    (void)storage_msc_sync();
    if (!storage_owner_acquire(STORAGE_OWNER_USB)) {
        snprintf(s_diag, sizeof(s_diag), "Storage busy");
        return false;
    }

    /* Flash только у MSC: остановить sniff (особенно CAN/MCP на SPI1) */
    sniff_app_set_channels(0);
    sniff_app_pause_rs485();
    HAL_UART_DeInit(&huart6);

    /* Макс. SPI1 (~42 МГц) на время копирования с ПК */
    spi1_w25q_boost(true);

    /* Разметка flash ДО enumeration — иначе Windows видит сырой диск */
    snprintf(s_diag, sizeof(s_diag), "Format...");
    if (!w25q_is_present()) {
        (void)w25q_init(); /* повторный probe */
    }
    if (!w25q_is_present()) {
        snprintf(s_diag, sizeof(s_diag), "NoW25Q %06lX",
                 (unsigned long)(w25q_jedec_id() & 0xFFFFFFu));
        spi1_w25q_boost(false);
        restore_usart6();
        storage_owner_release(STORAGE_OWNER_USB);
        return false;
    }
    if (!storage_msc_ensure_fat16()) {
        snprintf(s_diag, sizeof(s_diag), "FAT fail");
        spi1_w25q_boost(false);
        restore_usart6();
        storage_owner_release(STORAGE_OWNER_USB);
        return false;
    }

    usb_gpio_init();
    HAL_Delay(10);

    blackpill_vbus_sense_off();

    uint32_t id_before = usb_gsnpsid();
    if ((id_before & 0xFFFF0000u) == 0) {
        snprintf(s_diag, sizeof(s_diag), "NOCLK id=0");
        usb_gpio_deinit();
        spi1_w25q_boost(false);
        restore_usart6();
        storage_owner_release(STORAGE_OWNER_USB);
        return false;
    }

    /* Явный device init на rhport 0 (как примеры TinyUSB) */
    if (!tud_init(0)) {
        snprintf(s_diag, sizeof(s_diag), "tud_init fail");
        usb_gpio_deinit();
        spi1_w25q_boost(false);
        restore_usart6();
        storage_owner_release(STORAGE_OWNER_USB);
        return false;
    }

    /* После core reset снова NOVBUSSENS */
    blackpill_vbus_sense_off();
    HAL_Delay(25);

    tud_disconnect();
    HAL_Delay(100);
    blackpill_vbus_sense_off();
    tud_connect();

    if (!storage_msc_fat16_windows_ok()) {
        snprintf(s_diag, sizeof(s_diag), "Format! ID=%08lX", (unsigned long)usb_gsnpsid());
    } else {
        snprintf(s_diag, sizeof(s_diag), "ID=%08lX FAT OK", (unsigned long)usb_gsnpsid());
    }

    s_active = 1;
    s_mounted = 0;
    return true;
}

void usb_msc_stop(void)
{
    if (!s_active) {
        return;
    }

    tud_disconnect();
    HAL_Delay(20);
    (void)tud_deinit(0);

    usb_gpio_deinit();
    restore_usart6();

    s_active = 0;
    s_mounted = 0;
    (void)storage_msc_sync();
    spi1_w25q_boost(false);
    storage_owner_release(STORAGE_OWNER_USB);
    SNIFF_LED_OFF();
}

void usb_msc_poll(void)
{
    if (s_active) {
        tud_task();
    }
}

bool usb_msc_is_active(void)
{
    return s_active != 0;
}

bool usb_msc_is_mounted(void)
{
    return s_mounted != 0;
}

bool usb_msc_format_disk(void)
{
    if (!w25q_is_present()) {
        return false;
    }
    bool was_active = s_active != 0;
    if (was_active) {
        tud_disconnect();
        HAL_Delay(80);
        (void)storage_msc_sync();
        storage_owner_release(STORAGE_OWNER_USB);
    }
    if (!storage_owner_acquire(STORAGE_OWNER_FORMAT)) {
        if (was_active) {
            (void)storage_owner_acquire(STORAGE_OWNER_USB);
            blackpill_vbus_sense_off();
            tud_connect();
        }
        return false;
    }
    bool ok = storage_msc_format();
    storage_owner_release(STORAGE_OWNER_FORMAT);
    if (ok) {
        /* Пустые LOG/MAP в корне тома — видны в UI и на ПК */
        if (!storage_log_seed_empty()) {
            ok = false;
        }
    }
    if (was_active) {
        if (!storage_owner_acquire(STORAGE_OWNER_USB)) {
            return false;
        }
        blackpill_vbus_sense_off();
        HAL_Delay(20);
        tud_connect();
    }
    return ok;
}

bool usb_msc_clear_logs(void)
{
    if (!w25q_is_present()) {
        return false;
    }
    bool was_active = s_active != 0;
    if (was_active) {
        tud_disconnect();
        HAL_Delay(80);
        (void)storage_msc_sync();
        storage_owner_release(STORAGE_OWNER_USB);
    }
    if (!storage_owner_acquire(STORAGE_OWNER_FORMAT)) {
        if (was_active) {
            (void)storage_owner_acquire(STORAGE_OWNER_USB);
            blackpill_vbus_sense_off();
            tud_connect();
        }
        return false;
    }
    bool ok = storage_log_clear_all();
    storage_owner_release(STORAGE_OWNER_FORMAT);
    if (was_active) {
        if (!storage_owner_acquire(STORAGE_OWNER_USB)) {
            return false;
        }
        blackpill_vbus_sense_off();
        HAL_Delay(20);
        tud_connect();
    }
    return ok;
}

void tud_mount_cb(void)
{
    s_mounted = 1;
    SNIFF_LED_ON();
}

void tud_umount_cb(void)
{
    s_mounted = 0;
    SNIFF_LED_OFF();
}

void tud_suspend_cb(bool remote_wakeup_en)
{
    (void)remote_wakeup_en;
}

void tud_resume_cb(void)
{
}

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8], uint8_t product_id[16], uint8_t product_rev[4])
{
    (void)lun;
    memcpy(vendor_id, "Sniffer ", 8);
    memcpy(product_id, "W25Q128 Flash  ", 16);
    memcpy(product_rev, "1.0 ", 4);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun)
{
    (void)lun;
    return storage_owner_allow_usb() && w25q_is_present();
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t *block_count, uint16_t *block_size)
{
    (void)lun;
    *block_count = storage_msc_block_count();
    *block_size = (uint16_t)STORAGE_MSC_BLOCK_SIZE;
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset, void *buffer, uint32_t bufsize)
{
    (void)lun;
    if (!storage_owner_allow_usb() || !buffer || bufsize == 0 ||
        !storage_msc_read_bytes(lba, offset, (uint8_t *)buffer, bufsize)) {
        return -1;
    }
    return (int32_t)bufsize;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset, uint8_t *buffer, uint32_t bufsize)
{
    (void)lun;
    if (!storage_owner_allow_usb() || !buffer || bufsize == 0 ||
        !storage_msc_write_bytes(lba, offset, buffer, bufsize)) {
        return -1;
    }
    return (int32_t)bufsize;
}

bool tud_msc_is_writable_cb(uint8_t lun)
{
    (void)lun;
    return storage_owner_allow_usb() && !s_readonly;
}

void usb_msc_set_readonly(bool ro)
{
    s_readonly = ro ? 1u : 0u;
}

bool usb_msc_is_readonly(void)
{
    return s_readonly != 0;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16], void *buffer, uint16_t bufsize)
{
    (void)lun;
    (void)buffer;
    (void)bufsize;

    switch (scsi_cmd[0]) {
    case SCSI_CMD_PREVENT_ALLOW_MEDIUM_REMOVAL:
        return 0;
    case 0x35: /* SYNCHRONIZE CACHE (10) — нет в enum TinyUSB */
    case 0x91: /* SYNCHRONIZE CACHE (16) */
        return storage_msc_sync() ? 0 : -1;
    default:
        return -1;
    }
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition, bool start, bool load_eject)
{
    (void)lun;
    (void)power_condition;
    (void)load_eject;
    if (!start) {
        (void)storage_msc_sync();
        s_mounted = 0;
    }
    return true;
}
