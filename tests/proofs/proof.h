/*
----------------------------------------------------------------
Contents:
Shared part of the proofs: the spec rules as macros, an arbitrary viewer, and contracts of functions proved separately.
Includes the implementation of teka.h, so every proof is a single translation unit.

----------------------------------------------------------------
Code info:
- contract_ prefix: contract_x replaces calls to x, as listed in run.sh
- g_ prefix: proof state, never seen by teka.h
- CBMC >= 6 dependant

----------------------------------------------------------------
Usage:
- include in a proof, state properties with __CPROVER_assert
- end the proof with REACHABLE, run.sh requires exactly this check to fail

----------------------------------------------------------------
Notes:
- nondet_ functions return any value of their type, so whatever is proved holds for all of them
- g_index is any entry index and is never constrained, so whatever is proved for g_entry holds for every entry of the file
- A contract asserts what its function requires, and returns anything the function may return
- Proofs using loop contracts must call free, as the instrumentation needs its body. It also makes static variables any,
    so state must be cleared explicitly
*/

#ifndef TEKA_PROOF_H
#define TEKA_PROOF_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// ===========================
// Any values

int         nondet_int(void);
uint8_t     nondet_u8(void);
uint32_t    nondet_u32(void);
uint64_t    nondet_u64(void);
int64_t     nondet_i64(void);
double      nondet_double(void);
size_t      nondet_size(void);

// Bigger objects do not fit the CBMC pointer model
#define MAX_BYTES (1ull << 46)

// Fails if the condition can be true at this point. It must fail, otherwise the assumptions contradict and prove nothing
#define REACHABLE(condition) __CPROVER_assert(!(condition), "REACHABLE")

// Checks n bytes may be read. Pointer to 0 bytes may be anything
#define IS_READABLE(p, n) ((n) == 0 || __CPROVER_r_ok(p, n))

// ===========================
// Spec rules, for tek_viewer* v and tek_view_entry e

#define ALIGN_UP(x, a)  (((x) + ((a) - 1)) & ~((a) - 1))
#define ALIGN_OF(type)  ((type) == 3 ? 64ull : 8ull)
#define DATA_END(e)     ((e).data_offset + (e).data_bytes)
#define NAME_LENGTH(v, e) ((uint64_t)((const uint8_t*)(v)->buffer)[(v)->names_begin + (e).name_offset])
#define NAME_END(v, e)  ((uint64_t)(e).name_offset + 1 + NAME_LENGTH(v, e))
#define NAME(v, e)      ((const uint8_t*)(v)->buffer + (v)->names_begin + (e).name_offset + 1)

// Malformed Files 7, 10, 11: the entry alone
#define ENTRY_IS_VALID(v, e) (                                                              \
    (e).name_offset < (v)->names_bytes && NAME_END(v, e) <= (v)->names_bytes                \
    && (e).type <= 4                                                                        \
    && ((e).type > 1  || (e).data_bytes == 8)                                               \
    && ((e).type != 2 || (e).data_bytes <= 255)                                             \
    && ((e).type != 4 || (e).data_bytes >= 8)                                               \
    && (e).data_offset <= (v)->content_bytes                                                \
    && (e).data_bytes  <= (v)->content_bytes - (e).data_offset                              \
    && ((e).data_offset & (ALIGN_OF((e).type) - 1)) == 0                                    \
)

// Malformed Files 7, 11: position of an entry follows from the previous one
#define NEXT_IS_CANONICAL(v, e, next) (                                                     \
    (next).name_offset == NAME_END(v, e)                                                    \
    && (next).data_offset == ALIGN_UP(DATA_END(e), ALIGN_OF((next).type))                   \
)

// Malformed Files 1, 3, 4: sections described by the header
#define HEADER_IS_VALID(v) (                                                                \
    (v)->bytes >= 64 && (v)->entries <= 16777215                                            \
    && (v)->index_begin   == 40                                                             \
    && (v)->names_begin   == 40 + (uint64_t)(v)->entries * 32                               \
    && (v)->content_begin == ALIGN_UP((v)->names_begin + (v)->names_bytes, 64ull)           \
    && (v)->content_begin <= (v)->bytes                                                     \
    && (v)->content_bytes == (v)->bytes - (v)->content_begin                                \
)

// ===========================
// Proof state

uint32_t    g_index;            // Any entry index
uint64_t    g_byte;             // Any byte index
int         g_name_is_ascii;    // Characters of g_entry name were checked and accepted
int         g_names_increase;   // Names of g_entry and g_next were compared, and g_entry comes first

