// Queries and gets stay in bounds for any entry of any file, even if only its header was validated. GETTER selects the function
#include "proof.h"
#include "zstd_contracts.h"

enum { get_info, get_number, get_label, get_bytes, get_uncompressed_size, get_decompress };

int main(void) {
    tek_viewer view; make_any_view(&view);
    uint32_t entry = nondet_u32();
    tek_status status = tek_status_err_no_entry;

    switch (GETTER) {
    case get_info: {
        uint32_t count; tek_type type; uint8_t bytes; const char* name;
        __CPROVER_assert(tek_viewer_query_entry_count(&view, &count) == tek_status_ok && count == view.entries, "entry count");
        if (tek_viewer_query_entry_type(&view, entry, &type) == tek_status_ok) {
            __CPROVER_assert((uint32_t)type <= TEK_LAST_TYPE, "type is known");
        }
        status = tek_viewer_query_name(&view, entry, &bytes, &name);
        if (status == tek_status_ok) __CPROVER_assert(IS_READABLE(name, bytes), "name is readable");
    } break;
    case get_number: {
        int64_t as_int; double as_float;
        status = tek_viewer_get_as_int(&view, entry, &as_int);
        if (status == tek_status_ok) status = tek_viewer_get_as_float(&view, entry, &as_float);
    } break;
    case get_label: {
        uint8_t bytes; const char* label;
        status = tek_viewer_get_as_label(&view, entry, &bytes, &label);
        if (status == tek_status_ok) __CPROVER_assert(IS_READABLE(label, bytes), "label is readable");
    } break;
    case get_bytes: {
        uint64_t bytes; const uint8_t* data;
        status = tek_viewer_get_bytes(&view, entry, &bytes, &data);
        if (status == tek_status_ok) __CPROVER_assert(IS_READABLE(data, bytes), "data is readable");
    } break;
    case get_uncompressed_size: {
        uint64_t bytes;
        status = tek_viewer_get_uncompressed_size(&view, entry, &bytes);
    } break;
    case get_decompress: {
        uint64_t capacity = nondet_u64(); __CPROVER_assume(capacity < MAX_BYTES);
        void* out = malloc(capacity); __CPROVER_assume(out);
        status = tek_viewer_get_decompress(&view, entry, capacity, out);
    } break;
    }

    if (entry >= view.entries) __CPROVER_assert(status == tek_status_err_no_entry, "missing entry is reported");
    REACHABLE(status == tek_status_ok && entry > 1000);
}
