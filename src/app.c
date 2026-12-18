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
#define BUFFER_SIZE 256
#define READ_SIZE 128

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

    const struct rcv_interface_config cfg = {.read_size = sizeof(struct app_packet),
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
    size_t len;
    crypto_get_public_key(buf, sizeof(buf), &len);
    LOG_HEXDUMP_DBG(buf, len, "Pub:");

    while(1)
    {
        k_sem_take(&drdy, K_FOREVER);
        while(rcv_interface_byte_number() >= cfg.read_size)
        {
            struct app_packet *pkt = k_malloc(sizeof(struct app_packet));
            num = rcv_interface_read_bytes((uint8_t *)pkt, cfg.read_size);
            if (num == cfg.read_size)
            {
                if (pkt->cmd == CMD_PUBKEY)
                {
                    crypto_destroy_aes_key();
                    err = crypto_derive_aes_key(pkt->key);
                    LOG_DBG("Derieved AES key(%d)", err);
                }
                else if (pkt->cmd == CMD_DATA)
                {                   
                    err = crypto_decrypt(pkt->data.nonce,
                                        (uint8_t *)&pkt->data.hdr, sizeof(pkt->data.hdr),
                                        (uint8_t *)&pkt->data.payload, sizeof(pkt->data.payload) + sizeof(pkt->data.tag),
                                        plain, sizeof(plain), &pkt_len);
                    LOG_DBG("Got Data: %s (%d)", (char *)plain, err);
                }

                
                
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
            k_free(pkt);
        }
    }
}
/* ============================================================================================== */
