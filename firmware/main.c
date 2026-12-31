/******************************************************************************
 * TrustBLE Stage 1+2+4 (board-only): device identity, TRNG nonce, hardware
 * AES-CMAC authenticated diagnostic messages over UART + BLE. Vibration
 * windows come from the real MPU-6500 (SPI) behind sensor_interface.h and
 * temperature from the AHT21B (bit-banged I2C), processed by FFT feature
 * extraction + rule-based classification.
 *
 * Payload (20 bytes, little-endian):
 *   counter u32 | nonce[8] | fault_class u8 | temp_c_x100 i16 |
 *   vib_rms_mg u16 | confidence u8 | dominant_freq u8 (2 Hz units) | flags u8
 *
 * The counter is kept in flash (system/counter_store.h) and never repeats after
 * a reset; it jumps forward by up to COUNTER_BLOCK on each boot.
 *
 * flags: 0x01 accel fault, 0x02 temperature fault, 0x04 last reset was the
 *        watchdog, 0x08 baseline learned, 0x10 coin motor on.
 *
 * BUTTON1 (P0_2): coin motor (fault injection) on/off.
 * BUTTON2 (P0_3): learn the healthy baseline. Press with the DC motor running.
 ******************************************************************************/

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "mxc_device.h"
#include "led.h"
#include "board.h"
#include "device_identity.h"
#include "aes_auth.h"
#include "sensor_interface.h"
#include "fft_features.h"
#include "ble_service.h"
#include "vib_motor.h"
#include "pb.h"
#include "tb_time.h"
#include "tb_watchdog.h"
#include "counter_store.h"
#include "counter_flash.h"

#define REPORT_PERIOD_MS 1000u
#define DEBOUNCE_MS 30u
#define LEARN_WINDOWS FFT_MEDIAN_MAX /* about 8 s */

#define FLAG_WATCHDOG_RESET 0x04u
#define FLAG_BASELINE       0x08u
#define FLAG_COIN_ON        0x10u

/* True once per press, after the pin has been stable (motor noise on the button
 * wiring must not count as a press). */
static bool button_pressed(unsigned int idx, uint32_t now)
{
    static uint32_t since[2];
    static bool raw[2], stable[2];
    bool down = PB_Get(idx) != 0;

    if (down != raw[idx]) {
        raw[idx] = down;
        since[idx] = now;
    }
    if (stable[idx] != raw[idx] && now - since[idx] >= DEBOUNCE_MS) {
        stable[idx] = raw[idx];
        return stable[idx];
    }
    return false;
}

/* DEMO-ONLY provisioned key. Replace with per-device provisioning before any
 * real deployment; the gateway must hold the same key to verify. */
static const uint8_t DEV_KEY[16] = "TrustBLEDevKey01";

#define PAYLOAD_LEN 20

static sensor_sample_t window_buf[SENSOR_WINDOW_SIZE];
static counter_store_t msg_counter;

static void print_hex(const char *label, const uint8_t *data, uint32_t len)
{
    printf("%s=", label);
    for (uint32_t i = 0; i < len; i++) {
        printf("%02x", data[i]);
    }
    printf("\n");
}

static void aes_test_vector(void)
{
    /* FIPS-197 AES-128 example: key 000102..0f, pt 00112233..ff -> 69c4e0d8.. */
    static const uint8_t key[16] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                                    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f};
    static const uint8_t pt[16] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
                                   0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff};
    uint8_t ct[16];
    if (aes_auth_ecb_encrypt(key, pt, ct) == E_NO_ERROR) {
        print_hex("AES_TEST_VEC", ct, 16);
        printf("AES_TEST_EXPECT=69c4e0d86a7b0430d8cdb78070b4c55a\n");
    }
}

