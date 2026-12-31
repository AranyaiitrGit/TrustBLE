/* Coin motor module on P1_6. On/off only: the demo needs no PWM, and the old software
 * PWM added a 100 Hz line to the vibration spectrum and jitter to the BLE loop. */
#ifndef VIB_MOTOR_H
#define VIB_MOTOR_H
#include <stdbool.h>

void vib_motor_init(void);
void vib_motor_set(bool on);

#endif
