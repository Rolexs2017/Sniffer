#ifndef STORAGE_OWNER_H
#define STORAGE_OWNER_H

#include <stdbool.h>

typedef enum {
    STORAGE_OWNER_NONE = 0,
    STORAGE_OWNER_LOGGING,
    STORAGE_OWNER_USB,
    STORAGE_OWNER_FORMAT,
    STORAGE_OWNER_ERROR
} storage_owner_t;

bool storage_owner_acquire(storage_owner_t who);
void storage_owner_release(storage_owner_t who);
storage_owner_t storage_owner_current(void);
bool storage_owner_allow_log(void);
bool storage_owner_allow_usb(void);

#endif /* STORAGE_OWNER_H */
