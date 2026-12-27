// Add operations: bounds, ownership and no leaks, when any allocation may fail. FIRST and SECOND select the operations
#include <stdlib.h>
#include <string.h>

int nondet_int(void);

// Allocations of teka.h may fail, allocations of the proof do not
static void* fallible_malloc(size_t bytes)                  { return nondet_int() ? NULL : malloc(bytes); }
static void* fallible_calloc(size_t count, size_t bytes)    { return nondet_int() ? NULL : calloc(count, bytes); }
static void* fallible_realloc(void* memory, size_t bytes)   { return nondet_int() ? NULL : realloc(memory, bytes); }

#define malloc  fallible_malloc
#define calloc  fallible_calloc
#define realloc fallible_realloc
#include "proof.h"
#undef malloc
#undef calloc
#undef realloc
#include "zstd_contracts.h"

#define MAX_DATA 4u     // Labels and names have up to 3 characters

enum { add_none, add_int, add_float, add_label, add_binary, add_compressed };

// Copied bytes do not matter here
void* contract_memcpy(void* dst, const void* src, size_t bytes) {
    __CPROVER_assert(bytes == 0 || (__CPROVER_w_ok(dst, bytes) && __CPROVER_r_ok(src, bytes)), "memcpy in bounds");
    return dst;
}

void* contract_memset(void* dst, int value, size_t bytes) {
    __CPROVER_assert(value == 0 && bytes == sizeof(tek_builder_entry) && __CPROVER_w_ok(dst, bytes), "memset clears one entry");
    *(tek_builder_entry*)dst = (tek_builder_entry){0};
    return dst;
}

// Returns memory the proof still owns, NULL if the builder claimed it
static char* add_entry(tek_builder* builder, int operation) {
    char name[MAX_DATA]; name[MAX_DATA - 1] = '\0';     // Not initialised, so any
    char* data = malloc(MAX_DATA); data[MAX_DATA - 1] = '\0';
    uint64_t bytes = nondet_u64(); __CPROVER_assume(bytes <= MAX_DATA);
    tek_access access = (tek_access)nondet_u32();

    const uint32_t count = builder->entries_count;
    tek_status status = tek_status_ok; int takes_access = 0;
    switch (operation) {
    case add_int:           status = tek_builder_add_int(builder, name, nondet_i64());                              break;
    case add_float:         status = tek_builder_add_float(builder, name, nondet_double());                         break;
    case add_label:         status = tek_builder_add_label(builder, name, data, access);            takes_access = 1; break;
    case add_binary:        status = tek_builder_add_binary(builder, name, bytes, data, access);    takes_access = 1; break;
    case add_compressed:    status = tek_builder_add_binary_compressed(builder, name, bytes, data, nondet_int());   break;
    }
    __CPROVER_assert(builder->entries_count == count + (status == tek_status_ok), "entry is added only on success");
    if (takes_access && !tek_is_valid_access(access)) __CPROVER_assert(status != tek_status_ok, "unknown access is rejected");

    int is_claimed = takes_access && status == tek_status_ok && access == tek_access_claim_ownership;
    return is_claimed ? NULL : data;
}

int main(void) {
    // Any builder with enough room, growth is proved in builder_reserve.c
    const uint32_t operations = SECOND == add_none ? 1 : 2;
    tek_builder* builder = malloc(sizeof(tek_builder));
    builder->entries          = malloc(operations * sizeof(tek_builder_entry));
    builder->entries_count    = 0;
    builder->entries_capacity = operations;

    char* first  = add_entry(builder, FIRST);
    char* second = SECOND == add_none ? NULL : add_entry(builder, SECOND);
    REACHABLE(builder->entries_count == operations);

    // Wrong ownership is a double free or a leak
    tek_free_builder(builder);
    free(first); free(second);
}
