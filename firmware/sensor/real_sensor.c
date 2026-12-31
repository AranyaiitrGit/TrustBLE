/******************************************************************************
 * Real sensors behind sensor_interface.h:
 *   - MPU-6500 on SPI1: mpu6500.c (1 kHz via the sensor FIFO, fault recovery)
 *     on top of spi1_safe.c (transfers that always return).
 *   - AHT21B on P0_30/P0_31: aht21b.c (bit-banged I2C, CRC, non-blocking).
 ******************************************************************************/

#include "sensor_interface.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include "aht21b.h"
#include "mpu6500.h"
#include "spi1_safe.h"
#include "tb_time.h"

static mpu_window_t s_win;
#define WINDOW_STALE_MS 1500u

static bool s_fresh;
static uint32_t s_win_ms;
static int16_t s_temp = 2500;
static uint16_t s_rh;

void sensor_start(void)
{
    uint32_t now = tb_millis();

    mpu6500_start(now);
    aht21b_start(now);
}

void sensor_service(void)
{
    uint32_t now = tb_millis();

    if (mpu6500_poll(now, &s_win)) {
        s_fresh = true;
        s_win_ms = now;
    }
    if (!mpu6500_healthy()) {
        s_fresh = false;
    }
    (void)aht21b_poll(now, &s_temp, &s_rh);
}

int sensor_read_window(sensor_sample_t *samples, uint32_t count, int16_t *temp_c_x100)
{
    if (samples == NULL || temp_c_x100 == NULL || count == 0 || count > SENSOR_WINDOW_SIZE) {
        return -1;
    }
    *temp_c_x100 = s_temp;
    if (!s_fresh) {
        return -1;
    }
    for (uint32_t i = 0; i < count; i++) {
        samples[i].x_mg = (int32_t)s_win.x[i] * 1000 / MPU6500_LSB_PER_G;
        samples[i].y_mg = (int32_t)s_win.y[i] * 1000 / MPU6500_LSB_PER_G;
        samples[i].z_mg = (int32_t)s_win.z[i] * 1000 / MPU6500_LSB_PER_G;
    }
    s_fresh = false;
    return 0;
}

uint8_t sensor_flags(void)
{
    uint8_t f = 0;
    uint32_t now = tb_millis();

    if (!mpu6500_healthy() || now - s_win_ms > WINDOW_STALE_MS) {
        f |= SENSOR_FLAG_ACCEL_FAULT;
    }
    if (!aht21b_healthy(now)) {
        f |= SENSOR_FLAG_TEMP_FAULT;
    }
    return f;
}

void sensor_print_fault(void)
{
    static const char *const name[] = { "none",        "SPI_TIMEOUT", "WRONG_ID",
                                        "CONFIG_LOST", "FROZEN",      "NO_DATA" };
    const mpu_stats_t *m = mpu6500_stats();
    const spi1_safe_diag_t *d = spi1_safe_diag();

    printf("SENSOR_FAULT last=%s reinits=%lu overflows=%lu aht_errors=%lu\n",
           name[m->last_fault], (unsigned long)m->reinits, (unsigned long)m->overflows,
           (unsigned long)aht21b_errors());
    if (d->timeouts != 0) {
        printf("SPI1 timeouts=%lu ctrl0=%08lx ctrl1=%08lx dma=%08lx intfl=%08lx stat=%08lx "
               "rx=%lu/%lu\n",
               (unsigned long)d->timeouts, (unsigned long)d->ctrl0, (unsigned long)d->ctrl1,
               (unsigned long)d->dma, (unsigned long)d->intfl, (unsigned long)d->stat,
               (unsigned long)d->received, (unsigned long)d->expected);
    }
}
