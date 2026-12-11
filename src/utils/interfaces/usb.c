/*
 * Copyright (c) 2019 Intel Corporation
 *
 * SPDX-License-Identifier: Apache-2.0
 * 
 * Source: samples/subsys/usb/cdc-acm
 */
/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include <sample_usbd.h>

#include <stdio.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>

#include <zephyr/usb/usbd.h>
#include <zephyr/logging/log.h>

#include "usb.h"
#include <zephyr/kernel.h>

/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */
#define RX_BUF_SIZE 128

/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */

LOG_MODULE_REGISTER(cdc_acm_echo, LOG_LEVEL_WRN);

const struct device *const uart_dev = DEVICE_DT_GET_ONE(zephyr_cdc_acm_uart);
static const struct rcv_api *api  = NULL;
static struct usbd_context *sample_usbd;
K_SEM_DEFINE(dtr_sem, 0, 1);

/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */

static inline void print_baudrate(const struct device *dev)
{
    uint32_t baudrate;
    int ret;

    ret = uart_line_ctrl_get(dev, UART_LINE_CTRL_BAUD_RATE, &baudrate);
    if (ret)
    {
        LOG_WRN("Failed to get baudrate, ret code %d", ret);
    }
    else
    {
        LOG_INF("Baudrate %u", baudrate);
    }
}

static void sample_msg_cb(struct usbd_context *const ctx, const struct usbd_msg *msg)
{
    LOG_INF("USBD message: %s", usbd_msg_type_string(msg->type));

    if (usbd_can_detect_vbus(ctx))
    {
        if (msg->type == USBD_MSG_VBUS_READY)
        {
            if (usbd_enable(ctx))
            {
                LOG_ERR("Failed to enable device support");
            }
        }

        if (msg->type == USBD_MSG_VBUS_REMOVED)
        {
            if (usbd_disable(ctx))
            {
                LOG_ERR("Failed to disable device support");
            }
        }
    }

    if (msg->type == USBD_MSG_CDC_ACM_CONTROL_LINE_STATE)
    {
        uint32_t dtr = 0U;

        uart_line_ctrl_get(msg->dev, UART_LINE_CTRL_DTR, &dtr);
        if (dtr)
        {
            k_sem_give(&dtr_sem);
        }
    }

    if (msg->type == USBD_MSG_CDC_ACM_LINE_CODING)
    {
        print_baudrate(msg->dev);
    }
}

static int enable_usb_device_next(void)
{
    int err;

    sample_usbd = sample_usbd_init_device(sample_msg_cb);
    if (sample_usbd == NULL)
    {
        LOG_ERR("Failed to initialize USB device");
        return -ENODEV;
    }

    if (!usbd_can_detect_vbus(sample_usbd))
    {
        err = usbd_enable(sample_usbd);
        if (err)
        {
            LOG_ERR("Failed to enable device support");
            return err;
        }
    }

    LOG_INF("USB device support enabled");
    return 0;
}

static void interrupt_handler(const struct device *dev, void *user_data)
{
    ARG_UNUSED(user_data);

    while (true)
	{
        uart_irq_update(dev);

        if (uart_irq_is_pending(dev) <= 0)
		{
            break;
        }

        if (uart_irq_rx_ready(dev))
		{
            int recv_len, rb_len;
            uint8_t buffer[RX_BUF_SIZE];
            size_t len = MIN(api->free_space_get(), sizeof(buffer));

            if (len == 0)
            {
                /* Throttle because ring buffer is full */
                LOG_ERR("Dropped data");
                continue;
            }

            recv_len = uart_fifo_read(dev, buffer, len);
            if (recv_len < 0)
            {
                LOG_ERR("Failed to read UART FIFO");
                recv_len = 0;
            };

            rb_len = api->write_cb(buffer, recv_len);
            if (rb_len < recv_len)
            {
                LOG_ERR("Drop %u bytes", recv_len - rb_len);
            }
            LOG_DBG("tty fifo -> ringbuf %d bytes", rb_len);
        }
    }
}

/* ============================================================================================== */
/*                                        PUBLIC FUNCTIONS                                        */
int usb_init(const struct rcv_api *api_p)
{
    int ret;
    if (!device_is_ready(uart_dev))
    {
        LOG_ERR("CDC ACM device not ready");
        return 0;
    }

    ret = enable_usb_device_next();
    if (ret != 0)
    {
        LOG_ERR("Failed to enable USB device support");
        return 0;
    }

	if (!api_p || !api_p->write_cb || !api_p->free_space_get)
	{
		return -EINVAL;
	}
	api = api_p;

    LOG_INF("Wait for DTR");
    k_sem_take(&dtr_sem, K_FOREVER);
    LOG_INF("DTR set");

    /* They are optional, we use them to test the interrupt endpoint */
    ret = uart_line_ctrl_set(uart_dev, UART_LINE_CTRL_DCD, 1);
    if (ret)
    {
        LOG_WRN("Failed to set DCD, ret code %d", ret);
    }

    ret = uart_line_ctrl_set(uart_dev, UART_LINE_CTRL_DSR, 1);
    if (ret)
    {
        LOG_WRN("Failed to set DSR, ret code %d", ret);
    }

    /* Wait 100ms for the host to do all settings */
    k_msleep(100);

    uart_irq_callback_set(uart_dev, interrupt_handler);
    /* Enable rx interrupts */
    uart_irq_rx_enable(uart_dev);
    return 0;
}