int main(void)
{
    uint8_t usn[MXC_SYS_USN_LEN];
    int led_state = 0;

    if (device_identity_get_usn(usn) == E_NO_ERROR) {
        print_hex("DEVICE_ID", usn, MXC_SYS_USN_LEN);
    } else {
        printf("DEVICE_ID=unavailable\n");
    }

    aes_test_vector();

    /* Before BLE starts: this may erase a flash page with interrupts off. */
    bool counter_ok = counter_store_init(&msg_counter, &counter_flash) == 0;
    if (counter_ok) {
        printf("COUNTER_START=%lu\n", (unsigned long)msg_counter.next);
    }

    ble_service_init();
    vib_motor_init();
    tb_time_init();
    sensor_start();
    bool wdt_reset = tb_watchdog_start();
    printf("TrustBLE authenticated diagnostics (real sensors, UART + BLE)\n");
    printf("RESET_CAUSE=%s\n", wdt_reset ? "watchdog" : "power/pin/brown-out");

    uint32_t last_report = tb_millis();
    fft_features_t features;
    int16_t temp_c_x100 = 0;
    bool have_features = false, coin_on = false, have_baseline = false;
    uint32_t learn_left = 0;
    float learn_rms[LEARN_WINDOWS], learn_band[LEARN_WINDOWS];

    memset(&features, 0, sizeof(features));

    while (1) {
        tb_watchdog_feed();
        ble_service_pump_ms(1);
        sensor_service();

        uint32_t now = tb_millis();
        if (button_pressed(0, now)) {
            coin_on = !coin_on;
            vib_motor_set(coin_on);
            printf("COIN_MOTOR=%d\n", coin_on);
        }
        if (button_pressed(1, now)) {
            learn_left = LEARN_WINDOWS;
            printf("BASELINE learning\n");
        }

        if (sensor_read_window(window_buf, SENSOR_WINDOW_SIZE, &temp_c_x100) == 0) {
            fft_features_compute(window_buf, &features);
            have_features = true;
            if (learn_left > 0) {
                learn_rms[LEARN_WINDOWS - learn_left] = features.rms_resultant_mg;
                learn_band[LEARN_WINDOWS - learn_left] = features.band_rms_mg;
                if (--learn_left == 0) {
                    float base = fft_features_median(learn_rms, LEARN_WINDOWS);
                    fft_features_set_baseline(base,
                                              fft_features_median(learn_band, LEARN_WINDOWS));
                    have_baseline = true;
                    printf("BASELINE=%.0f mg\n", (double)base);
                }
            }
        }

        if (now - last_report < REPORT_PERIOD_MS) {
            continue;
        }
        last_report = now;

        uint8_t flags = sensor_flags();
        if (flags & SENSOR_FLAG_ACCEL_FAULT) {
            /* Report the fault. Never send stale or zero vibration as NORMAL. */
            memset(&features, 0, sizeof(features));
            features.fault_class = CLASS_SENSOR_FAULT;
            features.confidence_pct = 100;
            sensor_print_fault();
        } else if (!have_features || features.fault_class == CLASS_SENSOR_FAULT) {
            continue; /* healthy again, first window not processed yet */
        }
        flags |= wdt_reset ? FLAG_WATCHDOG_RESET : 0;
        flags |= have_baseline ? FLAG_BASELINE : 0;
        flags |= coin_on ? FLAG_COIN_ON : 0;

        printf("FEAT rms=%.0f dom=%.1fHz e1=%.2f e2=%.2f hf=%.2f crest=%.1f class=%d\n",
               (double)features.rms_resultant_mg, (double)features.dominant_freq_hz,
               (double)features.energy_1x_ratio, (double)features.energy_2x_ratio,
               (double)features.energy_hf_ratio, (double)features.crest_factor,
               (int)features.fault_class);

        uint8_t payload[PAYLOAD_LEN] = {0};
        uint8_t tag[16];

        uint32_t counter;
        /* No reserved value means no report: never risk repeating one. */
        if (!counter_ok || counter_store_next(&msg_counter, &counter) != 0) {
            printf("COUNTER_FAIL\n");
            continue;
        }
        memcpy(payload, &counter, 4);
        if (aes_auth_random(payload + 4, 8) != E_NO_ERROR) {
            printf("TRNG_FAIL\n");
            continue;
        }
        payload[12] = (uint8_t)features.fault_class;
        uint16_t vib_rms_mg = (features.rms_resultant_mg > 65535.0f)
                                  ? 65535u
                                  : (uint16_t)(features.rms_resultant_mg + 0.5f);
        memcpy(payload + 13, &temp_c_x100, 2);
        memcpy(payload + 15, &vib_rms_mg, 2);
        payload[17] = features.confidence_pct;
        payload[18] = (uint8_t)(features.dominant_freq_hz / 2.0f + 0.5f);
        payload[19] = flags;

        if (aes_auth_cmac(DEV_KEY, payload, PAYLOAD_LEN, tag) != E_NO_ERROR) {
            printf("AES_FAIL\n");
            continue;
        }

        printf("MSG ctr=%lu data=", (unsigned long)counter);
        for (int i = 0; i < PAYLOAD_LEN; i++) {
            printf("%02x", payload[i]);
        }
        printf(" tag=");
        for (int i = 0; i < 16; i++) {
            printf("%02x", tag[i]);
        }
        printf("\n");

        /* Same authenticated report over BLE (payload notify, then tag). */
        (void)ble_service_send_report(payload, PAYLOAD_LEN, tag, 16);

        led_state = !led_state;
        if (led_state) {
            LED_On(LED_RED);
        } else {
            LED_Off(LED_RED);
        }
    }
}
