// tek_viewer_verify_entry gives the right result on the first and on every next call, whatever valid state the cache is in
#include "proof.h"

uint32_t g_verified;    // Entry being verified
int      g_is_valid;    // Its chunk is valid

// Proved in viewer_chunk.c. The result depends only on the file, so it is always the same
tek_status contract_tek_validate_chunk(const tek_viewer* view, uint32_t entry) {
    __CPROVER_assert(entry < view->entries && entry == g_verified, "the given entry is validated");
    return g_is_valid ? tek_status_ok : tek_status_err_malformed_file;
}

int main(void) {
    tek_viewer view; memset(&view, 0, sizeof(view));
    view.entries = nondet_u32(); __CPROVER_assume(view.entries <= TEK_MAX_ENTRIES);
    g_verified = nondet_u32();
    g_is_valid = nondet_int() != 0;

    tek_status    expected = g_is_valid ? tek_status_ok   : tek_status_err_malformed_file;
    unsigned char state    = g_is_valid ? TEK_ENTRY_VALID : TEK_ENTRY_MALFORMED;

    // Other threads may have verified the entry before
    unsigned char* cache = NULL;
    if (nondet_int() && view.entries > 0) {
        cache = malloc(view.entries); __CPROVER_assume(cache);
        if (g_verified < view.entries) __CPROVER_assume(cache[g_verified] == TEK_ENTRY_NOT_VERIFIED || cache[g_verified] == state);
    }
    view.verified = (atomic_uchar*)cache;

    tek_status first  = tek_viewer_verify_entry(&view, g_verified);
    tek_status second = tek_viewer_verify_entry(&view, g_verified);
    __CPROVER_assert(first == second, "result does not change");

    if (g_verified >= view.entries) {
        __CPROVER_assert(first == tek_status_err_no_entry, "missing entry is reported");
        return 0;
    }
    if (!cache) {
        __CPROVER_assert(first == tek_status_ok, "without cache everything was verified on creation");
        return 0;
    }
    __CPROVER_assert(first == expected, "result is right");
    __CPROVER_assert(cache[g_verified] == state, "result is cached");
    REACHABLE(view.entries > 1000);
}
