/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/dap/dap_link.h>
#include <cmsis_dap.h>
#include <zephyr/logging/log.h>
/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */

/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */

DAP_LINK_CONTEXT_DEFINE(sample_dap_ctx, DEVICE_DT_GET_ONE(zephyr_swdp_gpio));
LOG_MODULE_REGISTER(main, LOG_LEVEL_DBG);
/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */

static int dap_cmd(const uint8_t *req, const char *name)
{
    static uint8_t rsp[64] = {0};
    int ret = dap_link_execute_cmd(&sample_dap_ctx, req, rsp);

    if (ret < 0) {
        LOG_ERR("%s failed: %d", name, ret);
        return ret;
    }
    LOG_HEXDUMP_INF(rsp, ret, name);
    return ret;
}

/* ============================================================================================== */
/*                                        PUBLIC FUNCTIONS                                        */
int main(void)
{
    /* Test main - just connect to the target using DAP and reset it with pin-reset */
    int ret = dap_link_init(&sample_dap_ctx);
    if (ret) {
        return ret;
    }

    /* DAP_Connect, port SWD -> expect 02 01 */
    static const uint8_t connect[] = {ID_DAP_CONNECT, DAP_PORT_SWD};

    /* DAP_SWJ_Clock, 1 MHz (u32 LE) -> 11 00 */
    static const uint8_t clock[] = {ID_DAP_SWJ_CLOCK, 0x40, 0x42, 0x0F, 0x00};

    /* DAP_TransferConfigure: idle=0, wait_retry=100, match_retry=0 -> 04 00 */
    static const uint8_t xfer_cfg[] = {ID_DAP_TRANSFER_CONFIGURE, 0x00, 100, 0x00, 0x00, 0x00};

    /* DAP_SWD_Configure: turnaround=1, no data phase -> 13 00 */
    static const uint8_t swd_cfg[] = {ID_DAP_SWDP_CONFIGURE, 0x00};

    /* DAP_SWJ_Sequence, 136 bits, LSB first:
     * 56x '1' (line reset), 0xE79E (JTAG->SWD), 56x '1', 8x '0' (idle)
     * -> 12 00 */
    static const uint8_t swj_seq[] = {ID_DAP_SWJ_SEQUENCE, 136,
        0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
        0x9E, 0xE7,
        0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
        0x00};

    /* DAP_Transfer: index 0, count 1, request 0x02 = DP read @0x0 (DPIDR)
     * -> 05 01 01 <DPIDR LE> */
    static const uint8_t read_dpidr[] = {ID_DAP_TRANSFER, 0x00, 0x01, 0x02};

    /* DAP_SWJ_Reset: value 0 (low = active), only nReset pin */
    static uint8_t request_reset[] = {ID_DAP_SWJ_PINS, 0, BIT(SWDP_nRESET_PIN)};

    dap_cmd(connect, "connect");
    dap_cmd(clock, "swj_clock");
    dap_cmd(xfer_cfg, "xfer_cfg");
    dap_cmd(swd_cfg, "swd_cfg");
    dap_cmd(swj_seq, "swj_seq");
    dap_cmd(read_dpidr, "dpidr");
    dap_cmd(request_reset, "reset");
    k_msleep(200);
    /* DAP_SWJ_Reset: value 1 (high = inactive), only nReset pin */
    request_reset[1] = BIT(SWDP_nRESET_PIN);
    dap_cmd(request_reset, "reset");

    return 0;
}
/* ============================================================================================== */