// Helpers walking over a buffer, for any length. LOOP selects the helper
#include "proof.h"

enum { loop_crc64, loop_is_zero, loop_is_valid_ascii };

int main(void) {
    uint64_t length = nondet_u64(); __CPROVER_assume(length < MAX_BYTES);
    uint8_t* data = malloc(length); __CPROVER_assume(data);
    g_byte = nondet_u64();

    int result = 1;
    switch (LOOP) {
    case loop_crc64: {
        tek_crc64(length, data);    // Only bounds, the result is proved in crc64.c
    } break;
    case loop_is_zero: {
        result = tek_is_zero(data, length);
        if (result && g_byte < length) __CPROVER_assert(data[g_byte] == 0, "accepts only zeros");
    } break;
    case loop_is_valid_ascii: {
        result = tek_is_valid_ascii(data, length);
        if (result && g_byte < length) __CPROVER_assert(data[g_byte] >= 32 && data[g_byte] <= 126, "accepts only [32-126]");
    } break;
    }
    if (length == 0) __CPROVER_assert(result, "empty buffer is accepted");
    REACHABLE(result && length > 1000);
    free(data);
}
