#include "storage_owner.h"
#include "main.h"

static volatile storage_owner_t s_owner;

bool storage_owner_acquire(storage_owner_t who)
{
    uint32_t primask;

    if (who == STORAGE_OWNER_NONE) {
        return false;
    }

    primask = __get_PRIMASK();
    __disable_irq();
    if (s_owner == STORAGE_OWNER_NONE) {
        s_owner = who;
        __set_PRIMASK(primask);
        return true;
    }
    __set_PRIMASK(primask);
    return false;
}

void storage_owner_release(storage_owner_t who)
{
    uint32_t primask = __get_PRIMASK();

    __disable_irq();
    if (s_owner == who) {
        s_owner = STORAGE_OWNER_NONE;
    }
    __set_PRIMASK(primask);
}

storage_owner_t storage_owner_current(void)
{
    return s_owner;
}

bool storage_owner_allow_log(void)
{
    return s_owner == STORAGE_OWNER_LOGGING;
}

bool storage_owner_allow_usb(void)
{
    return s_owner == STORAGE_OWNER_USB;
}
