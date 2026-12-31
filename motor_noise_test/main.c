/*
 * Motor noise test: sensors only, no BLE, no crypto.
 * One line per second on UART0 (115200). Run it with the DC motor off, then on.
 * BUTTON1 (P0_2) toggles the coin motor.
 */
#include <stdio.h>
#include "aht21b.h"
#include "board.h"
#include "mpu6500.h"
#include "mxc_device.h"
#include "pb.h"
#include "spi1_safe.h"
#include "tb_time.h"
#include "tb_watchdog.h"
#include "vib_motor.h"

static const char *const k_fault[] = { "none",   "SPI_TIMEOUT", "WRONG_ID",
                                       "CONFIG_LOST", "FROZEN",      "NO_DATA" };

int main(void)
{
    static mpu_window_t win;
    uint32_t next = 0, now;
    int16_t temp = 0;
    uint16_t rh = 0;
    float rms = 0.0f;
    bool coin = false, was_pressed = false, wdt;

    tb_time_init();
    wdt = tb_watchdog_start();
    vib_motor_init();
    now = tb_millis();
    mpu6500_start(now);
    aht21b_start(now);
    printf("\n=== BOOT, reset cause: %s ===\n", wdt ? "WATCHDOG" : "power/pin/brown-out");

    while (1) {
        bool pressed = PB_Get(0) != 0;

        now = tb_millis();
        tb_watchdog_feed();
        if (mpu6500_poll(now, &win)) {
            rms = win.rms_mg;
        }
        aht21b_poll(now, &temp, &rh);

        if (pressed && !was_pressed) {
            coin = !coin;
            vib_motor_set(coin);
        }
        was_pressed = pressed;

        if ((int32_t)(now - next) >= 0) {
            const mpu_stats_t *s = mpu6500_stats();
            const spi1_safe_diag_t *d = spi1_safe_diag();

            next = now + 1000;
            printf("t=%lus mpu=%s rms=%dmg win=%lu ovf=%lu reinit=%lu last=%s | "
                   "aht=%s T=%d.%02d err=%lu | coin=%d\n",
                   (unsigned long)(now / 1000), mpu6500_healthy() ? "OK" : "FAULT", (int)rms,
                   (unsigned long)s->windows, (unsigned long)s->overflows,
                   (unsigned long)s->reinits, k_fault[s->last_fault],
                   aht21b_healthy(now) ? "OK" : "FAULT", temp / 100,
                   (temp < 0 ? -temp : temp) % 100, (unsigned long)aht21b_errors(), coin);
            if (d->timeouts) {
                printf("  spi timeouts=%lu ctrl0=%08lx ctrl1=%08lx dma=%08lx intfl=%08lx "
                       "stat=%08lx sent=%lu rcvd=%lu of %lu\n",
                       (unsigned long)d->timeouts, (unsigned long)d->ctrl0,
                       (unsigned long)d->ctrl1, (unsigned long)d->dma, (unsigned long)d->intfl,
                       (unsigned long)d->stat, (unsigned long)d->sent,
                       (unsigned long)d->received, (unsigned long)d->expected);
            }
        }
    }
}
