// Implementation in this file, so internal helpers like tek_crc64 can be tested
#define TEKA_IMPL
#include "teka/teka.h"

// Tests call the API inside assert, keep them active in release builds
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static void test_builder_create_destroy(void) {
    tek_builder* builder = NULL;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(builder != NULL);

    tek_free_builder(builder);
}

static void test_builder_add_int(void) {
    tek_builder* builder = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_int(builder, "value", 123456789) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    assert(buffer != NULL);
    assert(bytes > 0);

    free(buffer);
    tek_free_builder(builder);
}

static void test_builder_add_negative_int(void) {
    tek_builder* builder = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_int(builder, "negative", -987654321) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    free(buffer);
    tek_free_builder(builder);
}

static void test_builder_add_float(void) {
    tek_builder* builder = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_float(builder, "pi", 3.1415926535) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    free(buffer);
    tek_free_builder(builder);
}

static void test_builder_add_binary_copy(void) {
    tek_builder* builder = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;

    uint8_t data[] = {1, 2, 3, 4, 5};

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "bin", sizeof(data), data, tek_access_make_copy) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    free(buffer);
    tek_free_builder(builder);
}

static void test_builder_add_compressed_binary(void) {
    tek_builder* builder = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;

    uint8_t data[1024];

    memset(data, 0xaa, sizeof(data));

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_binary_compressed(builder, "binary", sizeof(data), data, 1) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    free(buffer);
    tek_free_builder(builder);
}

static void test_duplicate_names(void) {
    tek_builder* builder = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;

    assert(tek_create_builder(&builder) == tek_status_ok);

    assert(tek_builder_add_int(builder, "same", 1) == tek_status_ok);
    assert(tek_builder_add_int(builder, "same", 2) == tek_status_ok);

    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_err_duplicate_names);

    tek_free_builder(builder);
}

static void test_viewer_create_invalid_buffer(void) {
    tek_viewer* viewer = NULL;
    tek_viewer_create_info info = {
        .access = tek_access_read_unowned,
        .buffer = NULL,
        .bytes = 0
    };

    assert(tek_create_viewer(&viewer, &info) != tek_status_ok);
}

static void test_roundtrip_int(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;
    int64_t value = 0;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_int(builder, "number", 42) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    tek_viewer_create_info info = {
        .access = tek_access_read_unowned,
        .buffer = buffer,
        .bytes = bytes
    };

    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    assert(tek_viewer_get_as_int(viewer, 0, &value) == tek_status_ok);
    assert(value == 42);

    tek_free_viewer(viewer);
    free(buffer);
    tek_free_builder(builder);
}

static void test_roundtrip_float(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;
    double value = 0;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_float(builder, "number", 1.25) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    tek_viewer_create_info info = {
        .access = tek_access_read_unowned,
        .buffer = buffer,
        .bytes = bytes
    };

    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    assert(tek_viewer_get_as_float(viewer, 0, &value) == tek_status_ok);
    assert(value == 1.25);

    tek_free_viewer(viewer);
    free(buffer);
    tek_free_builder(builder);
}

static void test_viewer_query_entry_count(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;
    uint32_t count = 0;

    assert(tek_create_builder(&builder) == tek_status_ok);

    assert(tek_builder_add_int(builder, "a", 1) == tek_status_ok);
    assert(tek_builder_add_int(builder, "b", 2) == tek_status_ok);
    assert(tek_builder_add_int(builder, "c", 3) == tek_status_ok);

    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    tek_viewer_create_info info = {
        .access = tek_access_read_unowned,
        .buffer = buffer,
        .bytes = bytes
    };

    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    assert(tek_viewer_query_entry_count(viewer, &count) == tek_status_ok);
    assert(count == 3);

    tek_free_viewer(viewer);
    free(buffer);
    tek_free_builder(builder);
}

static void test_viewer_find_existing(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;
    uint32_t entry = 999;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_int(builder, "hello", 1) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    tek_viewer_create_info info = {
        .access = tek_access_read_unowned,
        .buffer = buffer,
        .bytes = bytes
    };

    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    assert(tek_viewer_find(viewer, "hello", &entry) == tek_status_ok);

    tek_free_viewer(viewer);
    free(buffer);
    tek_free_builder(builder);
}

