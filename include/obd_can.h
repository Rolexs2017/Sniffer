/**
 * @file obd_can.h
 * @brief Общие CAN ID для пассивного OBD и активного сканера.
 */
#ifndef OBD_CAN_H
#define OBD_CAN_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OBD_CAN_REQ_ID    0x7DFu
#define OBD_CAN_RSP_MIN   0x7E8u
#define OBD_CAN_RSP_MAX   0x7EFu
#define OBD_CAN_PHYS_MIN  0x7E0u
#define OBD_CAN_PHYS_MAX  0x7E7u

static inline bool obd_can_is_rsp(uint32_t id)
{
    return id >= OBD_CAN_RSP_MIN && id <= OBD_CAN_RSP_MAX;
}

static inline bool obd_can_is_req(uint32_t id)
{
    return id == OBD_CAN_REQ_ID ||
           (id >= OBD_CAN_PHYS_MIN && id <= OBD_CAN_PHYS_MAX);
}

/** Физический TX ID для Flow Control (ответ 7E8 → запрос 7E0). */
static inline uint32_t obd_can_fc_tx_id(uint32_t rsp_id)
{
    if (obd_can_is_rsp(rsp_id)) {
        return rsp_id - 8u;
    }
    return OBD_CAN_PHYS_MIN;
}

#ifdef __cplusplus
}
#endif

#endif /* OBD_CAN_H */
