/*
 * MPU-6500 accelerometer: 1 kHz sampling through the sensor's own FIFO, with fault
 * detection and automatic recovery. Never blocks for longer than one SPI burst,
 * except mpu6500_poll() while it has nothing to do, which returns at once.
 */
#ifndef MPU6500_H
#define MPU6500_H
#include <stdbool.h>
#include <stdint.h>

#define MPU6500_WINDOW 256u
#define MPU6500_RATE_HZ 1000u
#define MPU6500_LSB_PER_G 4096 /* +/-8 g range */

typedef enum {
    MPU_FAULT_NONE = 0,
    MPU_FAULT_SPI_TIMEOUT, /* MCU SPI peripheral stalled */
    MPU_FAULT_ID,          /* WHO_AM_I wrong: MISO stuck, wiring or no power */
    MPU_FAULT_CONFIG,      /* registers lost: the sensor browned out and reset */
    MPU_FAULT_FROZEN,      /* data not changing at all: not a real measurement */
    MPU_FAULT_NO_DATA      /* FIFO not filling */
} mpu_fault_t;

typedef struct {
    int16_t x[MPU6500_WINDOW], y[MPU6500_WINDOW], z[MPU6500_WINDOW];
    float rms_mg; /* AC vibration: 3-axis RMS with the mean (gravity) removed */
} mpu_window_t;

typedef struct {
    mpu_fault_t last_fault;
    uint32_t faults[6]; /* count per mpu_fault_t */
    uint32_t reinits;
    uint32_t overflows; /* FIFO filled up: the main loop was away for > 80 ms */
    uint32_t windows;
} mpu_stats_t;

void mpu6500_start(uint32_t now_ms);

/* Call on every main-loop pass. Returns true when *win holds a fresh valid window. */
bool mpu6500_poll(uint32_t now_ms, mpu_window_t *win);

/* False from the first fault until a valid window has been captured again. */
bool mpu6500_healthy(void);
const mpu_stats_t *mpu6500_stats(void);

#endif
