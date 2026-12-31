/******************************************************************************
 * Synthetic sensor source implementing sensor_interface.h.
 * Generates physically plausible vibration windows at 1000 Hz for four
 * scenarios (normal / 1x imbalance / 2x misalignment / bearing-like noise
 * and impulses), cycling every WINDOWS_PER_MODE windows. Test scaffolding
 * only: replace this file with the ADXL355 (SPI) + ADT7420 (I2C) driver.
 ******************************************************************************/

#include "sensor_interface.h"
#include "mock_sensor.h"
#include <stddef.h>
#include <math.h>

#define WINDOWS_PER_MODE 5
#define ROTATION_HZ      25.0f     /* 1500 rpm test motor */
#define TWO_PI           6.283185307179586f

static uint32_t rng_state = 0x12345678u;
static uint32_t window_index = 0;
static mock_mode_t last_mode = MOCK_NORMAL;

/* Deterministic xorshift32 -> uniform in [-1, 1). */
static float noise_uniform(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return (float)((int32_t)rng_state / 2147483648.0f) * 0.5f;
}

mock_mode_t mock_sensor_last_mode(void)
{
    return last_mode;
}

int sensor_read_window(sensor_sample_t *samples, uint32_t count, int16_t *temp_c_x100)
{
    if (samples == NULL || temp_c_x100 == NULL || count == 0 ||
        count > SENSOR_WINDOW_SIZE) {
        return -1;
    }

    mock_mode_t mode = (mock_mode_t)((window_index / WINDOWS_PER_MODE) % 4);
    last_mode = mode;
    uint32_t base = window_index * SENSOR_WINDOW_SIZE;

    float a1x = 80.0f, a1y = 50.0f, a1z = 40.0f;    /* 1x amplitudes, mg */
    float a2x = 25.0f, a2y = 15.0f, a2z = 10.0f;    /* 2x amplitudes, mg */
    float noise_mg = 15.0f;
    int bearing = 0;

    switch (mode) {
    case MOCK_IMBALANCE:
        a1x = 600.0f; a1y = 400.0f; a1z = 200.0f;
        break;
    case MOCK_MISALIGNMENT:
        a2x = 500.0f; a2y = 350.0f; a2z = 150.0f;
        a1x = 150.0f; a1y = 100.0f; a1z = 60.0f;
        break;
    case MOCK_BEARING:
        bearing = 1;
        noise_mg = 220.0f;
        a1x = 120.0f; a1y = 90.0f; a1z = 70.0f;
        break;
    default:
        break;
    }

    for (uint32_t i = 0; i < count; i++) {
        float t = (float)(base + i) / (float)SENSOR_SAMPLE_RATE_HZ;
        float ph1 = TWO_PI * ROTATION_HZ * t;
        float ph2 = 2.0f * ph1;

        float x = a1x * sinf(ph1) + a2x * sinf(ph2 + 0.7f);
        float y = a1y * sinf(ph1 - 1.3f) + a2y * sinf(ph2 + 2.1f);
        float z = 1000.0f + a1z * sinf(ph1 + 0.4f) + a2z * sinf(ph2);

        x += noise_mg * noise_uniform();
        y += noise_mg * noise_uniform();
        z += noise_mg * noise_uniform();

        if (bearing && ((base + i) % 17u) == 0u) {
            /* Short impulse train, bearing-defect-like. */
            x += 900.0f;
            y += 650.0f;
        }

        samples[i].x_mg = (int32_t)(x + 0.5f);
        samples[i].y_mg = (int32_t)(y + 0.5f);
        samples[i].z_mg = (int32_t)(z + 0.5f);
    }

    int16_t temp_base = (mode == MOCK_BEARING) ? 3250 : (mode == MOCK_NORMAL ? 2500 : 2700);
    *temp_c_x100 = (int16_t)(temp_base + (int16_t)(10.0f * noise_uniform()));

    window_index++;
    return 0;
}

void sensor_start(void) {}
void sensor_service(void) {}
void sensor_print_fault(void) {}
uint8_t sensor_flags(void)
{
    return 0;
}
