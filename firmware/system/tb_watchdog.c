#include "tb_watchdog.h"
#include "mxc_device.h"
#include "wdt.h"

bool tb_watchdog_start(void)
{
    mxc_wdt_cfg_t cfg = { 0 };
    bool was_wdt = MXC_WDT_GetResetFlag(MXC_WDT0) != 0;

    cfg.mode = MXC_WDT_COMPATIBILITY;
    MXC_WDT_Init(MXC_WDT0, &cfg);
    MXC_WDT_Disable(MXC_WDT0);
    MXC_WDT_ClearResetFlag(MXC_WDT0);
    MXC_WDT_ClearIntFlag(MXC_WDT0);
    MXC_WDT_SetClockSource(MXC_WDT0, MXC_WDT_PCLK);

    cfg.upperResetPeriod = MXC_WDT_PERIOD_2_27; /* 2^27 / 50 MHz = 2.68 s */
    cfg.upperIntPeriod = MXC_WDT_PERIOD_2_26;
    MXC_WDT_SetResetPeriod(MXC_WDT0, &cfg);
    MXC_WDT_DisableInt(MXC_WDT0);
    MXC_WDT_EnableReset(MXC_WDT0);
    MXC_WDT_ResetTimer(MXC_WDT0);
    MXC_WDT_Enable(MXC_WDT0);
    return was_wdt;
}

void tb_watchdog_feed(void)
{
    MXC_WDT_ResetTimer(MXC_WDT0);
}
