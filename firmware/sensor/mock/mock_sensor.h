#ifndef MOCK_SENSOR_H_
#define MOCK_SENSOR_H_

#include <stdint.h>

/* Synthetic fault scenarios injected by the mock sensor (simulation only).
 * The real driver has no concept of these; they exist so the downstream
 * pipeline can be verified before the ADXL355/ADT7420 arrive. */
typedef enum {
    MOCK_NORMAL = 0,
    MOCK_IMBALANCE = 1,     /* dominant 1x rotational harmonic */
    MOCK_MISALIGNMENT = 2,  /* dominant 2x harmonic */
    MOCK_BEARING = 3,       /* broadband noise + impulses */
} mock_mode_t;

/* Scenario injected into the most recently generated window (test harness). */
mock_mode_t mock_sensor_last_mode(void);

#endif /* MOCK_SENSOR_H_ */
