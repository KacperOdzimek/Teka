// tek_viewer_find finds a name exactly when it exists, for any number of entries. Names are sorted, proved in viewer_entries.c
#include "proof.h"

size_t contract_strlen(const char* string) {
    (void)string;
    return nondet_size();
}

int contract_tek_view_get_entry_name(const tek_viewer* view, uint32_t entry, uint8_t* out_bytes, const char** out_ptr) {
    __CPROVER_assert(entry < view->entries, "compared entry exists");
    g_probe = entry; *out_bytes = 0; *out_ptr = NULL;
    return 1;
}

// Names before g_position are smaller than the searched one, and names after it are bigger
int contract_tek_name_comp_sorted(uint8_t a_length, const uint8_t* a, uint8_t b_length, const uint8_t* b) {
    (void)a_length; (void)a; (void)b_length; (void)b;
    if (g_probe < g_position)                  return -1;
    if (g_is_present && g_probe == g_position) return 0;
    return 1;
}

int main(void) {
    tek_viewer view; memset(&view, 0, sizeof(view));
    view.entries = nondet_u32();
    g_position   = nondet_u32();
    g_is_present = nondet_int() != 0;
    __CPROVER_assume(g_position <= view.entries && (!g_is_present || g_position < view.entries));

    const uint32_t untouched = nondet_u32();
    uint32_t entry = untouched;
    tek_status status = tek_viewer_find(&view, "", &entry);

    if (status != tek_status_err_name_too_long) {
        if (g_is_present) __CPROVER_assert(status == tek_status_ok && entry == g_position, "present name is found");
        else              __CPROVER_assert(status == tek_status_err_no_entry && entry == untouched, "missing name is not found");
    }
    REACHABLE(status == tek_status_ok && view.entries > 1000);
    free(NULL);     // Needed by loop contracts, see proof.h
}