static void test_viewer_find_missing(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;
    uint32_t entry = 0;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_int(builder, "hello", 1) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    tek_viewer_create_info info = {
        .access = tek_access_read_unowned,
        .buffer = buffer,
        .bytes = bytes
    };

    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    assert(tek_viewer_find(viewer, "world", &entry) == tek_status_err_no_entry);

    tek_free_viewer(viewer);
    free(buffer);
    tek_free_builder(builder);
}

static void test_grand_roundtrip(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;

    uint32_t count = 0;
    uint32_t entry = 0;

    int64_t int_value = 0;
    double float_value = 0;
    uint64_t data_bytes = 0;
    const uint8_t* data_ptr = NULL;

    uint8_t binary[4096];
    memset(binary, 0x5a, sizeof(binary));

    assert(tek_create_builder(&builder) == tek_status_ok);

    /* Many integer entries */
    for (int i = 0; i < 100; i++) {
        char name[32];
        snprintf(name, sizeof(name), "int_%d", i);

        assert(tek_builder_add_int(builder, name, i * 1000) == tek_status_ok);
    }

    /* Many float entries */
    for (int i = 0; i < 50; i++) {
        char name[32];
        snprintf(name, sizeof(name), "float_%d", i);

        assert(tek_builder_add_float(builder, name, i * 0.5) == tek_status_ok);
    }

    /* Large binary payload */
    assert(tek_builder_add_binary(
        builder,
        "large_binary",
        sizeof(binary),
        binary,
        tek_access_read_unowned
    ) == tek_status_ok);

    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);
    assert(buffer != NULL);
    assert(bytes > 0);

    tek_viewer_create_info info = {
        .access = tek_access_read_unowned,
        .buffer = buffer,
        .bytes = bytes
    };

    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);

    assert(tek_viewer_query_entry_count(viewer, &count) == tek_status_ok);
    assert(count == 151); /* 100 ints + 50 floats + 1 payload */

    /* Verify integer entry */
    assert(tek_viewer_find(viewer, "int_42", &entry) == tek_status_ok);
    assert(tek_viewer_get_as_int(viewer, entry, &int_value) == tek_status_ok);
    assert(int_value == 42000);

    /* Verify float entry */
    assert(tek_viewer_find(viewer, "float_10", &entry) == tek_status_ok);
    assert(tek_viewer_get_as_float(viewer, entry, &float_value) == tek_status_ok);
    assert(float_value == 5.0);

    /* Verify binary payload */
    assert(tek_viewer_find(viewer, "large_binary", &entry) == tek_status_ok);
    assert(tek_viewer_get_bytes(viewer, entry, &data_bytes, &data_ptr) == tek_status_ok);

    assert(data_bytes == sizeof(binary));
    assert(memcmp(data_ptr, binary, sizeof(binary)) == 0);

    tek_free_viewer(viewer);
    free(buffer);
    tek_free_builder(builder);
}

static void test_viewer_query_name(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;

    uint8_t name_bytes = 0;
    const char* name = NULL;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_int(builder, "hello", 123) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);

    tek_viewer_create_info info = {
        .access = tek_access_read_unowned,
        .buffer = buffer,
        .bytes = bytes
    };

    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    assert(tek_viewer_query_name(viewer, 0, &name_bytes, &name) == tek_status_ok);
    assert(name_bytes == 5);
    assert(memcmp(name, "hello", name_bytes) == 0);

    tek_free_viewer(viewer);
    free(buffer);
    tek_free_builder(builder);
}

static void test_crc64_check_value(void) {
    // Spec: CRC-64/ECMA-182 check value
    assert(tek_crc64(9, (const uint8_t*)"123456789") == 0x6C40DF5F0B497347ull);
}

static void test_empty_file(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;
    uint32_t count = 1;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);
    assert(bytes == 64); // Spec: empty file is 64 bytes

    tek_viewer_create_info info = { .access = tek_access_claim_ownership, .buffer = buffer, .bytes = bytes };
    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    assert(tek_viewer_query_entry_count(viewer, &count) == tek_status_ok);
    assert(count == 0);

    tek_free_viewer(viewer);
    tek_free_builder(builder);
}

