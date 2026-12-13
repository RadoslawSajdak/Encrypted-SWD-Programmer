/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include "receive_data.h"
#include <zephyr/kernel.h>
#include <zephyr/sys/ring_buffer.h>

/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */
#define RING_BUF_SIZE 2048

/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */
static struct rcv_interface_config cfg = {._initialized = false};
static uint8_t ring_buffer[RING_BUF_SIZE];
static struct ring_buf ringbuf;
/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */

/* ============================================================================================== */
/*                                        PUBLIC FUNCTIONS                                        */
int rcv_interface_register(const struct rcv_interface_config *config)
{
    if (!config || !config->data_ready)
    {
        return -EINVAL;
    }

    if (cfg._initialized)
    {
        return -EALREADY;
    }

    ring_buf_init(&ringbuf, sizeof(ring_buffer), ring_buffer);
    memcpy(&cfg, config, sizeof(struct rcv_interface_config));
    cfg._initialized =  true;
    return 0; 
}

int rcv_interface_unregister(void)
{
    if (!cfg._initialized)
    {
        return -EALREADY;
    }

    ring_buf_reset(&ringbuf);
    memset(&ring_buffer, 0, ARRAY_SIZE(ring_buffer));
    cfg._initialized =  false;

    return 0;
}
int rcv_interface_write(uint8_t *b, uint32_t len)
{
    if (!cfg._initialized)
    {
        return -ENODEV;
    }

    int ret = ring_buf_put(&ringbuf, b, len);
    if (ret == 0)
    {
        return -ENOMEM;
    }
    if (rcv_interface_byte_number() >= cfg.read_size)
    {
        cfg.data_ready();
    }
    return ret;
}

int rcv_interface_byte_number(void)
{
    if (!cfg._initialized)
    {
        return -ENODEV;
    }
    return ring_buf_capacity_get(&ringbuf) - ring_buf_space_get(&ringbuf);
}

int rcv_interface_read_bytes(uint8_t *data, uint16_t len)
{
    if (!cfg._initialized)
    {
        return -ENODEV;
    }
    return ring_buf_get(&ringbuf, data, len);
}

int rcv_interface_free_space(void)
{
    if (!cfg._initialized)
    {
        return -ENODEV;
    }
    return ring_buf_space_get(&ringbuf);
}

/* ============================================================================================== */