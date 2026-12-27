// tek_validate_entries: accepted index follows the spec, for any number of entries
#include "proof.h"

int main(void) {
    tek_viewer view; make_any_view(&view);
    if (tek_validate_entries(&view) != tek_status_ok) return 0;

    if (view.entries == 0) {
        __CPROVER_assert(view.names_bytes == 0 && view.content_bytes == 0, "file without entries has empty sections");
    }
    if (g_index >= view.entries) return 0;

    __CPROVER_assert(ENTRY_IS_VALID(&view, g_entry), "entry (Malformed Files 7, 10, 11)");
    __CPROVER_assert(g_name_is_ascii, "name characters (Malformed Files 9)");

    if (g_index == 0) {
        __CPROVER_assert(g_entry.name_offset == 0 && g_entry.data_offset == 0, "first entry is at 0");
    }
    if (g_index + 1 < view.entries) {
        __CPROVER_assert(NEXT_IS_CANONICAL(&view, g_entry, g_next), "next entry position (Malformed Files 7, 11)");
        __CPROVER_assert(g_names_increase, "names strictly increase (Malformed Files 8)");
    }
    else {
        __CPROVER_assert(NAME_END(&view, g_entry) == view.names_bytes, "names length (Malformed Files 7)");
        __CPROVER_assert(DATA_END(g_entry) == view.content_bytes, "contents length (Malformed Files 12)");
    }
    REACHABLE(view.entries > 1000 && g_index > 500);
    free((void*)view.buffer);
}