static void test_roundtrip_label_and_binary(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;
    uint32_t entry = 0;

    uint8_t label_bytes = 0; const char* label = NULL;
    uint64_t data_bytes = 1; const uint8_t* data = NULL;
    tek_type type;

    uint8_t* owned = (uint8_t*)malloc(3);
    assert(owned);
    owned[0] = 7; owned[1] = 8; owned[2] = 9;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_label(builder, "title", "Hello Teka", tek_access_make_copy) == tek_status_ok);
    assert(tek_builder_add_label(builder, "empty_label", "", tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "owned", 3, owned, tek_access_claim_ownership) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "zero", 0, NULL, tek_access_make_copy) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "", 0, NULL, tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);
    tek_free_builder(builder);

    tek_viewer_create_info info = { .access = tek_access_make_copy, .buffer = buffer, .bytes = bytes };
    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    free(buffer); // Viewer holds its own copy

    assert(tek_viewer_find(viewer, "title", &entry) == tek_status_ok);
    assert(tek_viewer_query_entry_type(viewer, entry, &type) == tek_status_ok && type == tek_type_label);
    assert(tek_viewer_get_as_label(viewer, entry, &label_bytes, &label) == tek_status_ok);
    assert(label_bytes == 10 && memcmp(label, "Hello Teka", 10) == 0);
    assert(tek_viewer_get_as_int(viewer, entry, &(int64_t){0}) == tek_status_err_type_mismatch);

    assert(tek_viewer_find(viewer, "empty_label", &entry) == tek_status_ok);
    assert(tek_viewer_get_as_label(viewer, entry, &label_bytes, &label) == tek_status_ok && label_bytes == 0);

    assert(tek_viewer_find(viewer, "owned", &entry) == tek_status_ok);
    assert(tek_viewer_get_bytes(viewer, entry, &data_bytes, &data) == tek_status_ok);
    assert(data_bytes == 3 && data[0] == 7 && data[2] == 9);

    assert(tek_viewer_find(viewer, "zero", &entry) == tek_status_ok);
    assert(tek_viewer_get_bytes(viewer, entry, &data_bytes, &data) == tek_status_ok && data_bytes == 0);

    assert(tek_viewer_find(viewer, "", &entry) == tek_status_ok && entry == 0); // Empty name sorts first

    tek_free_viewer(viewer);
}

static void test_roundtrip_compressed(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;
    uint32_t entry = 0;
    uint64_t size = 0;

    uint8_t data[5000];
    for (size_t i = 0; i < sizeof(data); ++i) data[i] = (uint8_t)(i * 31u % 7u);
    uint8_t out[5000];

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_binary_compressed(builder, "z", sizeof(data), data, 0) == tek_status_ok);
    assert(tek_builder_add_binary_compressed(builder, "z_empty", 0, NULL, 19) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);
    tek_free_builder(builder);

    tek_viewer_create_info info = { .access = tek_access_claim_ownership, .buffer = buffer, .bytes = bytes };
    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);

    assert(tek_viewer_find(viewer, "z", &entry) == tek_status_ok);
    assert(tek_viewer_get_uncompressed_size(viewer, entry, &size) == tek_status_ok && size == sizeof(data));
    assert(tek_viewer_get_decompress(viewer, entry, size - 1, out) == tek_status_err_buffer_too_small);
    assert(tek_viewer_get_decompress(viewer, entry, sizeof(out), out) == tek_status_ok);
    assert(memcmp(out, data, sizeof(data)) == 0);

    assert(tek_viewer_find(viewer, "z_empty", &entry) == tek_status_ok);
    assert(tek_viewer_get_uncompressed_size(viewer, entry, &size) == tek_status_ok && size == 0);
    assert(tek_viewer_get_decompress(viewer, entry, 0, out) == tek_status_ok);

    tek_free_viewer(viewer);
}

