#include "spi1_safe.h"
#include <string.h>
#include "mxc_device.h"
#include "mxc_errors.h"
#include "spi.h"
#include "tb_time.h"

#define FIFO_DEPTH 32u

static spi1_safe_diag_t s_diag;

static uint32_t rx_level(void)
{
    return (MXC_SPI1->dma & MXC_F_SPI_DMA_RX_LVL) >> MXC_F_SPI_DMA_RX_LVL_POS;
}

int spi1_safe_init(void)
{
    mxc_spi_pins_t pins;
    int err;

    memset(&pins, 0, sizeof(pins));
    pins.clock = true;
    pins.miso = true;
    pins.mosi = true;
    pins.ss0 = true;
    pins.vddioh = true; /* 3.3 V signalling. The sensor runs from 3V3. */

    /* MXC_SPI_Init also pulses the SPI1 peripheral reset, which clears a stuck state. */
    err = MXC_SPI_Init(MXC_SPI1, 1, 0, 1, 0, SPI1_SAFE_HZ, pins);
    if (err != E_NO_ERROR) {
        return err;
    }
    if ((err = MXC_SPI_SetDataSize(MXC_SPI1, 8)) != E_NO_ERROR) {
        return err;
    }
    if ((err = MXC_SPI_SetWidth(MXC_SPI1, SPI_WIDTH_STANDARD)) != E_NO_ERROR) {
        return err;
    }
    return MXC_SPI_SetMode(MXC_SPI1, SPI_MODE_3);
}

static int fail(uint32_t sent, uint32_t received, uint32_t len)
{
    s_diag.timeouts++;
    s_diag.ctrl0 = MXC_SPI1->ctrl0;
    s_diag.ctrl1 = MXC_SPI1->ctrl1;
    s_diag.dma = MXC_SPI1->dma;
    s_diag.intfl = MXC_SPI1->intfl;
    s_diag.stat = MXC_SPI1->stat;
    s_diag.sent = sent;
    s_diag.received = received;
    s_diag.expected = len;
    spi1_safe_init();
    return E_TIME_OUT;
}

int spi1_safe_xfer(const uint8_t *tx, uint8_t *rx, uint32_t len)
{
    const uint32_t stall = tb_us_to_cycles(SPI1_SAFE_STALL_US);
    uint32_t sent = 0, received = 0, mark;

    if (tx == NULL || len == 0 || len > SPI1_SAFE_MAX_LEN) {
        return E_BAD_PARAM;
    }
    s_diag.transfers++;

    /* The block must be disabled and re-enabled between transactions (see spi_reva1.c). */
    MXC_SPI1->ctrl0 &= ~(MXC_F_SPI_CTRL0_EN | MXC_F_SPI_CTRL0_SS_CTRL);
    MXC_SPI1->inten = 0;
    MXC_SPI1->ctrl1 = (len << MXC_F_SPI_CTRL1_TX_NUM_CHAR_POS) |
                      (len << MXC_F_SPI_CTRL1_RX_NUM_CHAR_POS);
    MXC_SPI1->dma |= MXC_F_SPI_DMA_TX_FIFO_EN | MXC_F_SPI_DMA_RX_FIFO_EN;
    MXC_SPI1->dma |= MXC_F_SPI_DMA_TX_FLUSH | MXC_F_SPI_DMA_RX_FLUSH;
    MXC_SPI1->ctrl0 |= MXC_F_SPI_CTRL0_EN;
    MXC_SPI1->intfl = MXC_SPI1->intfl;

    while (sent < len && sent < FIFO_DEPTH) {
        MXC_SPI1->fifo8[0] = tx[sent++];
    }
    MXC_SPI1->ctrl0 |= MXC_F_SPI_CTRL0_START;

    mark = tb_cycles();
    while (received < len) {
        uint32_t avail = rx_level();

        if (avail != 0) {
            while (avail-- != 0 && received < len) {
                uint8_t b = MXC_SPI1->fifo8[0];
                if (rx != NULL) {
                    rx[received] = b;
                }
                received++;
            }
            /* Never more than one FIFO in flight, so RX cannot overflow even if a
             * BLE interrupt keeps us away from this loop. */
            while (sent < len && (sent - received) < FIFO_DEPTH) {
                MXC_SPI1->fifo8[0] = tx[sent++];
            }
            mark = tb_cycles();
        } else if ((tb_cycles() - mark) > stall) {
            /* Look once more: a long interrupt may have eaten the whole allowance. */
            if (rx_level() == 0) {
                return fail(sent, received, len);
            }
        }
    }

    mark = tb_cycles();
    while (!(MXC_SPI1->intfl & MXC_F_SPI_INTFL_MST_DONE)) {
        if ((tb_cycles() - mark) > stall && !(MXC_SPI1->intfl & MXC_F_SPI_INTFL_MST_DONE)) {
            return fail(sent, received, len);
        }
    }
    MXC_SPI1->intfl = MXC_F_SPI_INTFL_MST_DONE;
    return E_NO_ERROR;
}

const spi1_safe_diag_t *spi1_safe_diag(void)
{
    return &s_diag;
}
