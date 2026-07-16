/**
 * @file sniff_spi.h
 */
#ifndef SNIFF_SPI_H
#define SNIFF_SPI_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool sniff_spi_init(uint8_t mode);
void sniff_spi_enable(bool on);
void sniff_spi_poll(void);

/* Call from EXTI CS falling/rising and SPI RX IRQ */
void sniff_spi_on_cs(bool active);
void sniff_spi_on_byte(uint8_t b);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_SPI_H */
