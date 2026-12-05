#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct { unsigned id; } spi_inst_t;
typedef enum { SPI_CPOL_0, SPI_CPOL_1 } spi_cpol_t;
typedef enum { SPI_CPHA_0, SPI_CPHA_1 } spi_cpha_t;
#define SPI_MSB_FIRST 1
extern spi_inst_t *spi0, *spi1;
unsigned spi_init(spi_inst_t *bus, unsigned freq);
void spi_set_format(spi_inst_t *bus, unsigned bits, spi_cpol_t polarity, spi_cpha_t phase, unsigned order);
int spi_write_blocking(spi_inst_t *bus, const uint8_t *data, size_t len);
int spi_read_blocking(spi_inst_t *bus, uint8_t fill, uint8_t *data, size_t len);
int spi_write_read_blocking(spi_inst_t *bus, const uint8_t *tx, uint8_t *rx, size_t len);