static void test_builder_rejects_bad_input(void) {
    tek_builder* builder = NULL;
    char long_name[300];
    memset(long_name, 'a', sizeof(long_name) - 1); long_name[sizeof(long_name) - 1] = '\0';

    assert(tek_create_builder(NULL) == tek_status_err_null_pointer);
    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_int(builder, long_name, 1) == tek_status_err_name_too_long);
    assert(tek_builder_add_int(builder, "tab\tname", 1) == tek_status_err_invalid_ascii);
    assert(tek_builder_add_int(builder, NULL, 1) == tek_status_err_null_pointer);
    assert(tek_builder_add_label(builder, "l", "bad\n", tek_access_make_copy) == tek_status_err_invalid_ascii);
    assert(tek_builder_add_binary(builder, "b", 4, NULL, tek_access_make_copy) == tek_status_err_null_pointer);
    assert(tek_builder_add_binary(builder, "b", 1, "x", (tek_access)42) == tek_status_err_invalid_argument);

    // Rejected adds leave the builder empty and serializable
    void* buffer = NULL; uint64_t bytes = 0;
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok && bytes == 64);
    free(buffer);
    tek_free_builder(builder);
    tek_free_builder(NULL);
    tek_free_viewer(NULL);
}

static void test_viewer_rejects_corruption(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = (tek_viewer*)&viewer; // Must be reset to NULL on failure
    void* buffer = NULL;
    uint64_t bytes = 0;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_int(builder, "i", -1) == tek_status_ok);
    assert(tek_builder_add_label(builder, "l", "abc", tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "b", 5, "12345", tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);
    tek_free_builder(builder);

    uint8_t* file = (uint8_t*)buffer;
    tek_viewer_create_info info = { .access = tek_access_read_unowned, .buffer = file, .bytes = bytes };

    // Every single byte change must be rejected (checksum, magic or layout)
    for (uint64_t i = 0; i < bytes; ++i) {
        file[i] ^= 0x01;
        tek_status status = tek_create_viewer(&viewer, &info);
        assert(status == tek_status_err_malformed_file || status == tek_status_err_unknown_version);
        assert(viewer == NULL);
        file[i] ^= 0x01;
    }

    // Truncated and extended files are rejected
    for (uint64_t i = 0; i < bytes; ++i) {
        info.bytes = i;
        assert(tek_create_viewer(&viewer, &info) == tek_status_err_malformed_file);
    }

    // Unknown access is rejected before ownership could be taken
    info.bytes  = bytes;
    info.access = (tek_access)42;
    assert(tek_create_viewer(&viewer, &info) == tek_status_err_invalid_argument);

    // Valid again after restoring
    info.access = tek_access_read_unowned;
    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    tek_free_viewer(viewer);
    free(buffer);
}

