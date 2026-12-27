/*
----------------------------------------------------------------
Contents:
Proof that tek_crc64 gives the checksum defined by the spec, for every input. It is an ordinary program, CBMC is not used.

----------------------------------------------------------------
Notes:
- A step of tek_crc64 (8 bytes, or 1 byte of the tail) takes a state and data, and gives the next state. Same for the spec algorithm
- Spec step is linear over XOR: step(a ^ b) = step(a) ^ step(b). Step of tek_crc64 is linear if all its tables are, see 1)
- Linear functions equal for every single bit set are equal for all values. Bits of data are checked in 2), bits of state in 3)
- Steps are equal, so by induction the checksums are equal for any length
*/

#define TEKA_IMPL
#include "teka/teka.h"
#include <stdio.h>

static uint64_t spec_crc64(uint64_t length, const uint8_t* data) {
    uint64_t crc = 0;
    for (uint64_t i = 0; i < length; ++i) {
        crc ^= (uint64_t)data[i] << 56;
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 63) ? (crc << 1) ^ 0x42F0E1EBA9EA3693ull : crc << 1;
    }
    return crc;
}

static int is_same(uint64_t length, const uint8_t* data) {
    return tek_crc64(length, data) == spec_crc64(length, data);
}

// Count of linearly independent rows
static int rank_of(uint64_t rows[64]) {
    int rank = 0;
    for (int bit = 63; bit >= 0; --bit) {
        int pivot = rank;
        while (pivot < 64 && !((rows[pivot] >> bit) & 1)) pivot++;
        if (pivot == 64) continue;

        uint64_t tmp = rows[pivot]; rows[pivot] = rows[rank]; rows[rank] = tmp;
        for (int i = rank + 1; i < 64; ++i) {
            if ((rows[i] >> bit) & 1) rows[i] ^= rows[rank];
        }
        rank++;
    }
    return rank;
}

int main(void) {
    int errors = 0;

    // 1) Tables are linear
    for (int n = 0; n < 8; ++n) {
        for (int a = 0; a < 256; ++a) {
            for (int b = 0; b < 256; ++b) {
                errors += TEK_CRC64_TABLE[n][a ^ b] != (TEK_CRC64_TABLE[n][a] ^ TEK_CRC64_TABLE[n][b]);
            }
        }
    }

    // 2) Every bit of data, with zero state
    uint64_t states[64];
    for (int bit = 0; bit < 64; ++bit) {
        uint8_t data[16] = {0}; data[bit / 8] = (uint8_t)(1u << (bit % 8));
        errors += !is_same(8, data);
        if (bit < 8) errors += !is_same(1, data);

        // 3) States after these 8 bytes, with zero data in the next step
        states[bit] = tek_crc64(8, data);
        errors += !is_same(16, data);
        errors += !is_same(9, data);
    }

    // The states must be independent, so any state is a XOR of them
    errors += rank_of(states) != 64;

    if (errors) printf("%d errors\n", errors);
    return errors != 0;
}
