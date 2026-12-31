/* TMR3 time base; "cycles" are timer ticks. Independent of SysTick, so it is safe next to Cordio. */
#ifndef TB_TIME_H
#define TB_TIME_H
#include <stdint.h>

void tb_time_init(void);
uint32_t tb_cycles(void);
uint32_t tb_us_to_cycles(uint32_t us);
void tb_delay_us(uint32_t us);

/* Millisecond clock. Must be called at least once every 80 s (the main loop does). */
uint32_t tb_millis(void);

#endif