// Binary search
uint32_t    g_position;         // Index of the searched name, or the index it would be inserted at
uint32_t    g_probe;            // Entry the search looks at
int         g_is_present;       // The searched name exists

// Last call of a checking function: its arguments and result. NULL data if there was none
typedef struct call {
    const uint8_t* data;
    uint64_t       bytes;
    uint64_t       result;
} call;

call g_crc, g_zero, g_ascii;

// ===========================
// Tested code

#define TEKA_IMPL
#include "teka/teka.h"

// Index entries g_index and g_index + 1 of any file
tek_view_entry g_entry, g_next;

const tek_viewer* g_view;

// ===========================
// Contracts of helpers, proved in helpers.c, helper_loops.c and name_order.c

uint32_t contract_tek_read_u32(const void* p) {
    __CPROVER_assert(__CPROVER_r_ok(p, 4), "read_u32 in bounds");
    return nondet_u32();
}

uint64_t contract_tek_read_u64(const void* p) {
    __CPROVER_assert(__CPROVER_r_ok(p, 8), "read_u64 in bounds");
    return nondet_u64();
}

int64_t contract_tek_read_i64(const void* p) {
    __CPROVER_assert(__CPROVER_r_ok(p, 8), "read_i64 in bounds");
    return nondet_i64();
}

double contract_tek_read_double(const void* p) {
    __CPROVER_assert(__CPROVER_r_ok(p, 8), "read_double in bounds");
    return nondet_double();
}

uint64_t contract_tek_crc64(uint64_t length, const uint8_t* data) {
    __CPROVER_assert(IS_READABLE(data, length), "crc64 in bounds");
    g_crc = (call){ data, length, nondet_u64() };
    return g_crc.result;
}

int contract_tek_is_zero(const uint8_t* s, uint64_t length) {
    __CPROVER_assert(IS_READABLE(s, length), "is_zero in bounds");
    g_zero = (call){ s, length, nondet_int() != 0 };
    return (int)g_zero.result;
}

int contract_tek_is_valid_ascii(const uint8_t* s, uint64_t length) {
    __CPROVER_assert(IS_READABLE(s, length), "is_valid_ascii in bounds");
    int result = nondet_int() != 0;

    if (g_entry.name_offset < g_view->names_bytes && s == NAME(g_view, g_entry) && length == NAME_LENGTH(g_view, g_entry)) {
        g_name_is_ascii = result;
    }
    g_ascii = (call){ s, length, (uint64_t)result };
    return result;
}

int contract_tek_name_comp(uint8_t a_length, const uint8_t* a, uint8_t b_length, const uint8_t* b) {
    __CPROVER_assert(IS_READABLE(a, a_length) && IS_READABLE(b, b_length), "name_comp in bounds");
    int result = nondet_int();

    if (g_entry.name_offset < g_view->names_bytes && g_next.name_offset < g_view->names_bytes
        && a == NAME(g_view, g_entry) && a_length == NAME_LENGTH(g_view, g_entry)
        && b == NAME(g_view, g_next)  && b_length == NAME_LENGTH(g_view, g_next)) {
        g_names_increase = result < 0;
    }
    return result;
}

// ===========================
// Any viewer

tek_view_entry nondet_entry(void);

// The buffer is never modified, so an entry is a function of its index
tek_view_entry contract_tek_view_read_index(const tek_viewer* view, uint32_t entry) {
    __CPROVER_assert(entry < view->entries, "index entry exists");
    if (entry == g_index)     return g_entry;
    if (entry == g_index + 1) return g_next;
    return nondet_entry();
}

// Any file up to MAX_BYTES, only the header was validated. Proved to be what tek_create_viewer ensures in viewer_create.c
static void make_any_view(tek_viewer* view) {
    memset(view, 0, sizeof(*view));
    view->bytes         = nondet_u64();
    view->entries       = nondet_u32();
    view->names_bytes   = nondet_u32();
    view->index_begin   = nondet_u64();
    view->names_begin   = nondet_u64();
    view->content_begin = nondet_u64();
    view->content_bytes = nondet_u64();
    __CPROVER_assume(view->bytes < MAX_BYTES && HEADER_IS_VALID(view));

    view->buffer = malloc(view->bytes);
    __CPROVER_assume(view->buffer);

    g_index = nondet_u32();
    __CPROVER_assume(g_index < TEK_MAX_ENTRIES);
    g_entry = nondet_entry();
    g_next  = nondet_entry();
    g_view  = view;
    g_crc   = g_zero = g_ascii = (call){0};
}

#endif // TEKA_PROOF_H
