// tek_name_comp gives the order defined by the spec, for all pairs of names
#include "proof.h"

// Spec: Names Lexicographic Order Algorithm
static int spec_order(uint8_t a_length, const uint8_t* a, uint8_t b_length, const uint8_t* b) {
    for (int i = 0; i < (a_length < b_length ? a_length : b_length); i++) {
        if (a[i] < b[i]) return -1;
        if (a[i] > b[i]) return 1;
    }
    if (a_length < b_length) return -1;
    if (a_length > b_length) return 1;
    return 0;
}

int main(void) {
    uint8_t a[TEK_MAX_STRING], b[TEK_MAX_STRING];   // Not initialised, so any
    uint8_t a_length = nondet_u8(), b_length = nondet_u8();

    int result = tek_name_comp(a_length, a, b_length, b);
    __CPROVER_assert((result > 0) - (result < 0) == spec_order(a_length, a, b_length, b), "order is the one from the spec");
    REACHABLE(result == 0);
}
