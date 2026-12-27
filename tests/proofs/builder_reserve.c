// tek_reserve_entry makes room for an entry without overflow, for any count and capacity
#include "proof.h"

size_t g_reallocated;

// Memory is not accessed by the tested function, so any address will do
void* contract_realloc(void* memory, size_t bytes) {
    (void)memory;
    g_reallocated = bytes;
    return nondet_int() ? (void*)TEK_ALIGN : NULL;
}

int main(void) {
    tek_builder builder; builder.entries = NULL;
    builder.entries_count    = nondet_u32();
    builder.entries_capacity = nondet_u32();
    __CPROVER_assume(builder.entries_count <= builder.entries_capacity && builder.entries_capacity <= TEK_MAX_ENTRIES);
    const uint32_t count = builder.entries_count, capacity = builder.entries_capacity;

    tek_status status = tek_reserve_entry(&builder);
    __CPROVER_assert(builder.entries_count == count, "count is not changed");
    if (status != tek_status_ok) {
        __CPROVER_assert(builder.entries_capacity == capacity, "capacity is not changed on failure");
        __CPROVER_assert((status == tek_status_err_too_many_entries) == (count == TEK_MAX_ENTRIES), "limit is reported exactly");
        return 0;
    }
    __CPROVER_assert(count < builder.entries_capacity && builder.entries_capacity <= TEK_MAX_ENTRIES, "there is room for an entry");
    __CPROVER_assert(builder.entries_capacity == capacity
        || g_reallocated == (size_t)builder.entries_capacity * sizeof(tek_builder_entry), "allocation matches the capacity");
    REACHABLE(builder.entries_capacity == TEK_MAX_ENTRIES && capacity < TEK_MAX_ENTRIES);
}
