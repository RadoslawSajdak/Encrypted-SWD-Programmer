#ifndef __RECEIVE_DATA_H__
#define __RECEIVE_DATA_H__
/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include <zephyr/kernel.h>

/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */
struct rcv_interface_config
{
    bool _initialized;
    uint16_t read_size;
    void (*data_ready)(void);
};
/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */

/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */

/* ============================================================================================== */
/*                                        PUBLIC FUNCTIONS                                        */
int rcv_interface_register(const struct rcv_interface_config *config);
int rcv_interface_unregister(void);
int rcv_interface_write(uint8_t *b, uint32_t len);
int rcv_interface_byte_number(void);
int rcv_interface_read_bytes(uint8_t *data, uint16_t len);
int rcv_interface_free_space(void);
/* ============================================================================================== */
#endif