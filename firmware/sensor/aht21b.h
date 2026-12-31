/* AHT21B on P0_30 (SCL) / P0_31 (SDA). Non-blocking, CRC-checked, self-recovering. */
#ifndef AHT21B_H
#define AHT21B_H
#include <stdbool.h>
#include <stdint.h>

void aht21b_start(uint32_t now_ms);

/* Call on every main-loop pass. Measures every 2 s; returns true on a new reading. */
bool aht21b_poll(uint32_t now_ms, int16_t *temp_c_x100, uint16_t *rh_x100);

/* False if there has been no valid reading for 10 s. */
bool aht21b_healthy(uint32_t now_ms);
uint32_t aht21b_errors(void);

#endif
