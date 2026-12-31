#include "counter_flash.h"
#include <string.h>
#include "mxc_device.h"
#include "flc.h"
#include "icc.h"

extern uint32_t __counter_nvm_start__;

static uint32_t base(void)
{
    return (uint32_t)&__counter_nvm_start__;
}

static int flash_read(uint32_t offset, uint32_t words[COUNTER_SLOT_WORDS])
{
    MXC_FLC_Read((int)(base() + offset), words, COUNTER_SLOT_WORDS * 4u);
    return 0;
}

/* The vector table and most handlers live in flash, so no interrupt may run
 * while it is being programmed or erased. A write takes microseconds; a page
 * erase (once per 512 records, about 36 h) takes tens of milliseconds and can
 * cost BLE a connection event. */
static int flash_write(uint32_t offset, const uint32_t words[COUNTER_SLOT_WORDS])
{
    uint32_t data[COUNTER_SLOT_WORDS];
    memcpy(data, words, sizeof(data));

    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    MXC_ICC_Disable(MXC_ICC0);
    int rc = MXC_FLC_Write128(base() + offset, data);
    MXC_ICC_Enable(MXC_ICC0);
    __set_PRIMASK(primask);
    return rc;
}

static int flash_erase_page(uint32_t page)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    MXC_ICC_Disable(MXC_ICC0);
    int rc = MXC_FLC_PageErase(base() + page * COUNTER_PAGE_SIZE);
    MXC_ICC_Enable(MXC_ICC0);
    __set_PRIMASK(primask);
    return rc;
}

const counter_flash_t counter_flash = { flash_read, flash_write, flash_erase_page };
