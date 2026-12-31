#include "tb_time.h"
#include "mxc_device.h"
#include "tmr.h"

/* TMR3 free-running at PCLK. The MAX32655 has no DWT cycle counter, and Cordio
 * owns TMR0 and TMR1. */
#define TB_TMR MXC_TMR3

static uint32_t s_last, s_rem, s_ms;

void tb_time_init(void)
{
    mxc_tmr_cfg_t cfg = { 0 };

    MXC_TMR_Shutdown(TB_TMR);
    cfg.pres = MXC_TMR_PRES_1;
    cfg.mode = MXC_TMR_MODE_CONTINUOUS;
    cfg.bitMode = MXC_TMR_BIT_MODE_32;
    cfg.clock = MXC_TMR_APB_CLK;
    cfg.cmp_cnt = 0xFFFFFFFFu;
    MXC_TMR_Init(TB_TMR, &cfg, false);
    MXC_TMR_Start(TB_TMR);
    s_last = tb_cycles();
    s_rem = 0;
    s_ms = 0;
}

uint32_t tb_cycles(void)
{
    return TB_TMR->cnt;
}

uint32_t tb_us_to_cycles(uint32_t us)
{
    return us * (PeripheralClock / 1000000u);
}

void tb_delay_us(uint32_t us)
{
    uint32_t start = tb_cycles(), want = tb_us_to_cycles(us);
    while ((tb_cycles() - start) < want) {}
}

uint32_t tb_millis(void)
{
    uint32_t now = tb_cycles(), per_ms = PeripheralClock / 1000u;
    uint64_t total = (uint64_t)(now - s_last) + s_rem;

    s_last = now;
    s_ms += (uint32_t)(total / per_ms);
    s_rem = (uint32_t)(total % per_ms);
    return s_ms;
}
