#ifndef __APP__
#define __APP__
/* ============================================================================================== */
/*                                            INCLUDES                                            */
#include <zephyr/kernel.h>
/* ============================================================================================== */
/*                                        DEFINES/TYPEDEFS                                        */
#define DATA_CHUNK_SIZE (64)

enum cmd_id {
    CMD_ACK = 0,
    CMD_PUBKEY,
    CMD_DATA
} __packed;

__PACKED_STRUCT data_hdr {
	uint8_t  version;
	uint8_t  cmd;
    uint16_t chunk_idx;
	uint16_t chunk_cnt;
	uint32_t target_addr;
};


__PACKED_STRUCT app_packet {
    enum cmd_id cmd;
    union {
        uint8_t key[65];
        __PACKED_STRUCT {
            uint8_t nonce[12];
            struct data_hdr hdr;
            uint8_t payload[DATA_CHUNK_SIZE];
            uint8_t tag[16];
        } data;

    };
};
/* ============================================================================================== */
/*                                        PRIVATE VARIABLES                                       */

/* ============================================================================================== */
/*                                        PRIVATE FUNCTIONS                                       */

/* ============================================================================================== */
/*                                        PUBLIC FUNCTIONS                                        */
int app_run(void);
/* ============================================================================================== */
#endif