static void test_serialize_is_deterministic(void) {
    tek_builder* a = NULL; tek_builder* b = NULL;
    void* buf_a = NULL; void* buf_b = NULL;
    uint64_t bytes_a = 0, bytes_b = 0;

    assert(tek_create_builder(&a) == tek_status_ok);
    assert(tek_create_builder(&b) == tek_status_ok);

    // Same entries, different insertion order
    assert(tek_builder_add_int(a, "x", 1) == tek_status_ok);
    assert(tek_builder_add_float(a, "y", 2.5) == tek_status_ok);
    assert(tek_builder_add_label(a, "z", "q", tek_access_read_unowned) == tek_status_ok);

    assert(tek_builder_add_label(b, "z", "q", tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_add_int(b, "x", 1) == tek_status_ok);
    assert(tek_builder_add_float(b, "y", 2.5) == tek_status_ok);

    assert(tek_builder_serialize(a, &buf_a, &bytes_a) == tek_status_ok);
    assert(tek_builder_serialize(b, &buf_b, &bytes_b) == tek_status_ok);
    assert(bytes_a == bytes_b && memcmp(buf_a, buf_b, (size_t)bytes_a) == 0);

    free(buf_a); free(buf_b);
    tek_free_builder(a); tek_free_builder(b);
}

// Spec: metadata checksum of file, needed after the metadata was modified on purpose
static void fix_metadata_checksum(uint8_t* file) {
    uint64_t names_end = 40 + (uint64_t)tek_read_u32(file + 24) * 32 + tek_read_u32(file + 28);
    uint64_t position = 16;
    tek_write_u64(file, &position, tek_crc64(((names_end + 63) & ~63ull) - 24, file + 24));
}

static void test_crc64_matches_byte_by_byte(void) {
    uint8_t data[100];
    for (size_t i = 0; i < sizeof(data); ++i) data[i] = (uint8_t)(i * 167u + 13u);

    // Every length and start alignment, against the algorithm as the spec defines it
    for (uint64_t begin = 0; begin < 8; ++begin) {
        for (uint64_t length = 0; length <= sizeof(data) - begin; ++length) {
            uint64_t crc = 0;
            for (uint64_t i = 0; i < length; ++i) {
                crc ^= (uint64_t)data[begin + i] << 56;
                for (int bit = 0; bit < 8; ++bit) crc = (crc >> 63) ? (crc << 1) ^ 0x42F0E1EBA9EA3693ull : crc << 1;
            }
            assert(tek_crc64(length, data + begin) == crc);
        }
    }
}

static void test_binary_alignment(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;
    uint64_t data_bytes = 0; const uint8_t* data = NULL;

    // Chunks of different types and lengths, so binaries need padding
    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_int(builder, "a", 1) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "b", 1, "x", tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_add_label(builder, "c", "abc", tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "d", 65, (uint8_t[65]){0}, tek_access_make_copy) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "e", 0, NULL, tek_access_make_copy) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);
    tek_free_builder(builder);

    tek_viewer_create_info info = { .access = tek_access_claim_ownership, .buffer = buffer, .bytes = bytes };
    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    for (uint32_t i = 0; i < 5; ++i) {
        tek_type type;
        assert(tek_viewer_query_entry_type(viewer, i, &type) == tek_status_ok);
        assert(tek_viewer_get_bytes(viewer, i, &data_bytes, &data) == tek_status_ok);
        assert((uint64_t)(data - (const uint8_t*)buffer) % (type == tek_type_binary ? 64 : 8) == 0);
    }
    tek_free_viewer(viewer);
}

static void test_skip_chunk_checks(void) {
    tek_builder* builder = NULL;
    tek_viewer* viewer = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0;

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "a", 5, "12345", tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_add_label(builder, "b", "abc", tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "c", 3, "xyz", tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);
    tek_free_builder(builder);

    uint8_t* file = (uint8_t*)buffer;
    uint64_t content_begin = 192;   // align64(40 + 3 * 32 + 6)
    tek_viewer_create_info info = {
        .access = tek_access_read_unowned, .buffer = file, .bytes = bytes, .skip_chunk_checks = 1
    };

    // Every single byte change in metadata is found on creation, and in contents it is found in exactly one entry
    for (uint64_t i = 0; i < bytes; ++i) {
        file[i] ^= 0x01;
        tek_status status = tek_create_viewer(&viewer, &info);
        if (i < content_begin) {
            assert(status == tek_status_err_malformed_file || status == tek_status_err_unknown_version);
            assert(viewer == NULL);
        }
        else {
            assert(status == tek_status_ok);
            int malformed = 0;
            for (uint32_t entry = 0; entry < 3; ++entry) {
                status = tek_viewer_verify_entry(viewer, entry);
                assert(status == tek_status_ok || status == tek_status_err_malformed_file);
                assert(tek_viewer_verify_entry(viewer, entry) == status);   // Cached
                malformed += status != tek_status_ok;
            }
            assert(malformed == 1);
            tek_free_viewer(viewer);
        }
        file[i] ^= 0x01;
    }

    // Result comes from the cache, data is not read again. Modifying the buffer is only allowed here to prove that
    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    assert(tek_viewer_verify_entry(viewer, 0) == tek_status_ok);
    file[content_begin] ^= 0x01;
    assert(tek_viewer_verify_entry(viewer, 0) == tek_status_ok);
    file[content_begin] ^= 0x01;
    assert(tek_viewer_verify_entry(viewer, 3) == tek_status_err_no_entry);
    assert(tek_viewer_verify_entry(NULL, 0) == tek_status_err_null_pointer);
    tek_free_viewer(viewer);

    // Without skipping everything is already verified
    info.skip_chunk_checks = 0;
    assert(tek_create_viewer(&viewer, &info) == tek_status_ok);
    assert(tek_viewer_verify_entry(viewer, 2) == tek_status_ok);
    assert(tek_viewer_verify_entry(viewer, 3) == tek_status_err_no_entry);
    tek_free_viewer(viewer);

    // Repaired metadata checksum does not hide a malformed index
    file[40 + 16] ^= 0x40; fix_metadata_checksum(file);
    info.skip_chunk_checks = 1;
    assert(tek_create_viewer(&viewer, &info) == tek_status_err_malformed_file);
    free(buffer);
}

