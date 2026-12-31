#ifndef SENSOR_INTERFACE_H_
#define SENSOR_INTERFACE_H_

#include <stdint.h>

/* Unified sensor contract. real_sensor.c and mock/mock_sensor.c implement the
 * same API, so DSP, security, BLE and gateway code do not depend on the sensor. */
#define SENSOR_WINDOW_SIZE   256      /* samples per window, per axis */
#define SENSOR_SAMPLE_RATE_HZ 1000    /* Hz per axis */

typedef struct {
    int32_t x_mg;
    int32_t y_mg;
    int32_t z_mg;
} sensor_sample_t;

/* sensor_flags() bits, also sent as payload byte 19. */
#define SENSOR_FLAG_ACCEL_FAULT 0x01u /* no trustworthy vibration data */
#define SENSOR_FLAG_TEMP_FAULT  0x02u /* no valid temperature for 10 s */

/* Call once after boot, then sensor_service() on every main-loop pass (at least
 * every 80 ms, or samples are lost and the current window is restarted). */
void sensor_start(void);
void sensor_service(void);

/* Non-blocking. Returns 0 and fills samples when a new window has completed since
 * the last call, otherwise -1. temp_c_x100 always gets the last good temperature. */
int sensor_read_window(sensor_sample_t *samples, uint32_t count, int16_t *temp_c_x100);

uint8_t sensor_flags(void);

/* One or two console lines describing the last fault. */
void sensor_print_fault(void);

#endif /* SENSOR_INTERFACE_H_ */
