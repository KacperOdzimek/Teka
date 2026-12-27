// tek_validate_chunk: accepts exactly the chunks that follow the spec, for any entry of a file accepted by tek_validate_entries
#include "proof.h"

int main(void) {
    tek_viewer view; make_any_view(&view);

    // Facts proved in viewer_entries.c. Entry is the first one, or has a previous one
    __CPROVER_assume(g_index < view.entries && ENTRY_IS_VALID(&view, g_entry));
    uint32_t entry = g_index; tek_view_entry idx = g_entry; uint64_t prev_end = 0;
    if (nondet_int()) {
        __CPROVER_assume(g_index == 0 && g_entry.data_offset == 0);
    }
    else {
        __CPROVER_assume(g_index + 1 < view.entries && ENTRY_IS_VALID(&view, g_next) && NEXT_IS_CANONICAL(&view, g_entry, g_next));
        entry = g_index + 1; idx = g_next; prev_end = DATA_END(g_entry);
    }

    tek_status status = tek_validate_chunk(&view, entry);
    const uint8_t* content = (const uint8_t*)view.buffer + view.content_begin;

    __CPROVER_assert(g_crc.data == content + idx.data_offset && g_crc.bytes == idx.data_bytes,
        "checksum covers exactly the chunk");
    if (status != tek_status_ok) {
        __CPROVER_assert(status == tek_status_err_malformed_file, "rejected as malformed");
        __CPROVER_assert(g_crc.result != idx.checksum || !g_zero.result || (idx.type == tek_type_label && !g_ascii.result),
            "rejected only for a reason");
        return 0;
    }

    __CPROVER_assert(g_crc.result == idx.checksum, "checksum (Malformed Files 13)");
    __CPROVER_assert(g_zero.result && g_zero.data == content + prev_end
        && g_zero.bytes == idx.data_offset - prev_end, "padding (Malformed Files 14)");
    if (idx.type == tek_type_label) {
        __CPROVER_assert(g_ascii.result && g_ascii.data == content + idx.data_offset
            && g_ascii.bytes == idx.data_bytes, "label characters (Malformed Files 15)");
    }
    REACHABLE(entry > 1000 && idx.type == tek_type_label);
}
