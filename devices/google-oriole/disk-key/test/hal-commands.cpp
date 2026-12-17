/*
 * The command numbers as Google's HAL sends them, from system/core's copy
 * of keymaster_ipc.h. km-seal.cpp asserts the same literals against the
 * TA's copy, so sender, receiver and km-seal all agree. This file is its own
 * translation unit because both headers define enum keymaster_command.
 */
#include <stdint.h>

#include <trusty_keymaster/ipc/keymaster_ipc.h>

static_assert(KM_GENERATE_KEY == 0x00);
static_assert(KM_BEGIN_OPERATION == 0x04);
static_assert(KM_UPDATE_OPERATION == 0x08);
static_assert(KM_FINISH_OPERATION == 0x0c);
static_assert(KM_CONFIGURE == 0x48);
static_assert(KM_GET_VERSION_2 == 0x70);
static_assert(KM_EARLY_BOOT_ENDED == 0x74);
static_assert(KM_SET_BOOT_PARAMS == 0x4000);
static_assert(KEYMASTER_RESP_BIT == 1 && KEYMASTER_STOP_BIT == 2);
static_assert(KEYMASTER_MAX_BUFFER_LENGTH == 4096);

int hal_header_checked = 1;
