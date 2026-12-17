/*
 * Stand-in for Trusty's uapi/trusty_uuid.h, which the KeyMint TA's
 * ipc/keymaster_ipc.h includes for two TA-only declarations. km-seal reads
 * that header for the command numbers, so they come from the receiver's own
 * source, and never calls the declarations. Same layout as Trusty's.
 */
#pragma once

#include <stdint.h>

typedef struct uuid {
    uint32_t time_low;
    uint16_t time_mid;
    uint16_t time_hi_and_version;
    uint8_t clock_seq_and_node[8];
} uuid_t;
