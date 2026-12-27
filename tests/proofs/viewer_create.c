// tek_create_viewer over any buffer: bounds, clean failure, no leaks, and header rules of the spec
#include "proof.h"

int g_entries_validated;

// Proved in viewer_entries.c
tek_status contract_tek_validate_entries(const tek_viewer* view) {
    __CPROVER_assert(HEADER_IS_VALID(view) && __CPROVER_r_ok(view->buffer, view->bytes), "header is validated before entries");
    g_entries_validated = nondet_int() != 0;
    return g_entries_validated ? tek_status_ok : tek_status_err_malformed_file;
}

// Proved in viewer_chunk.c
tek_status contract_tek_validate_chunk(const tek_viewer* view, uint32_t entry) {
    __CPROVER_assert(entry < view->entries, "chunk entry exists");
    return nondet_int() ? tek_status_ok : tek_status_err_malformed_file;
}

int main(void) {
    uint64_t bytes = nondet_u64(); __CPROVER_assume(bytes < MAX_BYTES);
    uint8_t* file = malloc(bytes); __CPROVER_assume(file);

    uint64_t any = nondet_u64(); __CPROVER_assume(any < bytes);
    uint8_t any_value = file[any];

    tek_viewer_create_info info = {
        .access            = (tek_access)nondet_u32(),
        .buffer            = file,
        .bytes             = bytes,
        .skip_chunk_checks = nondet_int()
    };
    g_crc = g_zero = (call){0}; g_entries_validated = 0;

    tek_viewer* view = (tek_viewer*)file;   // Must be reset to NULL on failure
    tek_status status = tek_create_viewer(&view, &info);

    // Also fails if the buffer was freed
    __CPROVER_assert(file[any] == any_value, "given buffer is not modified");

    // Spec: order of checks
    if (tek_is_valid_access(info.access)) {
        if (bytes < 16 || memcmp(file, "TEKA\0\0\0\0", 8) != 0) {
            __CPROVER_assert(status == tek_status_err_malformed_file, "wrong magic is malformed");
        }
        else if (tek_read_u64(file + 8) != 0) {
            __CPROVER_assert(status == tek_status_err_unknown_version, "other version is unsupported");
        }
    }
    else __CPROVER_assert(status == tek_status_err_invalid_argument, "unknown access is rejected");

    if (status != tek_status_ok) {
        __CPROVER_assert(view == NULL, "NULL on failure");
        free(file);     // Ownership was not claimed
        return 0;
    }

    __CPROVER_assert(view->bytes == bytes && HEADER_IS_VALID(view), "header (Malformed Files 1, 3, 4)");
    __CPROVER_assert(g_crc.data == file + 24 && g_crc.bytes == view->content_begin - 24
        && g_crc.result == tek_read_u64(file + 16), "metadata checksum (Malformed Files 5)");
    __CPROVER_assert(g_zero.result && g_zero.data == file + view->names_begin + view->names_bytes
        && g_zero.bytes == view->content_begin - view->names_begin - view->names_bytes, "names padding (Malformed Files 6)");
    __CPROVER_assert(g_entries_validated, "entries are validated");

    // Verification cache
    __CPROVER_assert((view->verified != NULL) == (info.skip_chunk_checks && view->entries > 0), "cache exists only if needed");
    uint32_t entry = nondet_u32();
    if (view->verified && entry < view->entries) {
        __CPROVER_assert(((unsigned char*)view->verified)[entry] == TEK_ENTRY_NOT_VERIFIED, "cache starts as not verified");
    }

    // Ownership
    __CPROVER_assert((view->buffer != file) == (info.access == tek_access_make_copy), "copied only on request");
    __CPROVER_assert(((const uint8_t*)view->buffer)[any] == any_value, "copy has the same bytes");
    REACHABLE(info.skip_chunk_checks && info.access == tek_access_make_copy && view->entries > 1000);

    tek_free_viewer(view);
    if (info.access != tek_access_claim_ownership) free(file);
}
