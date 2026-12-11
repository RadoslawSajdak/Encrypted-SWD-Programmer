/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include <errno.h>
#include <zephyr/ztest.h>

#include "receive_data.h"

/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */

#define FILL_LIMIT 0x10000
#define FILL_VALUE (0x5A)

/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */
static K_SEM_DEFINE(drdy, 0, 3);
/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */

static void data_ready_cb(void)
{
	k_sem_give(&drdy);
}

static struct rcv_interface_config config = {
    .data_ready = data_ready_cb,
	.read_size = 128
};

/* Write bytes until one is rejected; return the number accepted or error code */
static int fill_buffer(uint32_t num)
{
    uint8_t b = FILL_VALUE;
    uint8_t buf[FILL_LIMIT];
    int start_count = rcv_interface_byte_number();
    int count = start_count;
    int wr = 0;
    
    memset(buf, b, num);
    wr = rcv_interface_write(buf, num);
    if (wr <= 0)
        return wr;
    count += wr;

    
    zassert_true((count > start_count) && (count < FILL_LIMIT), "buffer did not fill: %d", count);
    zassert_equal(rcv_interface_byte_number(), count);

    return count;
}

static void receive_data_before(void *unused)
{
    zassert_ok(rcv_interface_register(&config));
	zassert_equal(rcv_interface_byte_number(), 0);
}

static void receive_data_after(void *unused)
{
    zassert_ok(rcv_interface_unregister());
	zassert_equal(rcv_interface_byte_number(), -ENODEV);
    k_sem_reset(&drdy);
}
/* ============================================================================================== */
/*                                              TESTS                                             */
ZTEST(receive_data, test_register_null_config)
{
    zassert_equal(rcv_interface_register(NULL), -EINVAL);
}

ZTEST(receive_data, test_register_without_data_ready_callback)
{
    struct rcv_interface_config wrong_cfg = {0};

    zassert_equal(rcv_interface_register(&wrong_cfg), -EINVAL);
}

ZTEST(receive_data, test_register_twice)
{
    zassert_equal(rcv_interface_register(&config), -EALREADY);
}

ZTEST(receive_data, test_read_empty)
{
    uint8_t data[4];
    uint16_t len = sizeof(data);

    zassert_equal(rcv_interface_read_bytes(data, len), 0);
}

ZTEST(receive_data, test_write_byte)
{
    uint8_t out = 0U;
    uint16_t len = 1U;

    zassert_equal(fill_buffer(len), 1);
    zassert_equal(rcv_interface_read_bytes(&out, len), len);
    zassert_equal(out, FILL_VALUE);
    zassert_equal(rcv_interface_byte_number(), 0);
}

ZTEST(receive_data, test_write_block_fifo_order)
{
    uint8_t in[] = {0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U, 0x08U};
    uint8_t out[sizeof(in)] = {0};
    uint16_t len = sizeof(out);

    zassert_equal(rcv_interface_write(in, sizeof(in)), sizeof(in));
    zassert_equal(rcv_interface_byte_number(), (int)sizeof(in));

    zassert_equal(rcv_interface_read_bytes(out, len), (int)sizeof(in));
    zassert_mem_equal(out, in, sizeof(in));
    zassert_equal(rcv_interface_byte_number(), 0);
}

ZTEST(receive_data, test_read_limited_by_len)
{
    uint8_t in[] = {0x11U, 0x22U, 0x33U, 0x44U, 0x55U, 0x66U, 0x77U, 0x88U};
    uint8_t out[sizeof(in)] = {0};
    uint16_t len = 4U;

    zassert_equal(rcv_interface_write(in, sizeof(in)), sizeof(in));

    zassert_equal(rcv_interface_read_bytes(out, len), len);
    zassert_mem_equal(out, in, len);
    zassert_equal(out[len], 0U, "read past the requested length");
    zassert_equal(rcv_interface_byte_number(), sizeof(in) - len);
}

ZTEST(receive_data, test_write_byte_when_full)
{
    uint8_t b = 0x77U;
    int capacity = fill_buffer(FILL_LIMIT);

    zassert_equal(rcv_interface_write(&b, 1), -ENOMEM);
    zassert_equal(rcv_interface_byte_number(), capacity);
}

ZTEST(receive_data, test_write_block_when_full)
{
    uint8_t block[] = {0x77, 0x78, 0x79, 0x80};
    int capacity = fill_buffer(FILL_LIMIT);

    zassert_equal(rcv_interface_write(block, sizeof(block)), -ENOMEM);
    zassert_equal(rcv_interface_byte_number(), capacity);
}

ZTEST(receive_data, test_write_block_partial)
{
    uint8_t block[8] = {0};
    uint8_t scratch[4];
    uint16_t len = sizeof(scratch);
    int capacity = fill_buffer(FILL_LIMIT);

    /* Free 4 bytes, then offer 8: only 4 fit and the count is returned. */
    zassert_equal(rcv_interface_read_bytes(scratch, len), 4);
    zassert_equal(rcv_interface_write(block, sizeof(block)), 4);
    zassert_equal(rcv_interface_byte_number(), capacity);
}

ZTEST(receive_data, test_cb_called_once_when_enough_data)
{
	zassert_equal(k_sem_count_get(&drdy), 0);
	fill_buffer(config.read_size);
	zassert_equal(k_sem_take(&drdy, K_NO_WAIT), 0);
}

ZTEST(receive_data, test_cb_not_called_when_not_enough_data)
{
	zassert_equal(k_sem_count_get(&drdy), 0);
	fill_buffer(config.read_size - 1);
	zassert_equal(k_sem_take(&drdy, K_NO_WAIT), -EBUSY);
}

ZTEST(receive_data, test_cb_called_once_for_n_times_read_size)
{
    zassert_equal(k_sem_count_get(&drdy), 0);
    fill_buffer(config.read_size * 3);
    zassert_equal(k_sem_count_get(&drdy), 1);
}

ZTEST(receive_data, test_cb_called_2_times_while_some_data_is_already_in_the_buffer)
{
    zassert_equal(k_sem_count_get(&drdy), 0);
    fill_buffer(config.read_size * 3);
    fill_buffer(5);
    zassert_equal(k_sem_count_get(&drdy), 2);
}

ZTEST_SUITE(receive_data, NULL, NULL, receive_data_before, receive_data_after, NULL);
