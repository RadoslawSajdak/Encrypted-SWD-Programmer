/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "app.h"

#include "receive_data.h"
#include "rcv_interface.h"
#include "usb.h"

#include "crypto.h"
/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */
#define BUFFER_SIZE 128
#define READ_SIZE 104

/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */
/* If the input interface is much faster than output it may prepare a few blocks. However data 
    should be received in loop based on available number */
static K_SEM_DEFINE(drdy, 0, 4);
static uint8_t plain[2048];
LOG_MODULE_REGISTER(app, LOG_LEVEL_DBG);

/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */
static void data_ready(void)
{
    k_sem_give(&drdy);
}

/* ============================================================================================== */
/*                                        PUBLIC FUNCTIONS                                        */
int app_run(void)
{
    int err;
    int num;
    uint8_t buf[BUFFER_SIZE] = {0};
    size_t pkt_len;

    const struct rcv_interface_config cfg = {.read_size = READ_SIZE,
                                             .data_ready = data_ready};
    const struct rcv_api interface = {.write_cb = rcv_interface_write,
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
                err = crypto_decrypt(buf,
                                     buf + CRYPTO_PUBKEY_LEN,
                                     NULL, 0,
                                     buf + CRYPTO_HDR_LEN, cfg.read_size - CRYPTO_HDR_LEN,
                                     plain, sizeof(plain), &pkt_len);

                LOG_DBG("RCV: %s (%d)", (char *)plain, err);
                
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
