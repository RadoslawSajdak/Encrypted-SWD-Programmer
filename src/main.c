/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/dap/dap_link.h>
#include <cmsis_dap.h>
#include <zephyr/logging/log.h>

#include "receive_data.h"
#include "rcv_interface.h"
#include "usb.h"
/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */
#define BUFFER_SIZE 16
/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */

/* If the input interface is much faster than output it may prepare a few blocks. However data 
    should be received in loop based on available number */
static K_SEM_DEFINE(drdy, 0, 4);
LOG_MODULE_REGISTER(main, LOG_LEVEL_DBG);
/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */

static void data_ready(void)
{
    k_sem_give(&drdy);
}
/* ============================================================================================== */
/*                                        PUBLIC FUNCTIONS                                        */
int main(void)
{
    LOG_DBG("Booted");
    int err;
    int num;
    uint8_t buf[BUFFER_SIZE] = {0};
    struct rcv_interface_config cfg = {.read_size = 4,
                                       .data_ready = data_ready};
    struct rcv_api interface = {.write_cb = rcv_interface_write,
                                .free_space_get = rcv_interface_free_space};

    err = usb_init(&interface);
    if (err)
    {
        LOG_ERR("Could not set up USB");
        return err;
    }

    err = rcv_interface_register(&cfg);
    if (err)
    {
        LOG_ERR("Could not initialize rcv_interface");
        return err;
    }

    LOG_INF("App started");
    while(1)
    {
        k_sem_take(&drdy, K_FOREVER);
        while(rcv_interface_byte_number() >= cfg.read_size)
        {
            num = rcv_interface_read_bytes(buf, cfg.read_size);
            if (num == cfg.read_size)
            {
                LOG_DBG("RCV: %s (%d)", (char *)buf, cfg.read_size);
            }
            else if(num < cfg.read_size)
            {
                /* Should never happen since we run the iteration while data is ready */
                LOG_ERR("RCV: %s (%d)", (char *)buf, cfg.read_size);
            }
            else
            {
                __ASSERT(0,"Should never enter here");
            }
        }
    }
}
/* ============================================================================================== */