/* Last line of defence: resets the MCU if the main loop stops for about 2.7 s. */
#ifndef TB_WATCHDOG_H
#define TB_WATCHDOG_H
#include <stdbool.h>

/* Returns true if the previous reset was caused by this watchdog. */
bool tb_watchdog_start(void);
void tb_watchdog_feed(void);

#endif
