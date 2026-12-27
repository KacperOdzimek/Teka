// Little endian and overflow helpers, for all values
#include "proof.h"

int main(void) {
    uint8_t* p = malloc(8); __CPROVER_assume(p);
    uint64_t value = nondet_u64(), position;

    // Reads give back what was written, bytes are in little endian order
    position = 0; tek_write_u64(p, &position, value);
    __CPROVER_assert(position == 8 && tek_read_u64(p) == value, "u64 round trip");
    __CPROVER_assert(p[0] == (uint8_t)value && p[7] == (uint8_t)(value >> 56), "u64 is little endian");

    position = 0; tek_write_u32(p, &position, (uint32_t)value);
    __CPROVER_assert(position == 4 && tek_read_u32(p) == (uint32_t)value, "u32 round trip");
    __CPROVER_assert(p[0] == (uint8_t)value && p[3] == (uint8_t)(value >> 24), "u32 is little endian");

    position = 0; tek_write_i64(p, &position, (int64_t)value);
    __CPROVER_assert(position == 8 && tek_read_i64(p) == (int64_t)value, "i64 round trip");

    // Compared as bits, value may be NaN
    double number; memcpy(&number, &value, 8);
    position = 0; tek_write_double(p, &position, number);
    double read = tek_read_double(p); uint64_t bits; memcpy(&bits, &read, 8);
    __CPROVER_assert(position == 8 && bits == value, "double round trip keeps all bits");

    // Overflow checks are exact
    uint64_t a = nondet_u64(), b = nondet_u64(), total = nondet_u64(), out;
    __CPROVER_assert(tek_add_u64_checked(a, b, &out) == !__CPROVER_overflow_plus(a, b), "add fails only on overflow");
    __CPROVER_assert(tek_range_fits(total, a, b) == ((unsigned __int128)a + b <= total), "range_fits is exact");

    uint64_t alignment = 1ull << (nondet_u8() & 63);
    if (tek_align_checked(a, alignment, &out)) {
        __CPROVER_assert(out >= a && out - a < alignment && (out & (alignment - 1)) == 0, "align gives the next multiple");
        __CPROVER_assert(out == tek_align(a, alignment), "both aligns are the same");
    }
    else {
        __CPROVER_assert(a > UINT64_MAX - (alignment - 1), "align fails only on overflow");
    }
    REACHABLE(1);
}
