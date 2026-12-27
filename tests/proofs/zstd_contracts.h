/*
----------------------------------------------------------------
Contents:
Stand-ins for zstd functions used by teka.h. Zstd is not proved: they return anything its documentation allows,
and check that the buffers given to them are valid.
*/

#ifndef TEKA_ZSTD_CONTRACTS_H
#define TEKA_ZSTD_CONTRACTS_H

#define ZSTD_FRAME_PREFIX 5u    // Magic and frame header descriptor
#define ZSTD_BLOCK_HEADER 3u

// Zstd error codes are the biggest values of size_t
unsigned ZSTD_isError(size_t code) {
    return code > (size_t)-ZSTD_error_maxCode;
}

ZSTD_ErrorCode ZSTD_getErrorCode(size_t code) {
    return ZSTD_isError(code) ? (ZSTD_ErrorCode)(~code + 1u) : ZSTD_error_no_error;
}

// Success means that src begins with a complete frame, so with its header and at least one block header
size_t ZSTD_findFrameCompressedSize(const void* src, size_t bytes) {
    __CPROVER_assert(__CPROVER_r_ok(src, bytes), "findFrameCompressedSize source is readable");
    size_t result = nondet_size();
    if (ZSTD_isError(result)) return result;

    __CPROVER_assume(bytes >= ZSTD_FRAME_PREFIX);
    size_t window_bytes = (((const uint8_t*)src)[4] >> 5) & 1 ? 0 : 1;  // Single segment frames have no window descriptor
    __CPROVER_assume(result <= bytes && result >= ZSTD_FRAME_PREFIX + window_bytes + ZSTD_BLOCK_HEADER);
    return result;
}

unsigned ZSTD_getDictID_fromFrame(const void* src, size_t bytes) {
    __CPROVER_assert(__CPROVER_r_ok(src, bytes), "getDictID source is readable");
    return nondet_u32();
}

unsigned long long ZSTD_getFrameContentSize(const void* src, size_t bytes) {
    __CPROVER_assert(__CPROVER_r_ok(src, bytes), "getFrameContentSize source is readable");
    return nondet_u64();
}

size_t ZSTD_decompress(void* dst, size_t capacity, const void* src, size_t bytes) {
    __CPROVER_assert(capacity == 0 || __CPROVER_w_ok(dst, capacity), "decompress destination is writable");
    __CPROVER_assert(__CPROVER_r_ok(src, bytes), "decompress source is readable");
    size_t result = nondet_size();
    __CPROVER_assume(ZSTD_isError(result) || result <= capacity);
    return result;
}

// Bound is limited only to keep the proof small, it is never related to the input size
size_t ZSTD_compressBound(size_t bytes) {
    (void)bytes;
    size_t result = nondet_size();
    __CPROVER_assume(ZSTD_isError(result) || result < 4096);
    return result;
}

size_t ZSTD_compress(void* dst, size_t capacity, const void* src, size_t bytes, int level) {
    (void)level;
    __CPROVER_assert(__CPROVER_w_ok(dst, capacity), "compress destination is writable");
    __CPROVER_assert(IS_READABLE(src, bytes), "compress source is readable");
    size_t result = nondet_size();
    __CPROVER_assume(ZSTD_isError(result) || result <= capacity);
    return result;
}

#endif // TEKA_ZSTD_CONTRACTS_H
