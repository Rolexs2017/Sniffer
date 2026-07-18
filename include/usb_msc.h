/**
 * @file usb_msc.h
 */
#ifndef USB_MSC_H
#define USB_MSC_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool usb_msc_start(void);
void usb_msc_stop(void);
void usb_msc_poll(void);
bool usb_msc_is_active(void);
bool usb_msc_is_mounted(void);
const char *usb_msc_diag(void);
bool usb_msc_format_disk(void);
/** Удалить лог-файлы на томе (MSC временно disconnect). */
bool usb_msc_clear_logs(void);
/** 1 = том только для чтения (хост). */
void usb_msc_set_readonly(bool ro);
bool usb_msc_is_readonly(void);

#ifdef __cplusplus
}
#endif

#endif /* USB_MSC_H */
