/**
 * @file hw_test.h
 * @brief Короткие self-test проверки железа.
 */
#ifndef HW_TEST_H
#define HW_TEST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Заполняет многострочный текст результатов (до ~6 строк). */
void hw_test_run(char *dst, uint16_t dst_sz);

#ifdef __cplusplus
}
#endif

#endif
