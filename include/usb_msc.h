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
uint32_t usb_msc_jedec(void);
const char *usb_msc_diag(void);
bool usb_msc_format_disk(void); /* отключить MSC → format → снова connect */

#ifdef __cplusplus
}
#endif

#endif /* USB_MSC_H */
