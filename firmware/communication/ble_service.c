/******************************************************************************
 * BLE peripheral bring-up adapted from the MSDK BLE_periph example
 * (main.c WSF initialization + periph_main.c/stack_periph.c copied into
 * this folder). Our application pumps wsfOsDispatcher() between reports.
 ******************************************************************************/

#include <stdio.h>
#include <string.h>
#include "ble_service.h"
#include "mxc_delay.h"

#include "wsf_types.h"
#include "wsf_trace.h"
#include "wsf_bufio.h"
#include "wsf_msg.h"
#include "wsf_assert.h"
#include "wsf_buf.h"
#include "wsf_heap.h"
#include "wsf_cs.h"
#include "wsf_timer.h"
#include "wsf_os.h"
#include "app_terminal.h"
#if defined(HCI_TR_EXACTLE) && (HCI_TR_EXACTLE == 1)
#include "ll_init_api.h"
#endif
#include "pal_bb.h"
#include "pal_cfg.h"
#include "periph_api.h"

#define PLATFORM_UART_TERMINAL_BUFFER_SIZE 2048U

static wsfBufPoolDesc_t mainPoolDesc[] = { { 16, 8 }, { 32, 4 }, { 192, 8 }, { 256, 8 } };

#if defined(HCI_TR_EXACTLE) && (HCI_TR_EXACTLE == 1)
static LlRtCfg_t mainLlRtCfg;
#endif

extern void StackInitPeriph(void);

static void bleRxCallback(uint8_t *data, uint16_t len)
{
    printf("BLE central wrote %u bytes:", (unsigned)len);
    for (uint16_t i = 0; i < len; i++) {
        printf(" %02x", data[i]);
    }
    printf("\n");
}

void ble_service_init(void)
{
#if defined(HCI_TR_EXACTLE) && (HCI_TR_EXACTLE == 1)
    static BbRtCfg_t mainBbRtCfg;

    PalBbLoadCfg((PalBbCfg_t *)&mainBbRtCfg);
    LlGetDefaultRunTimeCfg(&mainLlRtCfg);
    PalCfgLoadData(PAL_CFG_ID_LL_PARAM, &mainLlRtCfg.maxAdvSets, sizeof(LlRtCfg_t) - 9);
#endif

    uint32_t memUsed;
    /* NOTE: WsfBufIoUartInit() is intentionally omitted - it reconfigures
     * UART0 (different clock source) and corrupts the board stdio console
     * at 115200 baud. We have no WSF terminal/trace output. */

#if defined(HCI_TR_EXACTLE) && (HCI_TR_EXACTLE == 1)
    const uint16_t maxRptBufSize = 12 + 2 + 255;
    const uint16_t aclBufSize = 12 + mainLlRtCfg.maxAclLen + 4 + BB_DATA_PDU_TAILROOM;

    mainPoolDesc[2].len = maxRptBufSize;
    mainPoolDesc[2].num = mainLlRtCfg.maxAdvReports;
    mainPoolDesc[3].len = aclBufSize;
    mainPoolDesc[3].num = mainLlRtCfg.numTxBufs + mainLlRtCfg.numRxBufs;
#endif

    const uint8_t numPools = sizeof(mainPoolDesc) / sizeof(mainPoolDesc[0]);

    WsfCsEnter();
    memUsed = WsfBufInit(numPools, mainPoolDesc);
    WsfHeapAlloc(memUsed);
    WsfCsExit();

    WsfOsInit();
    WsfTimerInit();
#if (WSF_TOKEN_ENABLED == TRUE) || (WSF_TRACE_ENABLED == TRUE)
    WsfTraceRegisterHandler(WsfBufIoWrite);
    WsfTraceEnable(TRUE);
#endif

    /* AppTerminalInit() omitted for the same UART0 reason as above. */

#if defined(HCI_TR_EXACTLE) && (HCI_TR_EXACTLE == 1)
    WsfCsEnter();
    LlInitRtCfg_t llCfg = { .pBbRtCfg = &mainBbRtCfg,
                            .wlSizeCfg = 4,
                            .rlSizeCfg = 4,
                            .plSizeCfg = 4,
                            .pLlRtCfg = &mainLlRtCfg,
                            .pFreeMem = WsfHeapGetFreeStartAddress(),
                            .freeMemAvail = WsfHeapCountAvailable() };

    memUsed = LlInit(&llCfg);
    WsfHeapAlloc(memUsed);
    WsfCsExit();

    bdAddr_t bdAddr;
    PalCfgLoadData(PAL_CFG_ID_BD_ADDR, bdAddr, sizeof(bdAddr_t));
    LlSetBdAddr((uint8_t *)&bdAddr);
#endif

    StackInitPeriph();
    PeriphStart();
    PeriphRegisterRXCallback(bleRxCallback);
}

void ble_service_pump_ms(uint32_t ms)
{
    while (ms > 0) {
        uint32_t chunk = (ms > 2) ? 2 : ms;
        wsfOsDispatcher();
        MXC_Delay(chunk * 1000u);
        ms -= chunk;
    }
    wsfOsDispatcher();
}

bool ble_service_send_report(const uint8_t *payload, uint32_t payload_len,
                             const uint8_t *tag, uint32_t tag_len)
{
    bool payload_ok = PeriphTXData((uint8_t *)payload, (uint16_t)payload_len);
    bool tag_ok = PeriphTXData((uint8_t *)tag, (uint16_t)tag_len);
    return payload_ok && tag_ok;
}