// ===========================
// Sample files, see tests/samples/README.md

typedef enum sample_result {
    sample_valid,       // Everything succeeds
    sample_metadata,    // Creation fails, even with chunk checks skipped
    sample_chunk,       // Creation fails, or verification of exactly one entry if chunk checks were skipped
    sample_frame,       // Only decompression fails
    sample_version      // Creation fails with tek_status_err_unknown_version
} sample_result;

typedef struct sample {
    const char*   name;
    sample_result result;
} sample;

static const sample SAMPLES[] = {
    { "valid_empty",                        sample_valid    },
    { "valid_all_types",                    sample_valid    },
    { "valid_compressed",                   sample_valid    },
    { "valid_trailing_empty",               sample_valid    },
    { "unsupported_version",                sample_version  },
    { "malformed_01_too_short",             sample_metadata },
    { "malformed_01_sections_do_not_fit",   sample_metadata },
    { "malformed_02_magic",                 sample_metadata },
    { "malformed_03_entries_count",         sample_metadata },
    { "malformed_04_byte_after_end",        sample_metadata },
    { "malformed_05_metadata_checksum",     sample_metadata },
    { "malformed_06_names_padding",         sample_metadata },
    { "malformed_07_name_offset",           sample_metadata },
    { "malformed_08_names_order",           sample_metadata },
    { "malformed_08_names_duplicate",       sample_metadata },
    { "malformed_09_name_character",        sample_metadata },
    { "malformed_10_data_type",             sample_metadata },
    { "malformed_10_int_length",            sample_metadata },
    { "malformed_11_binary_not_aligned",    sample_metadata },
    { "malformed_11_offset_overflow",       sample_metadata },
    { "malformed_12_contents_length",       sample_metadata },
    { "malformed_13_chunk_checksum",        sample_chunk    },
    { "malformed_14_chunk_padding",         sample_chunk    },
    { "malformed_15_label_character",       sample_chunk    },
    { "malformed_16_two_frames",            sample_frame    },
    { "malformed_16_skippable_frame",       sample_frame    },
    { "malformed_16_trailing_byte",         sample_frame    },
    { "malformed_16_size_too_big",          sample_frame    },
    { "malformed_16_size_too_small",        sample_frame    },
    { "malformed_16_window",                sample_frame    },
    { "malformed_16_dictionary",            sample_frame    },
    { "malformed_16_no_frame",              sample_frame    },
    { "malformed_16_cut_frame",             sample_frame    },
};

static uint8_t* load_sample(const char* name, uint64_t* out_bytes) {
    char path[256];
    snprintf(path, sizeof(path), "tests/samples/%s.teka", name);

    FILE* file = fopen(path, "rb");
    assert(file && "Run tests from the repository root");
    assert(fseek(file, 0, SEEK_END) == 0);
    long bytes = ftell(file); assert(bytes > 0);
    rewind(file);

    uint8_t* buffer = (uint8_t*)malloc((size_t)bytes); assert(buffer);
    assert(fread(buffer, 1, (size_t)bytes, file) == (size_t)bytes);
    fclose(file);
    *out_bytes = (uint64_t)bytes; return buffer;
}

