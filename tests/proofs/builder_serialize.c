// tek_builder_serialize writes inside of the file and gives its exact size.
// Up to MAX_ENTRIES entries, with names of any length and data shorter than 2^DATA_BITS bytes
#include "proof.h"

uint8_t*  g_file;           // Allocated file
uint64_t  g_file_bytes;
uint64_t  g_written_end;    // End (exclusive) of the furthest write

void* contract_calloc(size_t count, size_t bytes) {
    if (nondet_int() || bytes >= MAX_BYTES) return NULL;
    __CPROVER_assert(count == 1, "one file is allocated");
    g_file = malloc(bytes); __CPROVER_assume(g_file);
    g_file_bytes = bytes; return g_file;
}

// Entries are any, so they are also any entries after sorting
void contract_qsort(void* base, size_t count, size_t bytes, int (*compare)(const void*, const void*)) {
    (void)compare;
    __CPROVER_assert(bytes == sizeof(tek_builder_entry) && __CPROVER_w_ok(base, count * bytes), "qsort in bounds");
}

int contract_memcmp(const void* a, const void* b, size_t bytes) {
    __CPROVER_assert(IS_READABLE(a, bytes) && IS_READABLE(b, bytes), "memcmp in bounds");
    return nondet_int();
}

static void write(uint8_t* dst, uint64_t* position, uint64_t bytes) {
    __CPROVER_assert(dst == g_file && tek_range_fits(g_file_bytes, *position, bytes), "write is inside of the file");
    *position += bytes;
    if (*position > g_written_end) g_written_end = *position;
}

void contract_tek_write_u32(uint8_t* dst, uint64_t* position, uint32_t value)    { (void)value; write(dst, position, 4); }
void contract_tek_write_u64(uint8_t* dst, uint64_t* position, uint64_t value)    { (void)value; write(dst, position, 8); }
void contract_tek_write_i64(uint8_t* dst, uint64_t* position, int64_t value)     { (void)value; write(dst, position, 8); }
void contract_tek_write_double(uint8_t* dst, uint64_t* position, double value)   { (void)value; write(dst, position, 8); }

void contract_tek_write_bytes(uint8_t* dst, uint64_t* position, const void* src, uint64_t bytes) {
    __CPROVER_assert(IS_READABLE(src, bytes), "written data is readable");
    write(dst, position, bytes);
}

tek_builder_entry nondet_builder_entry(void);

int main(void) {
    static tek_builder_entry entries[MAX_ENTRIES];
    tek_builder builder = { .entries_count = nondet_u32(), .entries_capacity = MAX_ENTRIES, .entries = entries };
    __CPROVER_assume(builder.entries_count <= MAX_ENTRIES);

    for (uint32_t i = 0; i < MAX_ENTRIES; ++i) {
        entries[i] = nondet_builder_entry();
        __CPROVER_assume((uint32_t)entries[i].type <= TEK_LAST_TYPE);
        if (tek_is_fixed_size_type(entries[i].type)) continue;

        uint64_t bytes = nondet_u64(); __CPROVER_assume(bytes < (1ull << DATA_BITS));
        void* data = malloc(bytes); __CPROVER_assume(data);
        entries[i].value.as_bytes.length = bytes;
        entries[i].value.as_bytes.begin  = data;
    }

    void* file; uint64_t bytes;
    tek_status status = tek_builder_serialize(&builder, &file, &bytes);
    if (status != tek_status_ok) {
        __CPROVER_assert(status == tek_status_err_duplicate_names || status == tek_status_err_allocation_failure, "status is documented");
        __CPROVER_assert(file == NULL && bytes == 0, "NULL on failure");
        return 0;
    }
    __CPROVER_assert(file == g_file && bytes == g_file_bytes, "the allocated file is returned");
    if (builder.entries_count == 0) __CPROVER_assert(bytes == 64, "empty file has 64 bytes");
    else                            __CPROVER_assert(bytes == g_written_end, "file ends with the last chunk");
    REACHABLE(builder.entries_count == MAX_ENTRIES);
}
