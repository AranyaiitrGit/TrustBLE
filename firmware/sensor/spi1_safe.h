/*
 * SPI1 master transfer that always returns.
 *
 * MXC_SPI_MasterTransaction() contains two polling loops with no exit condition
 * (spi_reva1.c: the MasterTransHandler loop and the MST_DONE loop). This replaces it
 * for the MPU-6500. Do not call MXC_SPI_* on SPI1 anywhere else in the firmware.
 */
#ifndef SPI1_SAFE_H
#define SPI1_SAFE_H
#include <stdbool.h>
#include <stdint.h>

#define SPI1_SAFE_HZ 1000000u        /* MPU-6500 limit for config registers and FIFO */
#define SPI1_SAFE_MAX_LEN 256u       /* bytes per transfer, command byte included */
#define SPI1_SAFE_STALL_US 3000u     /* no byte moved for this long = peripheral is stuck */

typedef struct {
    uint32_t transfers;
    uint32_t timeouts;
    /* SPI1 registers captured at the last timeout, before the peripheral was reset. */
    uint32_t ctrl0, ctrl1, dma, intfl, stat;
    uint32_t sent, received, expected;
} spi1_safe_diag_t;

/* Resets SPI1 and configures P0_20..P0_23 in the 3.3 V (VDDIOH) domain, mode 3. */
int spi1_safe_init(void);

/* Full duplex. rx may be NULL. Returns 0, or a negative MXC error code.
 * On E_TIME_OUT the peripheral has already been reset and is ready to use. */
int spi1_safe_xfer(const uint8_t *tx, uint8_t *rx, uint32_t len);

const spi1_safe_diag_t *spi1_safe_diag(void);

#endif