static void test_sample(const sample* sample) {
    tek_viewer* viewer = NULL;
    uint64_t bytes = 0;
    uint8_t* buffer = load_sample(sample->name, &bytes);
    tek_viewer_create_info info = { .access = tek_access_read_unowned, .buffer = buffer, .bytes = bytes };

    // Chunk checks on
    tek_status expected = tek_status_ok;
    if (sample->result == sample_metadata || sample->result == sample_chunk) expected = tek_status_err_malformed_file;
    if (sample->result == sample_version)                                    expected = tek_status_err_unknown_version;
    assert(tek_create_viewer(&viewer, &info) == expected);
    tek_free_viewer(viewer);

    // Chunk checks skipped
    if (sample->result == sample_chunk) expected = tek_status_ok;
    info.skip_chunk_checks = 1;
    assert(tek_create_viewer(&viewer, &info) == expected);

    if (viewer) {
        uint32_t count = 0; int malformed_chunks = 0, malformed_frames = 0;
        assert(tek_viewer_query_entry_count(viewer, &count) == tek_status_ok);
        for (uint32_t i = 0; i < count; ++i) {
            malformed_chunks += tek_viewer_verify_entry(viewer, i) != tek_status_ok;

            uint64_t size = 0;
            if (tek_viewer_get_uncompressed_size(viewer, i, &size) != tek_status_ok) continue;
            assert(size < 1 << 20);
            void* out = malloc((size_t)size + 1); assert(out);
            malformed_frames += tek_viewer_get_decompress(viewer, i, size, out) != tek_status_ok;
            free(out);
        }
        assert(malformed_chunks == (sample->result == sample_chunk));
        assert(malformed_frames == (sample->result == sample_frame));
    }
    tek_free_viewer(viewer);
    free(buffer);
}

static void test_samples(void) {
    for (size_t i = 0; i < sizeof(SAMPLES) / sizeof(SAMPLES[0]); ++i) test_sample(&SAMPLES[i]);
}

// The builder must produce the same bytes as the sample
static void test_builder_matches_sample(void) {
    tek_builder* builder = NULL;
    void* buffer = NULL;
    uint64_t bytes = 0, sample_bytes = 0;
    uint8_t binary[100];
    char longest[256], longest_name[256];

    for (size_t i = 0; i < sizeof(binary); ++i) binary[i] = (uint8_t)i;
    memset(longest, '~', 255);      longest[255] = '\0';
    memset(longest_name, 'n', 255); longest_name[255] = '\0';

    assert(tek_create_builder(&builder) == tek_status_ok);
    assert(tek_builder_add_label(builder, longest_name, longest, tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_add_label(builder, "label_empty", "", tek_access_make_copy) == tek_status_ok);
    assert(tek_builder_add_label(builder, "label", "Hello Teka", tek_access_make_copy) == tek_status_ok);
    assert(tek_builder_add_int(builder, "int", 1337) == tek_status_ok);
    assert(tek_builder_add_int(builder, "", -1) == tek_status_ok);
    assert(tek_builder_add_float(builder, "float", 2.5) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "binary_empty", 0, NULL, tek_access_make_copy) == tek_status_ok);
    assert(tek_builder_add_binary(builder, "binary", sizeof(binary), binary, tek_access_read_unowned) == tek_status_ok);
    assert(tek_builder_serialize(builder, &buffer, &bytes) == tek_status_ok);
    tek_free_builder(builder);

    uint8_t* expected = load_sample("valid_all_types", &sample_bytes);
    assert(bytes == sample_bytes && memcmp(buffer, expected, (size_t)bytes) == 0);
    free(expected);
    free(buffer);
}

int main(void) {
    test_builder_create_destroy();
    test_builder_add_int();
    test_builder_add_negative_int();
    test_builder_add_float();
    test_builder_add_binary_copy();
    test_builder_add_compressed_binary();
    test_duplicate_names();

    test_viewer_create_invalid_buffer();

    test_roundtrip_int();
    test_roundtrip_float();
    test_viewer_query_entry_count();
    test_viewer_find_existing();
    test_viewer_find_missing();

    test_grand_roundtrip();
    test_viewer_query_name();

    test_crc64_check_value();
    test_empty_file();
    test_roundtrip_label_and_binary();
    test_roundtrip_compressed();
    test_builder_rejects_bad_input();
    test_viewer_rejects_corruption();
    test_serialize_is_deterministic();

    test_crc64_matches_byte_by_byte();
    test_binary_alignment();
    test_skip_chunk_checks();
    test_samples();
    test_builder_matches_sample();

    printf("All good\n");
    return 0;
}
