/*
----------------------------------------------------------------
Contents:
This file provides a builder and zero-copy viewer API for the Teka V0 format.

----------------------------------------------------------------
Code info:
- tek prefix
- TEKA_IMPL macro to build
- libzstd >= 1.5.5 dependant
- C11 or newer, C++ is not supported

----------------------------------------------------------------
Usage:
- tek_viewer:
    - create viewer over existing teka file - you can use mmaped file memory for zero copy read
    - query entries types, read entries values
    - optionally skip chunk checks on creation, and verify only entries you need with tek_viewer_verify_entry
    - free view
- tek_builder:
    - build document by adding entries (ensure each have unique name, see notes)
    - serialize document, and save to file
    - free builder

----------------------------------------------------------------
Thread safety:
- tek_viewer is safe for concurrent access after creation (the verification cache is atomic)
- tek_builder is NOT thread-safe while being modified

----------------------------------------------------------------
Notes:
- This api uses null-terminated strings for convenience (teka files use explicit lengths)
- When reading compressed files from unknown sources, it is caller responsibility
    to put a sane limit on uncompressed buffer allocation size
- If access is tek_access_claim_ownership, ownership is only claimed if operation succeeded (returned tek_status_ok)
- tek_builder does not detect duplicate names on add operations, the tek_status_err_duplicate_names error can only be returned
    by tek_builder_serialize. This allows easier implementation and O(1) insertions. Upon adding duplicate name builder becomes unserializable
- tek_create_viewer by default fully validates the file (checksums, layout, padding, names, labels) before returning, so it
    reads the whole buffer once. Files that are not in the canonical form the spec describes are rejected as malformed.
    Compressed frames are only checked when decompressed
- With skip_chunk_checks only metadata is read and validated on creation. Reads are still always in bounds, but content of an
    entry is untrusted until tek_viewer_verify_entry returns tek_status_ok for it. Reads do not verify entries on their own
- Checksums detect accidental damage, not tampering
- Binary data is aligned to 64 bytes from the file beginning, so it is aligned in memory only if the buffer is.
    Memory mapped files are, memory from malloc (including tek_access_make_copy and tek_builder_serialize) may be not
- The buffer given to a viewer must stay valid and must not be modified while the viewer exists
- Memory given to the builder with tek_access_read_unowned must stay valid and unmodified until tek_builder_serialize returns
- On failure, output parameters of create / serialize functions are set to NULL (and 0 for sizes)
*/

#ifndef TEKA_H
#define TEKA_H

#if !defined(__STDC_VERSION__) || __STDC_VERSION__ < 201112L
#error "Teka requires C11 or newer C compiler"
#endif

// ===========================
// Dependency

#include <stdint.h>
#include <string.h>

// ===========================
// Data Types

typedef enum tek_type {
    tek_type_int                = 0,
    tek_type_float              = 1,
    tek_type_label              = 2,
    tek_type_binary             = 3,
    tek_type_binary_compressed  = 4
} tek_type;

// ===========================
// Status Codes

typedef enum tek_status {
    tek_status_ok = 0,                  // API:     Operation succeeded
    tek_status_err_null_pointer,        // API:     Required pointer argument was NULL
    tek_status_err_name_too_long,       // API:     Given name or label is longer than 255 characters
    tek_status_err_invalid_ascii,       // API:     Given name or label has characters outside ASCII range [32-126]
    tek_status_err_invalid_argument,    // API:     Argument out of range, e.g. not a tek_access value or input too big for zstd
    tek_status_err_allocation_failure,  // API:     Failed to memory allocate (or the result would not be representable)

    tek_status_err_no_entry,            // Viewer:  Entry of name was not found or index does not exist
    tek_status_err_malformed_file,      // Viewer:  File is malformed
    tek_status_err_unknown_version,     // Viewer:  Viewed file has version != 0
    tek_status_err_type_mismatch,       // Viewer:  Bad get operation, entry is not of this type
    tek_status_err_buffer_too_small,    // Viewer:  Buffer is too small to hold decompressed data

    tek_status_err_duplicate_names,     // Builder: Two entries with same name were added
    tek_status_err_too_many_entries,    // Builder: Exceeded maximum entries count
} tek_status;

// ===========================
// Memory access

typedef enum tek_access {
    tek_access_make_copy,               // Given memory is copied, and the copy is freed with the object
    tek_access_read_unowned,            // Given memory is read but is not freed with the object
    tek_access_claim_ownership,         // Given memory is claimed by API, and freed with the object using stdlib free
} tek_access;

// ===========================
// Viewer

typedef struct tek_viewer_create_info {
    tek_access  access;             // Buffer access profile
    const void* buffer;             // File data buffer
    uint64_t    bytes;              // File data bytes
    int         skip_chunk_checks;  // If not 0, only metadata is validated on creation, see notes
} tek_viewer_create_info;

typedef struct tek_viewer tek_viewer;

// Validates the file and creates a viewer over it. With tek_access_read_unowned the buffer must outlive the viewer
tek_status tek_create_viewer(tek_viewer** target, const tek_viewer_create_info* info);

// Frees the viewer, and the buffer unless it was tek_access_read_unowned. null-able
void tek_free_viewer(tek_viewer*);

// Checks entry's chunk: checksum, padding before it and label characters. Compressed data is not decompressed
// The result is cached, so only the first call for an entry reads its data. If viewer was created without
// skip_chunk_checks all entries are already verified. tek_status_err_malformed_file applies to this entry only
tek_status tek_viewer_verify_entry(tek_viewer*, uint32_t entry);

// ===========================
// Viewer Queries

// Queries entries count
tek_status tek_viewer_query_entry_count(
    tek_viewer*, uint32_t* count
);

// Queries entry type at index
tek_status tek_viewer_query_entry_type(
    tek_viewer*, uint32_t entry, tek_type* out_type
);

// Queries entry at index name
// Returns pointer to in-file name, zero-copy
// Name is not null-terminated!
tek_status tek_viewer_query_name(
    tek_viewer*, uint32_t entry, uint8_t* out_bytes, const char** out_name
);

// Binary search entry by name
tek_status tek_viewer_find(
    tek_viewer*, const char* name, uint32_t* out
);

// ===========================
// Viewer Gets
// Pick version based on entry type

// Get for Int type
tek_status tek_viewer_get_as_int(
    tek_viewer*, uint32_t entry, int64_t* out
);

// Get for Float type
tek_status tek_viewer_get_as_float(
    tek_viewer*, uint32_t entry, double* out
);

// Get for Label type
// Zero-copy: hands back a pointer into the original buffer
tek_status tek_viewer_get_as_label(
    tek_viewer*, uint32_t entry, uint8_t* out_bytes, const char** out_label
);

// Generic get function for all types
// Zero-copy: hands back a pointer into the original buffer
tek_status tek_viewer_get_bytes(
    tek_viewer*, uint32_t entry, uint64_t* out_bytes, const uint8_t** out_data
);

// Uncompressed size get for compressed data types
// See note on limiting uncompressed size
tek_status tek_viewer_get_uncompressed_size(
    tek_viewer*, uint32_t entry, uint64_t* out_bytes
);

// Decompression function for compressed data types
// out_buf must not be NULL (even if the uncompressed size is 0). At most the stored uncompressed size is written
// to out_buf. The data must be exactly one standard zstd frame without a dictionary, and with window not bigger
// than 2^27 bytes, any other content is tek_status_err_malformed_file. Zstd allocates memory for its context, if that
// fails the result is tek_status_err_allocation_failure
tek_status tek_viewer_get_decompress(
    tek_viewer*, uint32_t entry, uint64_t out_buf_size, void* out_buf
);

// ===========================
// Builder

typedef struct tek_builder tek_builder;

// Creates an empty builder
tek_status tek_create_builder(tek_builder** target);

// Frees the builder and all memory it owns. null-able
void tek_free_builder(tek_builder*);

// ===========================
// Builder add operations
// Names in following function calls are copied right-away

// Adds an int64 entry
tek_status tek_builder_add_int(
    tek_builder*, const char* name, int64_t value
);

// Adds a float64 entry, bit-copied (NaN preserved)
tek_status tek_builder_add_float(
    tek_builder*, const char* name, double value
);

// Adds a label entry; value must be ASCII [32-126] and at most 255 characters
tek_status tek_builder_add_label(
    tek_builder*, const char* name, const char* value, tek_access access
);

// Adds a binary entry; data may be NULL only if bytes is 0
tek_status tek_builder_add_binary(
    tek_builder*, const char* name, uint64_t bytes, const void* data, tek_access access
);

// Compresses data right-away and adds it as a compressed entry; data is not referenced after return
// Level = zstd compression level; pass <= 0 for sane default
tek_status tek_builder_add_binary_compressed(
    tek_builder*, const char* name, uint64_t bytes, const void* data, int level
);

// ===========================
// Builder Serialization

// Serializes to a new buffer
// caller must free(*out_buffer) if status was tek_status_ok
tek_status tek_builder_serialize(
    tek_builder*, void** out_buffer, uint64_t* out_bytes
);

// ===========================
// Little endian reads and writes helpers
// The write helpers do no bounds checking

static inline uint32_t tek_read_u32(const void* p) {
    const uint8_t* b = (const uint8_t*)p;
    return  (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
 
static inline uint64_t tek_read_u64(const void* p) {
    const uint8_t* b = (const uint8_t*)p; uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = (v << 8) | (uint64_t)b[i];
    return v;
}

static inline int64_t tek_read_i64(const void* p) {
    const uint8_t* b = (const uint8_t*)p; uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = (v << 8) | (uint64_t)b[i];
    return (int64_t)v;
}

static inline double tek_read_double(const void* p) {
    const uint8_t* b = (const uint8_t*)p; uint64_t bits = 0;
    for (int i = 7; i >= 0; i--) bits = (bits << 8) | (uint64_t)b[i];
    double value; memcpy(&value, &bits, sizeof(value));
    return value;
}

static inline void tek_write_u32(uint8_t* dst, uint64_t* pos, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) { dst[*pos + i] = (uint8_t)(value >> (8 * i)); }
    *pos += 4;
}

static inline void tek_write_u64(uint8_t* dst, uint64_t* pos, uint64_t value) {
    for (unsigned i = 0; i < 8; ++i) { dst[*pos + i] = (uint8_t)(value >> (8 * i)); }
    *pos += 8;
}

static inline void tek_write_i64(uint8_t* result, uint64_t* position, int64_t value) {
    uint64_t bits; memcpy(&bits, &value, sizeof(bits));
    tek_write_u64(result, position, bits);
}

static inline void tek_write_double(uint8_t* result, uint64_t* position, double value) {
    uint64_t bits; memcpy(&bits, &value, sizeof(bits));
    tek_write_u64(result, position, bits);
}

static inline void tek_write_bytes(uint8_t* result, uint64_t* position, const void* src, uint64_t size) {
    if (size) memcpy(result + *position, src, (size_t)size);
    *position += size;
}

#endif // TEKA_H

#ifdef TEKA_IMPL

// ===========================
// Dependency

#include <stdatomic.h>
#include <stdlib.h>
#include <zstd.h>
#include <zstd_errors.h>

// ===========================
// Asserts

#include <float.h>

#if DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error "Requires IEEE-754 binary64 double"
#endif

// Teka requires a 64 bit machine, file sizes and offsets are cast to size_t
_Static_assert(sizeof(void*)  == 8, "Teka requires 64 bit pointers");
_Static_assert(sizeof(size_t) == 8, "Teka requires 64 bit size_t");
_Static_assert(sizeof(double) == 8, "Teka requires 64 bit double");

#if ZSTD_VERSION_NUMBER < 10505
#error "Teka V0 requires zstd 1.5.5 or greater"
#endif

// ===========================
// Constants

#define TEK_HEADER_BYTES    40u
#define TEK_ENTRY_BYTES     32u
#define TEK_CHECKED_BEGIN   24u             // Metadata checksum covers [TEK_CHECKED_BEGIN, content begin)
#define TEK_ALIGN           8u              // Alignment of chunks other than binary
#define TEK_BINARY_ALIGN    64u             // Alignment of binary chunks and of the content section
#define TEK_MAX_ENTRIES     16777215u
#define TEK_MAX_STRING      255
#define TEK_LAST_TYPE       ((uint32_t)tek_type_binary_compressed)
#define TEK_ZSTD_MAGIC      0xFD2FB528u     // Magic number of a standard (non-skippable, non-legacy) zstd frame
#define TEK_ZSTD_MAX_WINDOW 134217728ull    // Spec: max window size of a zstd frame

static const uint8_t TEK_MAGIC_VALUE[8] = {
    'T','E','K','A', 0, 0, 0, 0
};

// ===========================
// Checksum

// [0] is the byte by byte table, [n] is the contribution of a byte followed by n more bytes
static const uint64_t TEK_CRC64_TABLE[8][256] = {
    {
        0x0000000000000000ull, 0x42f0e1eba9ea3693ull, 0x85e1c3d753d46d26ull, 0xc711223cfa3e5bb5ull,
        0x493366450e42ecdfull, 0x0bc387aea7a8da4cull, 0xccd2a5925d9681f9ull, 0x8e224479f47cb76aull,
        0x9266cc8a1c85d9beull, 0xd0962d61b56fef2dull, 0x17870f5d4f51b498ull, 0x5577eeb6e6bb820bull,
        0xdb55aacf12c73561ull, 0x99a54b24bb2d03f2ull, 0x5eb4691841135847ull, 0x1c4488f3e8f96ed4ull,
        0x663d78ff90e185efull, 0x24cd9914390bb37cull, 0xe3dcbb28c335e8c9ull, 0xa12c5ac36adfde5aull,
        0x2f0e1eba9ea36930ull, 0x6dfeff5137495fa3ull, 0xaaefdd6dcd770416ull, 0xe81f3c86649d3285ull,
        0xf45bb4758c645c51ull, 0xb6ab559e258e6ac2ull, 0x71ba77a2dfb03177ull, 0x334a9649765a07e4ull,
        0xbd68d2308226b08eull, 0xff9833db2bcc861dull, 0x388911e7d1f2dda8ull, 0x7a79f00c7818eb3bull,
        0xcc7af1ff21c30bdeull, 0x8e8a101488293d4dull, 0x499b3228721766f8ull, 0x0b6bd3c3dbfd506bull,
        0x854997ba2f81e701ull, 0xc7b97651866bd192ull, 0x00a8546d7c558a27ull, 0x4258b586d5bfbcb4ull,
        0x5e1c3d753d46d260ull, 0x1cecdc9e94ace4f3ull, 0xdbfdfea26e92bf46ull, 0x990d1f49c77889d5ull,
        0x172f5b3033043ebfull, 0x55dfbadb9aee082cull, 0x92ce98e760d05399ull, 0xd03e790cc93a650aull,
        0xaa478900b1228e31ull, 0xe8b768eb18c8b8a2ull, 0x2fa64ad7e2f6e317ull, 0x6d56ab3c4b1cd584ull,
        0xe374ef45bf6062eeull, 0xa1840eae168a547dull, 0x66952c92ecb40fc8ull, 0x2465cd79455e395bull,
        0x3821458aada7578full, 0x7ad1a461044d611cull, 0xbdc0865dfe733aa9ull, 0xff3067b657990c3aull,
        0x711223cfa3e5bb50ull, 0x33e2c2240a0f8dc3ull, 0xf4f3e018f031d676ull, 0xb60301f359dbe0e5ull,
        0xda050215ea6c212full, 0x98f5e3fe438617bcull, 0x5fe4c1c2b9b84c09ull, 0x1d14202910527a9aull,
        0x93366450e42ecdf0ull, 0xd1c685bb4dc4fb63ull, 0x16d7a787b7faa0d6ull, 0x5427466c1e109645ull,
        0x4863ce9ff6e9f891ull, 0x0a932f745f03ce02ull, 0xcd820d48a53d95b7ull, 0x8f72eca30cd7a324ull,
        0x0150a8daf8ab144eull, 0x43a04931514122ddull, 0x84b16b0dab7f7968ull, 0xc6418ae602954ffbull,
        0xbc387aea7a8da4c0ull, 0xfec89b01d3679253ull, 0x39d9b93d2959c9e6ull, 0x7b2958d680b3ff75ull,
        0xf50b1caf74cf481full, 0xb7fbfd44dd257e8cull, 0x70eadf78271b2539ull, 0x321a3e938ef113aaull,
        0x2e5eb66066087d7eull, 0x6cae578bcfe24bedull, 0xabbf75b735dc1058ull, 0xe94f945c9c3626cbull,
        0x676dd025684a91a1ull, 0x259d31cec1a0a732ull, 0xe28c13f23b9efc87ull, 0xa07cf2199274ca14ull,
        0x167ff3eacbaf2af1ull, 0x548f120162451c62ull, 0x939e303d987b47d7ull, 0xd16ed1d631917144ull,
        0x5f4c95afc5edc62eull, 0x1dbc74446c07f0bdull, 0xdaad56789639ab08ull, 0x985db7933fd39d9bull,
        0x84193f60d72af34full, 0xc6e9de8b7ec0c5dcull, 0x01f8fcb784fe9e69ull, 0x43081d5c2d14a8faull,
        0xcd2a5925d9681f90ull, 0x8fdab8ce70822903ull, 0x48cb9af28abc72b6ull, 0x0a3b7b1923564425ull,
        0x70428b155b4eaf1eull, 0x32b26afef2a4998dull, 0xf5a348c2089ac238ull, 0xb753a929a170f4abull,
        0x3971ed50550c43c1ull, 0x7b810cbbfce67552ull, 0xbc902e8706d82ee7ull, 0xfe60cf6caf321874ull,
        0xe224479f47cb76a0ull, 0xa0d4a674ee214033ull, 0x67c58448141f1b86ull, 0x253565a3bdf52d15ull,
        0xab1721da49899a7full, 0xe9e7c031e063acecull, 0x2ef6e20d1a5df759ull, 0x6c0603e6b3b7c1caull,
        0xf6fae5c07d3274cdull, 0xb40a042bd4d8425eull, 0x731b26172ee619ebull, 0x31ebc7fc870c2f78ull,
        0xbfc9838573709812ull, 0xfd39626eda9aae81ull, 0x3a28405220a4f534ull, 0x78d8a1b9894ec3a7ull,
        0x649c294a61b7ad73ull, 0x266cc8a1c85d9be0ull, 0xe17dea9d3263c055ull, 0xa38d0b769b89f6c6ull,
        0x2daf4f0f6ff541acull, 0x6f5faee4c61f773full, 0xa84e8cd83c212c8aull, 0xeabe6d3395cb1a19ull,
        0x90c79d3fedd3f122ull, 0xd2377cd44439c7b1ull, 0x15265ee8be079c04ull, 0x57d6bf0317edaa97ull,
        0xd9f4fb7ae3911dfdull, 0x9b041a914a7b2b6eull, 0x5c1538adb04570dbull, 0x1ee5d94619af4648ull,
        0x02a151b5f156289cull, 0x4051b05e58bc1e0full, 0x87409262a28245baull, 0xc5b073890b687329ull,
        0x4b9237f0ff14c443ull, 0x0962d61b56fef2d0ull, 0xce73f427acc0a965ull, 0x8c8315cc052a9ff6ull,
        0x3a80143f5cf17f13ull, 0x7870f5d4f51b4980ull, 0xbf61d7e80f251235ull, 0xfd913603a6cf24a6ull,
        0x73b3727a52b393ccull, 0x31439391fb59a55full, 0xf652b1ad0167feeaull, 0xb4a25046a88dc879ull,
        0xa8e6d8b54074a6adull, 0xea16395ee99e903eull, 0x2d071b6213a0cb8bull, 0x6ff7fa89ba4afd18ull,
        0xe1d5bef04e364a72ull, 0xa3255f1be7dc7ce1ull, 0x64347d271de22754ull, 0x26c49cccb40811c7ull,
        0x5cbd6cc0cc10fafcull, 0x1e4d8d2b65facc6full, 0xd95caf179fc497daull, 0x9bac4efc362ea149ull,
        0x158e0a85c2521623ull, 0x577eeb6e6bb820b0ull, 0x906fc95291867b05ull, 0xd29f28b9386c4d96ull,
        0xcedba04ad0952342ull, 0x8c2b41a1797f15d1ull, 0x4b3a639d83414e64ull, 0x09ca82762aab78f7ull,
        0x87e8c60fded7cf9dull, 0xc51827e4773df90eull, 0x020905d88d03a2bbull, 0x40f9e43324e99428ull,
        0x2cffe7d5975e55e2ull, 0x6e0f063e3eb46371ull, 0xa91e2402c48a38c4ull, 0xebeec5e96d600e57ull,
        0x65cc8190991cb93dull, 0x273c607b30f68faeull, 0xe02d4247cac8d41bull, 0xa2dda3ac6322e288ull,
        0xbe992b5f8bdb8c5cull, 0xfc69cab42231bacfull, 0x3b78e888d80fe17aull, 0x7988096371e5d7e9ull,
        0xf7aa4d1a85996083ull, 0xb55aacf12c735610ull, 0x724b8ecdd64d0da5ull, 0x30bb6f267fa73b36ull,
        0x4ac29f2a07bfd00dull, 0x08327ec1ae55e69eull, 0xcf235cfd546bbd2bull, 0x8dd3bd16fd818bb8ull,
        0x03f1f96f09fd3cd2ull, 0x41011884a0170a41ull, 0x86103ab85a2951f4ull, 0xc4e0db53f3c36767ull,
        0xd8a453a01b3a09b3ull, 0x9a54b24bb2d03f20ull, 0x5d45907748ee6495ull, 0x1fb5719ce1045206ull,
        0x919735e51578e56cull, 0xd367d40ebc92d3ffull, 0x1476f63246ac884aull, 0x568617d9ef46bed9ull,
        0xe085162ab69d5e3cull, 0xa275f7c11f7768afull, 0x6564d5fde549331aull, 0x279434164ca30589ull,
        0xa9b6706fb8dfb2e3ull, 0xeb46918411358470ull, 0x2c57b3b8eb0bdfc5ull, 0x6ea7525342e1e956ull,
        0x72e3daa0aa188782ull, 0x30133b4b03f2b111ull, 0xf7021977f9cceaa4ull, 0xb5f2f89c5026dc37ull,
        0x3bd0bce5a45a6b5dull, 0x79205d0e0db05dceull, 0xbe317f32f78e067bull, 0xfcc19ed95e6430e8ull,
        0x86b86ed5267cdbd3ull, 0xc4488f3e8f96ed40ull, 0x0359ad0275a8b6f5ull, 0x41a94ce9dc428066ull,
        0xcf8b0890283e370cull, 0x8d7be97b81d4019full, 0x4a6acb477bea5a2aull, 0x089a2aacd2006cb9ull,
        0x14dea25f3af9026dull, 0x562e43b4931334feull, 0x913f6188692d6f4bull, 0xd3cf8063c0c759d8ull,
        0x5dedc41a34bbeeb2ull, 0x1f1d25f19d51d821ull, 0xd80c07cd676f8394ull, 0x9afce626ce85b507ull,
    },
    {
        0x0000000000000000ull, 0xaf052a6b538edf09ull, 0x1cfab53d0ef78881ull, 0xb3ff9f565d795788ull,
        0x39f56a7a1def1102ull, 0x96f040114e61ce0bull, 0x250fdf4713189983ull, 0x8a0af52c4096468aull,
        0x73ead4f43bde2204ull, 0xdceffe9f6850fd0dull, 0x6f1061c93529aa85ull, 0xc0154ba266a7758cull,
        0x4a1fbe8e26313306ull, 0xe51a94e575bfec0full, 0x56e50bb328c6bb87ull, 0xf9e021d87b48648eull,
        0xe7d5a9e877bc4408ull, 0x48d0838324329b01ull, 0xfb2f1cd5794bcc89ull, 0x542a36be2ac51380ull,
        0xde20c3926a53550aull, 0x7125e9f939dd8a03ull, 0xc2da76af64a4dd8bull, 0x6ddf5cc4372a0282ull,
        0x943f7d1c4c62660cull, 0x3b3a57771fecb905ull, 0x88c5c8214295ee8dull, 0x27c0e24a111b3184ull,
        0xadca1766518d770eull, 0x02cf3d0d0203a807ull, 0xb130a25b5f7aff8full, 0x1e3588300cf42086ull,
        0x8d5bb23b4692be83ull, 0x225e9850151c618aull, 0x91a1070648653602ull, 0x3ea42d6d1bebe90bull,
        0xb4aed8415b7daf81ull, 0x1babf22a08f37088ull, 0xa8546d7c558a2700ull, 0x075147170604f809ull,
        0xfeb166cf7d4c9c87ull, 0x51b44ca42ec2438eull, 0xe24bd3f273bb1406ull, 0x4d4ef9992035cb0full,
        0xc7440cb560a38d85ull, 0x684126de332d528cull, 0xdbbeb9886e540504ull, 0x74bb93e33ddada0dull,
        0x6a8e1bd3312efa8bull, 0xc58b31b862a02582ull, 0x7674aeee3fd9720aull, 0xd97184856c57ad03ull,
        0x537b71a92cc1eb89ull, 0xfc7e5bc27f4f3480ull, 0x4f81c49422366308ull, 0xe084eeff71b8bc01ull,
        0x1964cf270af0d88full, 0xb661e54c597e0786ull, 0x059e7a1a0407500eull, 0xaa9b507157898f07ull,
        0x2091a55d171fc98dull, 0x8f948f3644911684ull, 0x3c6b106019e8410cull, 0x936e3a0b4a669e05ull,
        0x5847859d24cf4b95ull, 0xf742aff67741949cull, 0x44bd30a02a38c314ull, 0xebb81acb79b61c1dull,
        0x61b2efe739205a97ull, 0xceb7c58c6aae859eull, 0x7d485ada37d7d216ull, 0xd24d70b164590d1full,
        0x2bad51691f116991ull, 0x84a87b024c9fb698ull, 0x3757e45411e6e110ull, 0x9852ce3f42683e19ull,
        0x12583b1302fe7893ull, 0xbd5d11785170a79aull, 0x0ea28e2e0c09f012ull, 0xa1a7a4455f872f1bull,
        0xbf922c7553730f9dull, 0x1097061e00fdd094ull, 0xa36899485d84871cull, 0x0c6db3230e0a5815ull,
        0x8667460f4e9c1e9full, 0x29626c641d12c196ull, 0x9a9df332406b961eull, 0x3598d95913e54917ull,
        0xcc78f88168ad2d99ull, 0x637dd2ea3b23f290ull, 0xd0824dbc665aa518ull, 0x7f8767d735d47a11ull,
        0xf58d92fb75423c9bull, 0x5a88b89026cce392ull, 0xe97727c67bb5b41aull, 0x46720dad283b6b13ull,
        0xd51c37a6625df516ull, 0x7a191dcd31d32a1full, 0xc9e6829b6caa7d97ull, 0x66e3a8f03f24a29eull,
        0xece95ddc7fb2e414ull, 0x43ec77b72c3c3b1dull, 0xf013e8e171456c95ull, 0x5f16c28a22cbb39cull,
        0xa6f6e3525983d712ull, 0x09f3c9390a0d081bull, 0xba0c566f57745f93ull, 0x15097c0404fa809aull,
        0x9f038928446cc610ull, 0x3006a34317e21919ull, 0x83f93c154a9b4e91ull, 0x2cfc167e19159198ull,
        0x32c99e4e15e1b11eull, 0x9dccb425466f6e17ull, 0x2e332b731b16399full, 0x813601184898e696ull,
        0x0b3cf434080ea01cull, 0xa439de5f5b807f15ull, 0x17c6410906f9289dull, 0xb8c36b625577f794ull,
        0x41234aba2e3f931aull, 0xee2660d17db14c13ull, 0x5dd9ff8720c81b9bull, 0xf2dcd5ec7346c492ull,
        0x78d620c033d08218ull, 0xd7d30aab605e5d11ull, 0x642c95fd3d270a99ull, 0xcb29bf966ea9d590ull,
        0xb08f0b3a499e972aull, 0x1f8a21511a104823ull, 0xac75be0747691fabull, 0x0370946c14e7c0a2ull,
        0x897a614054718628ull, 0x267f4b2b07ff5921ull, 0x9580d47d5a860ea9ull, 0x3a85fe160908d1a0ull,
        0xc365dfce7240b52eull, 0x6c60f5a521ce6a27ull, 0xdf9f6af37cb73dafull, 0x709a40982f39e2a6ull,
        0xfa90b5b46fafa42cull, 0x55959fdf3c217b25ull, 0xe66a008961582cadull, 0x496f2ae232d6f3a4ull,
        0x575aa2d23e22d322ull, 0xf85f88b96dac0c2bull, 0x4ba017ef30d55ba3ull, 0xe4a53d84635b84aaull,
        0x6eafc8a823cdc220ull, 0xc1aae2c370431d29ull, 0x72557d952d3a4aa1ull, 0xdd5057fe7eb495a8ull,
        0x24b0762605fcf126ull, 0x8bb55c4d56722e2full, 0x384ac31b0b0b79a7ull, 0x974fe9705885a6aeull,
        0x1d451c5c1813e024ull, 0xb24036374b9d3f2dull, 0x01bfa96116e468a5ull, 0xaeba830a456ab7acull,
        0x3dd4b9010f0c29a9ull, 0x92d1936a5c82f6a0ull, 0x212e0c3c01fba128ull, 0x8e2b265752757e21ull,
        0x0421d37b12e338abull, 0xab24f910416de7a2ull, 0x18db66461c14b02aull, 0xb7de4c2d4f9a6f23ull,
        0x4e3e6df534d20badull, 0xe13b479e675cd4a4ull, 0x52c4d8c83a25832cull, 0xfdc1f2a369ab5c25ull,
        0x77cb078f293d1aafull, 0xd8ce2de47ab3c5a6ull, 0x6b31b2b227ca922eull, 0xc43498d974444d27ull,
        0xda0110e978b06da1ull, 0x75043a822b3eb2a8ull, 0xc6fba5d47647e520ull, 0x69fe8fbf25c93a29ull,
        0xe3f47a93655f7ca3ull, 0x4cf150f836d1a3aaull, 0xff0ecfae6ba8f422ull, 0x500be5c538262b2bull,
        0xa9ebc41d436e4fa5ull, 0x06eeee7610e090acull, 0xb51171204d99c724ull, 0x1a145b4b1e17182dull,
        0x901eae675e815ea7ull, 0x3f1b840c0d0f81aeull, 0x8ce41b5a5076d626ull, 0x23e1313103f8092full,
        0xe8c88ea76d51dcbfull, 0x47cda4cc3edf03b6ull, 0xf4323b9a63a6543eull, 0x5b3711f130288b37ull,
        0xd13de4dd70becdbdull, 0x7e38ceb6233012b4ull, 0xcdc751e07e49453cull, 0x62c27b8b2dc79a35ull,
        0x9b225a53568ffebbull, 0x34277038050121b2ull, 0x87d8ef6e5878763aull, 0x28ddc5050bf6a933ull,
        0xa2d730294b60efb9ull, 0x0dd21a4218ee30b0ull, 0xbe2d851445976738ull, 0x1128af7f1619b831ull,
        0x0f1d274f1aed98b7ull, 0xa0180d24496347beull, 0x13e79272141a1036ull, 0xbce2b8194794cf3full,
        0x36e84d35070289b5ull, 0x99ed675e548c56bcull, 0x2a12f80809f50134ull, 0x8517d2635a7bde3dull,
        0x7cf7f3bb2133bab3ull, 0xd3f2d9d072bd65baull, 0x600d46862fc43232ull, 0xcf086ced7c4aed3bull,
        0x450299c13cdcabb1ull, 0xea07b3aa6f5274b8ull, 0x59f82cfc322b2330ull, 0xf6fd069761a5fc39ull,
        0x65933c9c2bc3623cull, 0xca9616f7784dbd35ull, 0x796989a12534eabdull, 0xd66ca3ca76ba35b4ull,
        0x5c6656e6362c733eull, 0xf3637c8d65a2ac37ull, 0x409ce3db38dbfbbfull, 0xef99c9b06b5524b6ull,
        0x1679e868101d4038ull, 0xb97cc20343939f31ull, 0x0a835d551eeac8b9ull, 0xa586773e4d6417b0ull,
        0x2f8c82120df2513aull, 0x8089a8795e7c8e33ull, 0x3376372f0305d9bbull, 0x9c731d44508b06b2ull,
        0x824695745c7f2634ull, 0x2d43bf1f0ff1f93dull, 0x9ebc20495288aeb5ull, 0x31b90a22010671bcull,
        0xbbb3ff0e41903736ull, 0x14b6d565121ee83full, 0xa7494a334f67bfb7ull, 0x084c60581ce960beull,
        0xf1ac418067a10430ull, 0x5ea96beb342fdb39ull, 0xed56f4bd69568cb1ull, 0x4253ded63ad853b8ull,
        0xc8592bfa7a4e1532ull, 0x675c019129c0ca3bull, 0xd4a39ec774b99db3ull, 0x7ba6b4ac273742baull,
    },
    {
        0x0000000000000000ull, 0x23eef79f3ad718c7ull, 0x47ddef3e75ae318eull, 0x643318a14f792949ull,
        0x8fbbde7ceb5c631cull, 0xac5529e3d18b7bdbull, 0xc86631429ef25292ull, 0xeb88c6dda4254a55ull,
        0x5d875d127f52f0abull, 0x7e69aa8d4585e86cull, 0x1a5ab22c0afcc125ull, 0x39b445b3302bd9e2ull,
        0xd23c836e940e93b7ull, 0xf1d274f1aed98b70ull, 0x95e16c50e1a0a239ull, 0xb60f9bcfdb77bafeull,
        0xbb0eba24fea5e156ull, 0x98e04dbbc472f991ull, 0xfcd3551a8b0bd0d8ull, 0xdf3da285b1dcc81full,
        0x34b5645815f9824aull, 0x175b93c72f2e9a8dull, 0x73688b666057b3c4ull, 0x50867cf95a80ab03ull,
        0xe689e73681f711fdull, 0xc56710a9bb20093aull, 0xa1540808f4592073ull, 0x82baff97ce8e38b4ull,
        0x6932394a6aab72e1ull, 0x4adcced5507c6a26ull, 0x2eefd6741f05436full, 0x0d0121eb25d25ba8ull,
        0x34ed95a254a1f43full, 0x1703623d6e76ecf8ull, 0x73307a9c210fc5b1ull, 0x50de8d031bd8dd76ull,
        0xbb564bdebffd9723ull, 0x98b8bc41852a8fe4ull, 0xfc8ba4e0ca53a6adull, 0xdf65537ff084be6aull,
        0x696ac8b02bf30494ull, 0x4a843f2f11241c53ull, 0x2eb7278e5e5d351aull, 0x0d59d011648a2dddull,
        0xe6d116ccc0af6788ull, 0xc53fe153fa787f4full, 0xa10cf9f2b5015606ull, 0x82e20e6d8fd64ec1ull,
        0x8fe32f86aa041569ull, 0xac0dd81990d30daeull, 0xc83ec0b8dfaa24e7ull, 0xebd03727e57d3c20ull,
        0x0058f1fa41587675ull, 0x23b606657b8f6eb2ull, 0x47851ec434f647fbull, 0x646be95b0e215f3cull,
        0xd2647294d556e5c2ull, 0xf18a850bef81fd05ull, 0x95b99daaa0f8d44cull, 0xb6576a359a2fcc8bull,
        0x5ddface83e0a86deull, 0x7e315b7704dd9e19ull, 0x1a0243d64ba4b750ull, 0x39ecb4497173af97ull,
        0x69db2b44a943e87eull, 0x4a35dcdb9394f0b9ull, 0x2e06c47adcedd9f0ull, 0x0de833e5e63ac137ull,
        0xe660f538421f8b62ull, 0xc58e02a778c893a5ull, 0xa1bd1a0637b1baecull, 0x8253ed990d66a22bull,
        0x345c7656d61118d5ull, 0x17b281c9ecc60012ull, 0x73819968a3bf295bull, 0x506f6ef79968319cull,
        0xbbe7a82a3d4d7bc9ull, 0x98095fb5079a630eull, 0xfc3a471448e34a47ull, 0xdfd4b08b72345280ull,
        0xd2d5916057e60928ull, 0xf13b66ff6d3111efull, 0x95087e5e224838a6ull, 0xb6e689c1189f2061ull,
        0x5d6e4f1cbcba6a34ull, 0x7e80b883866d72f3ull, 0x1ab3a022c9145bbaull, 0x395d57bdf3c3437dull,
        0x8f52cc7228b4f983ull, 0xacbc3bed1263e144ull, 0xc88f234c5d1ac80dull, 0xeb61d4d367cdd0caull,
        0x00e9120ec3e89a9full, 0x2307e591f93f8258ull, 0x4734fd30b646ab11ull, 0x64da0aaf8c91b3d6ull,
        0x5d36bee6fde21c41ull, 0x7ed84979c7350486ull, 0x1aeb51d8884c2dcfull, 0x3905a647b29b3508ull,
        0xd28d609a16be7f5dull, 0xf16397052c69679aull, 0x95508fa463104ed3ull, 0xb6be783b59c75614ull,
        0x00b1e3f482b0eceaull, 0x235f146bb867f42dull, 0x476c0ccaf71edd64ull, 0x6482fb55cdc9c5a3ull,
        0x8f0a3d8869ec8ff6ull, 0xace4ca17533b9731ull, 0xc8d7d2b61c42be78ull, 0xeb3925292695a6bfull,
        0xe63804c20347fd17ull, 0xc5d6f35d3990e5d0ull, 0xa1e5ebfc76e9cc99ull, 0x820b1c634c3ed45eull,
        0x6983dabee81b9e0bull, 0x4a6d2d21d2cc86ccull, 0x2e5e35809db5af85ull, 0x0db0c21fa762b742ull,
        0xbbbf59d07c150dbcull, 0x9851ae4f46c2157bull, 0xfc62b6ee09bb3c32ull, 0xdf8c4171336c24f5ull,
        0x340487ac97496ea0ull, 0x17ea7033ad9e7667ull, 0x73d96892e2e75f2eull, 0x50379f0dd83047e9ull,
        0xd3b656895287d0fcull, 0xf058a1166850c83bull, 0x946bb9b72729e172ull, 0xb7854e281dfef9b5ull,
        0x5c0d88f5b9dbb3e0ull, 0x7fe37f6a830cab27ull, 0x1bd067cbcc75826eull, 0x383e9054f6a29aa9ull,
        0x8e310b9b2dd52057ull, 0xaddffc0417023890ull, 0xc9ece4a5587b11d9ull, 0xea02133a62ac091eull,
        0x018ad5e7c689434bull, 0x22642278fc5e5b8cull, 0x46573ad9b32772c5ull, 0x65b9cd4689f06a02ull,
        0x68b8ecadac2231aaull, 0x4b561b3296f5296dull, 0x2f650393d98c0024ull, 0x0c8bf40ce35b18e3ull,
        0xe70332d1477e52b6ull, 0xc4edc54e7da94a71ull, 0xa0deddef32d06338ull, 0x83302a7008077bffull,
        0x353fb1bfd370c101ull, 0x16d14620e9a7d9c6ull, 0x72e25e81a6def08full, 0x510ca91e9c09e848ull,
        0xba846fc3382ca21dull, 0x996a985c02fbbadaull, 0xfd5980fd4d829393ull, 0xdeb7776277558b54ull,
        0xe75bc32b062624c3ull, 0xc4b534b43cf13c04ull, 0xa0862c157388154dull, 0x8368db8a495f0d8aull,
        0x68e01d57ed7a47dfull, 0x4b0eeac8d7ad5f18ull, 0x2f3df26998d47651ull, 0x0cd305f6a2036e96ull,
        0xbadc9e397974d468ull, 0x993269a643a3ccafull, 0xfd0171070cdae5e6ull, 0xdeef8698360dfd21ull,
        0x356740459228b774ull, 0x1689b7daa8ffafb3ull, 0x72baaf7be78686faull, 0x515458e4dd519e3dull,
        0x5c55790ff883c595ull, 0x7fbb8e90c254dd52ull, 0x1b8896318d2df41bull, 0x386661aeb7faecdcull,
        0xd3eea77313dfa689ull, 0xf00050ec2908be4eull, 0x9433484d66719707ull, 0xb7ddbfd25ca68fc0ull,
        0x01d2241d87d1353eull, 0x223cd382bd062df9ull, 0x460fcb23f27f04b0ull, 0x65e13cbcc8a81c77ull,
        0x8e69fa616c8d5622ull, 0xad870dfe565a4ee5ull, 0xc9b4155f192367acull, 0xea5ae2c023f47f6bull,
        0xba6d7dcdfbc43882ull, 0x99838a52c1132045ull, 0xfdb092f38e6a090cull, 0xde5e656cb4bd11cbull,
        0x35d6a3b110985b9eull, 0x1638542e2a4f4359ull, 0x720b4c8f65366a10ull, 0x51e5bb105fe172d7ull,
        0xe7ea20df8496c829ull, 0xc404d740be41d0eeull, 0xa037cfe1f138f9a7ull, 0x83d9387ecbefe160ull,
        0x6851fea36fcaab35ull, 0x4bbf093c551db3f2ull, 0x2f8c119d1a649abbull, 0x0c62e60220b3827cull,
        0x0163c7e90561d9d4ull, 0x228d30763fb6c113ull, 0x46be28d770cfe85aull, 0x6550df484a18f09dull,
        0x8ed81995ee3dbac8ull, 0xad36ee0ad4eaa20full, 0xc905f6ab9b938b46ull, 0xeaeb0134a1449381ull,
        0x5ce49afb7a33297full, 0x7f0a6d6440e431b8ull, 0x1b3975c50f9d18f1ull, 0x38d7825a354a0036ull,
        0xd35f4487916f4a63ull, 0xf0b1b318abb852a4ull, 0x9482abb9e4c17bedull, 0xb76c5c26de16632aull,
        0x8e80e86faf65ccbdull, 0xad6e1ff095b2d47aull, 0xc95d0751dacbfd33ull, 0xeab3f0cee01ce5f4ull,
        0x013b36134439afa1ull, 0x22d5c18c7eeeb766ull, 0x46e6d92d31979e2full, 0x65082eb20b4086e8ull,
        0xd307b57dd0373c16ull, 0xf0e942e2eae024d1ull, 0x94da5a43a5990d98ull, 0xb734addc9f4e155full,
        0x5cbc6b013b6b5f0aull, 0x7f529c9e01bc47cdull, 0x1b61843f4ec56e84ull, 0x388f73a074127643ull,
        0x358e524b51c02debull, 0x1660a5d46b17352cull, 0x7253bd75246e1c65ull, 0x51bd4aea1eb904a2ull,
        0xba358c37ba9c4ef7ull, 0x99db7ba8804b5630ull, 0xfde86309cf327f79ull, 0xde069496f5e567beull,
        0x68090f592e92dd40ull, 0x4be7f8c61445c587ull, 0x2fd4e0675b3cecceull, 0x0c3a17f861ebf409ull,
        0xe7b2d125c5cebe5cull, 0xc45c26baff19a69bull, 0xa06f3e1bb0608fd2ull, 0x8381c9848ab79715ull,
    },
    {
        0x0000000000000000ull, 0xe59c4cf90ce5976bull, 0x89c87819b0211845ull, 0x6c5434e0bcc48f2eull,
        0x516011d8c9a80619ull, 0xb4fc5d21c54d9172ull, 0xd8a869c179891e5cull, 0x3d342538756c8937ull,
        0xa2c023b193500c32ull, 0x475c6f489fb59b59ull, 0x2b085ba823711477ull, 0xce9417512f94831cull,
        0xf3a032695af80a2bull, 0x163c7e90561d9d40ull, 0x7a684a70ead9126eull, 0x9ff40689e63c8505ull,
        0x0770a6888f4a2ef7ull, 0xe2ecea7183afb99cull, 0x8eb8de913f6b36b2ull, 0x6b249268338ea1d9ull,
        0x5610b75046e228eeull, 0xb38cfba94a07bf85ull, 0xdfd8cf49f6c330abull, 0x3a4483b0fa26a7c0ull,
        0xa5b085391c1a22c5ull, 0x402cc9c010ffb5aeull, 0x2c78fd20ac3b3a80ull, 0xc9e4b1d9a0deadebull,
        0xf4d094e1d5b224dcull, 0x114cd818d957b3b7ull, 0x7d18ecf865933c99ull, 0x9884a0016976abf2ull,
        0x0ee14d111e945deeull, 0xeb7d01e81271ca85ull, 0x87293508aeb545abull, 0x62b579f1a250d2c0ull,
        0x5f815cc9d73c5bf7ull, 0xba1d1030dbd9cc9cull, 0xd64924d0671d43b2ull, 0x33d568296bf8d4d9ull,
        0xac216ea08dc451dcull, 0x49bd22598121c6b7ull, 0x25e916b93de54999ull, 0xc0755a403100def2ull,
        0xfd417f78446c57c5ull, 0x18dd33814889c0aeull, 0x74890761f44d4f80ull, 0x91154b98f8a8d8ebull,
        0x0991eb9991de7319ull, 0xec0da7609d3be472ull, 0x8059938021ff6b5cull, 0x65c5df792d1afc37ull,
        0x58f1fa4158767500ull, 0xbd6db6b85493e26bull, 0xd1398258e8576d45ull, 0x34a5cea1e4b2fa2eull,
        0xab51c828028e7f2bull, 0x4ecd84d10e6be840ull, 0x2299b031b2af676eull, 0xc705fcc8be4af005ull,
        0xfa31d9f0cb267932ull, 0x1fad9509c7c3ee59ull, 0x73f9a1e97b076177ull, 0x9665ed1077e2f61cull,
        0x1dc29a223d28bbdcull, 0xf85ed6db31cd2cb7ull, 0x940ae23b8d09a399ull, 0x7196aec281ec34f2ull,
        0x4ca28bfaf480bdc5ull, 0xa93ec703f8652aaeull, 0xc56af3e344a1a580ull, 0x20f6bf1a484432ebull,
        0xbf02b993ae78b7eeull, 0x5a9ef56aa29d2085ull, 0x36cac18a1e59afabull, 0xd3568d7312bc38c0ull,
        0xee62a84b67d0b1f7ull, 0x0bfee4b26b35269cull, 0x67aad052d7f1a9b2ull, 0x82369cabdb143ed9ull,
        0x1ab23caab262952bull, 0xff2e7053be870240ull, 0x937a44b302438d6eull, 0x76e6084a0ea61a05ull,
        0x4bd22d727bca9332ull, 0xae4e618b772f0459ull, 0xc21a556bcbeb8b77ull, 0x27861992c70e1c1cull,
        0xb8721f1b21329919ull, 0x5dee53e22dd70e72ull, 0x31ba67029113815cull, 0xd4262bfb9df61637ull,
        0xe9120ec3e89a9f00ull, 0x0c8e423ae47f086bull, 0x60da76da58bb8745ull, 0x85463a23545e102eull,
        0x1323d73323bce632ull, 0xf6bf9bca2f597159ull, 0x9aebaf2a939dfe77ull, 0x7f77e3d39f78691cull,
        0x4243c6ebea14e02bull, 0xa7df8a12e6f17740ull, 0xcb8bbef25a35f86eull, 0x2e17f20b56d06f05ull,
        0xb1e3f482b0ecea00ull, 0x547fb87bbc097d6bull, 0x382b8c9b00cdf245ull, 0xddb7c0620c28652eull,
        0xe083e55a7944ec19ull, 0x051fa9a375a17b72ull, 0x694b9d43c965f45cull, 0x8cd7d1bac5806337ull,
        0x145371bbacf6c8c5ull, 0xf1cf3d42a0135faeull, 0x9d9b09a21cd7d080ull, 0x7807455b103247ebull,
        0x45336063655ecedcull, 0xa0af2c9a69bb59b7ull, 0xccfb187ad57fd699ull, 0x29675483d99a41f2ull,
        0xb693520a3fa6c4f7ull, 0x530f1ef33343539cull, 0x3f5b2a138f87dcb2ull, 0xdac766ea83624bd9ull,
        0xe7f343d2f60ec2eeull, 0x026f0f2bfaeb5585ull, 0x6e3b3bcb462fdaabull, 0x8ba777324aca4dc0ull,
        0x3b8534447a5177b8ull, 0xde1978bd76b4e0d3ull, 0xb24d4c5dca706ffdull, 0x57d100a4c695f896ull,
        0x6ae5259cb3f971a1ull, 0x8f796965bf1ce6caull, 0xe32d5d8503d869e4ull, 0x06b1117c0f3dfe8full,
        0x994517f5e9017b8aull, 0x7cd95b0ce5e4ece1ull, 0x108d6fec592063cfull, 0xf511231555c5f4a4ull,
        0xc825062d20a97d93ull, 0x2db94ad42c4ceaf8ull, 0x41ed7e34908865d6ull, 0xa47132cd9c6df2bdull,
        0x3cf592ccf51b594full, 0xd969de35f9fece24ull, 0xb53dead5453a410aull, 0x50a1a62c49dfd661ull,
        0x6d9583143cb35f56ull, 0x8809cfed3056c83dull, 0xe45dfb0d8c924713ull, 0x01c1b7f48077d078ull,
        0x9e35b17d664b557dull, 0x7ba9fd846aaec216ull, 0x17fdc964d66a4d38ull, 0xf261859dda8fda53ull,
        0xcf55a0a5afe35364ull, 0x2ac9ec5ca306c40full, 0x469dd8bc1fc24b21ull, 0xa30194451327dc4aull,
        0x3564795564c52a56ull, 0xd0f835ac6820bd3dull, 0xbcac014cd4e43213ull, 0x59304db5d801a578ull,
        0x6404688dad6d2c4full, 0x81982474a188bb24ull, 0xedcc10941d4c340aull, 0x08505c6d11a9a361ull,
        0x97a45ae4f7952664ull, 0x7238161dfb70b10full, 0x1e6c22fd47b43e21ull, 0xfbf06e044b51a94aull,
        0xc6c44b3c3e3d207dull, 0x235807c532d8b716ull, 0x4f0c33258e1c3838ull, 0xaa907fdc82f9af53ull,
        0x3214dfddeb8f04a1ull, 0xd7889324e76a93caull, 0xbbdca7c45bae1ce4ull, 0x5e40eb3d574b8b8full,
        0x6374ce05222702b8ull, 0x86e882fc2ec295d3ull, 0xeabcb61c92061afdull, 0x0f20fae59ee38d96ull,
        0x90d4fc6c78df0893ull, 0x7548b095743a9ff8ull, 0x191c8475c8fe10d6ull, 0xfc80c88cc41b87bdull,
        0xc1b4edb4b1770e8aull, 0x2428a14dbd9299e1ull, 0x487c95ad015616cfull, 0xade0d9540db381a4ull,
        0x2647ae664779cc64ull, 0xc3dbe29f4b9c5b0full, 0xaf8fd67ff758d421ull, 0x4a139a86fbbd434aull,
        0x7727bfbe8ed1ca7dull, 0x92bbf34782345d16ull, 0xfeefc7a73ef0d238ull, 0x1b738b5e32154553ull,
        0x84878dd7d429c056ull, 0x611bc12ed8cc573dull, 0x0d4ff5ce6408d813ull, 0xe8d3b93768ed4f78ull,
        0xd5e79c0f1d81c64full, 0x307bd0f611645124ull, 0x5c2fe416ada0de0aull, 0xb9b3a8efa1454961ull,
        0x213708eec833e293ull, 0xc4ab4417c4d675f8ull, 0xa8ff70f77812fad6ull, 0x4d633c0e74f76dbdull,
        0x70571936019be48aull, 0x95cb55cf0d7e73e1ull, 0xf99f612fb1bafccfull, 0x1c032dd6bd5f6ba4ull,
        0x83f72b5f5b63eea1ull, 0x666b67a6578679caull, 0x0a3f5346eb42f6e4ull, 0xefa31fbfe7a7618full,
        0xd2973a8792cbe8b8ull, 0x370b767e9e2e7fd3ull, 0x5b5f429e22eaf0fdull, 0xbec30e672e0f6796ull,
        0x28a6e37759ed918aull, 0xcd3aaf8e550806e1ull, 0xa16e9b6ee9cc89cfull, 0x44f2d797e5291ea4ull,
        0x79c6f2af90459793ull, 0x9c5abe569ca000f8ull, 0xf00e8ab620648fd6ull, 0x1592c64f2c8118bdull,
        0x8a66c0c6cabd9db8ull, 0x6ffa8c3fc6580ad3ull, 0x03aeb8df7a9c85fdull, 0xe632f42676791296ull,
        0xdb06d11e03159ba1ull, 0x3e9a9de70ff00ccaull, 0x52cea907b33483e4ull, 0xb752e5febfd1148full,
        0x2fd645ffd6a7bf7dull, 0xca4a0906da422816ull, 0xa61e3de66686a738ull, 0x4382711f6a633053ull,
        0x7eb654271f0fb964ull, 0x9b2a18de13ea2e0full, 0xf77e2c3eaf2ea121ull, 0x12e260c7a3cb364aull,
        0x8d16664e45f7b34full, 0x688a2ab749122424ull, 0x04de1e57f5d6ab0aull, 0xe14252aef9333c61ull,
        0xdc7677968c5fb556ull, 0x39ea3b6f80ba223dull, 0x55be0f8f3c7ead13ull, 0xb0224376309b3a78ull,
    },
    {
        0x0000000000000000ull, 0x770a6888f4a2ef70ull, 0xee14d111e945dee0ull, 0x991eb9991de73190ull,
        0x9ed943c87b618b53ull, 0xe9d32b408fc36423ull, 0x70cd92d9922455b3ull, 0x07c7fa516686bac3ull,
        0x7f42667b5f292035ull, 0x08480ef3ab8bcf45ull, 0x9156b76ab66cfed5ull, 0xe65cdfe242ce11a5ull,
        0xe19b25b32448ab66ull, 0x96914d3bd0ea4416ull, 0x0f8ff4a2cd0d7586ull, 0x78859c2a39af9af6ull,
        0xfe84ccf6be52406aull, 0x898ea47e4af0af1aull, 0x10901de757179e8aull, 0x679a756fa3b571faull,
        0x605d8f3ec533cb39ull, 0x1757e7b631912449ull, 0x8e495e2f2c7615d9ull, 0xf94336a7d8d4faa9ull,
        0x81c6aa8de17b605full, 0xf6ccc20515d98f2full, 0x6fd27b9c083ebebfull, 0x18d81314fc9c51cfull,
        0x1f1fe9459a1aeb0cull, 0x681581cd6eb8047cull, 0xf10b3854735f35ecull, 0x860150dc87fdda9cull,
        0xbff97806d54eb647ull, 0xc8f3108e21ec5937ull, 0x51eda9173c0b68a7ull, 0x26e7c19fc8a987d7ull,
        0x21203bceae2f3d14ull, 0x562a53465a8dd264ull, 0xcf34eadf476ae3f4ull, 0xb83e8257b3c80c84ull,
        0xc0bb1e7d8a679672ull, 0xb7b176f57ec57902ull, 0x2eafcf6c63224892ull, 0x59a5a7e49780a7e2ull,
        0x5e625db5f1061d21ull, 0x2968353d05a4f251ull, 0xb0768ca41843c3c1ull, 0xc77ce42cece12cb1ull,
        0x417db4f06b1cf62dull, 0x3677dc789fbe195dull, 0xaf6965e1825928cdull, 0xd8630d6976fbc7bdull,
        0xdfa4f738107d7d7eull, 0xa8ae9fb0e4df920eull, 0x31b02629f938a39eull, 0x46ba4ea10d9a4ceeull,
        0x3e3fd28b3435d618ull, 0x4935ba03c0973968ull, 0xd02b039add7008f8ull, 0xa7216b1229d2e788ull,
        0xa0e691434f545d4bull, 0xd7ecf9cbbbf6b23bull, 0x4ef24052a61183abull, 0x39f828da52b36cdbull,
        0x3d0211e603775a1dull, 0x4a08796ef7d5b56dull, 0xd316c0f7ea3284fdull, 0xa41ca87f1e906b8dull,
        0xa3db522e7816d14eull, 0xd4d13aa68cb43e3eull, 0x4dcf833f91530faeull, 0x3ac5ebb765f1e0deull,
        0x4240779d5c5e7a28ull, 0x354a1f15a8fc9558ull, 0xac54a68cb51ba4c8ull, 0xdb5ece0441b94bb8ull,
        0xdc993455273ff17bull, 0xab935cddd39d1e0bull, 0x328de544ce7a2f9bull, 0x45878dcc3ad8c0ebull,
        0xc386dd10bd251a77ull, 0xb48cb5984987f507ull, 0x2d920c015460c497ull, 0x5a986489a0c22be7ull,
        0x5d5f9ed8c6449124ull, 0x2a55f65032e67e54ull, 0xb34b4fc92f014fc4ull, 0xc4412741dba3a0b4ull,
        0xbcc4bb6be20c3a42ull, 0xcbced3e316aed532ull, 0x52d06a7a0b49e4a2ull, 0x25da02f2ffeb0bd2ull,
        0x221df8a3996db111ull, 0x5517902b6dcf5e61ull, 0xcc0929b270286ff1ull, 0xbb03413a848a8081ull,
        0x82fb69e0d639ec5aull, 0xf5f10168229b032aull, 0x6cefb8f13f7c32baull, 0x1be5d079cbdeddcaull,
        0x1c222a28ad586709ull, 0x6b2842a059fa8879ull, 0xf236fb39441db9e9ull, 0x853c93b1b0bf5699ull,
        0xfdb90f9b8910cc6full, 0x8ab367137db2231full, 0x13adde8a6055128full, 0x64a7b60294f7fdffull,
        0x63604c53f271473cull, 0x146a24db06d3a84cull, 0x8d749d421b3499dcull, 0xfa7ef5caef9676acull,
        0x7c7fa516686bac30ull, 0x0b75cd9e9cc94340ull, 0x926b7407812e72d0ull, 0xe5611c8f758c9da0ull,
        0xe2a6e6de130a2763ull, 0x95ac8e56e7a8c813ull, 0x0cb237cffa4ff983ull, 0x7bb85f470eed16f3ull,
        0x033dc36d37428c05ull, 0x7437abe5c3e06375ull, 0xed29127cde0752e5ull, 0x9a237af42aa5bd95ull,
        0x9de480a54c230756ull, 0xeaeee82db881e826ull, 0x73f051b4a566d9b6ull, 0x04fa393c51c436c6ull,
        0x7a0423cc06eeb43aull, 0x0d0e4b44f24c5b4aull, 0x9410f2ddefab6adaull, 0xe31a9a551b0985aaull,
        0xe4dd60047d8f3f69ull, 0x93d7088c892dd019ull, 0x0ac9b11594cae189ull, 0x7dc3d99d60680ef9ull,
        0x054645b759c7940full, 0x724c2d3fad657b7full, 0xeb5294a6b0824aefull, 0x9c58fc2e4420a59full,
        0x9b9f067f22a61f5cull, 0xec956ef7d604f02cull, 0x758bd76ecbe3c1bcull, 0x0281bfe63f412eccull,
        0x8480ef3ab8bcf450ull, 0xf38a87b24c1e1b20ull, 0x6a943e2b51f92ab0ull, 0x1d9e56a3a55bc5c0ull,
        0x1a59acf2c3dd7f03ull, 0x6d53c47a377f9073ull, 0xf44d7de32a98a1e3ull, 0x8347156bde3a4e93ull,
        0xfbc28941e795d465ull, 0x8cc8e1c913373b15ull, 0x15d658500ed00a85ull, 0x62dc30d8fa72e5f5ull,
        0x651bca899cf45f36ull, 0x1211a2016856b046ull, 0x8b0f1b9875b181d6ull, 0xfc05731081136ea6ull,
        0xc5fd5bcad3a0027dull, 0xb2f733422702ed0dull, 0x2be98adb3ae5dc9dull, 0x5ce3e253ce4733edull,
        0x5b241802a8c1892eull, 0x2c2e708a5c63665eull, 0xb530c913418457ceull, 0xc23aa19bb526b8beull,
        0xbabf3db18c892248ull, 0xcdb55539782bcd38ull, 0x54abeca065ccfca8ull, 0x23a18428916e13d8ull,
        0x24667e79f7e8a91bull, 0x536c16f1034a466bull, 0xca72af681ead77fbull, 0xbd78c7e0ea0f988bull,
        0x3b79973c6df24217ull, 0x4c73ffb49950ad67ull, 0xd56d462d84b79cf7ull, 0xa2672ea570157387ull,
        0xa5a0d4f41693c944ull, 0xd2aabc7ce2312634ull, 0x4bb405e5ffd617a4ull, 0x3cbe6d6d0b74f8d4ull,
        0x443bf14732db6222ull, 0x333199cfc6798d52ull, 0xaa2f2056db9ebcc2ull, 0xdd2548de2f3c53b2ull,
        0xdae2b28f49bae971ull, 0xade8da07bd180601ull, 0x34f6639ea0ff3791ull, 0x43fc0b16545dd8e1ull,
        0x4706322a0599ee27ull, 0x300c5aa2f13b0157ull, 0xa912e33becdc30c7ull, 0xde188bb3187edfb7ull,
        0xd9df71e27ef86574ull, 0xaed5196a8a5a8a04ull, 0x37cba0f397bdbb94ull, 0x40c1c87b631f54e4ull,
        0x384454515ab0ce12ull, 0x4f4e3cd9ae122162ull, 0xd6508540b3f510f2ull, 0xa15aedc84757ff82ull,
        0xa69d179921d14541ull, 0xd1977f11d573aa31ull, 0x4889c688c8949ba1ull, 0x3f83ae003c3674d1ull,
        0xb982fedcbbcbae4dull, 0xce8896544f69413dull, 0x57962fcd528e70adull, 0x209c4745a62c9fddull,
        0x275bbd14c0aa251eull, 0x5051d59c3408ca6eull, 0xc94f6c0529effbfeull, 0xbe45048ddd4d148eull,
        0xc6c098a7e4e28e78ull, 0xb1caf02f10406108ull, 0x28d449b60da75098ull, 0x5fde213ef905bfe8ull,
        0x5819db6f9f83052bull, 0x2f13b3e76b21ea5bull, 0xb60d0a7e76c6dbcbull, 0xc10762f6826434bbull,
        0xf8ff4a2cd0d75860ull, 0x8ff522a42475b710ull, 0x16eb9b3d39928680ull, 0x61e1f3b5cd3069f0ull,
        0x662609e4abb6d333ull, 0x112c616c5f143c43ull, 0x8832d8f542f30dd3ull, 0xff38b07db651e2a3ull,
        0x87bd2c578ffe7855ull, 0xf0b744df7b5c9725ull, 0x69a9fd4666bba6b5ull, 0x1ea395ce921949c5ull,
        0x19646f9ff49ff306ull, 0x6e6e0717003d1c76ull, 0xf770be8e1dda2de6ull, 0x807ad606e978c296ull,
        0x067b86da6e85180aull, 0x7171ee529a27f77aull, 0xe86f57cb87c0c6eaull, 0x9f653f437362299aull,
        0x98a2c51215e49359ull, 0xefa8ad9ae1467c29ull, 0x76b61403fca14db9ull, 0x01bc7c8b0803a2c9ull,
        0x7939e0a131ac383full, 0x0e338829c50ed74full, 0x972d31b0d8e9e6dfull, 0xe02759382c4b09afull,
        0xe7e0a3694acdb36cull, 0x90eacbe1be6f5c1cull, 0x09f47278a3886d8cull, 0x7efe1af0572a82fcull,
    },
    {
        0x0000000000000000ull, 0xf40847980ddd6874ull, 0xaae06edbb250e67bull, 0x5ee82943bf8d8e0full,
        0x17303c5ccd4bfa65ull, 0xe3387bc4c0969211ull, 0xbdd052877f1b1c1eull, 0x49d8151f72c6746aull,
        0x2e6078b99a97f4caull, 0xda683f21974a9cbeull, 0x8480166228c712b1ull, 0x708851fa251a7ac5ull,
        0x395044e557dc0eafull, 0xcd58037d5a0166dbull, 0x93b02a3ee58ce8d4ull, 0x67b86da6e85180a0ull,
        0x5cc0f173352fe994ull, 0xa8c8b6eb38f281e0ull, 0xf6209fa8877f0fefull, 0x0228d8308aa2679bull,
        0x4bf0cd2ff86413f1ull, 0xbff88ab7f5b97b85ull, 0xe110a3f44a34f58aull, 0x1518e46c47e99dfeull,
        0x72a089caafb81d5eull, 0x86a8ce52a265752aull, 0xd840e7111de8fb25ull, 0x2c48a08910359351ull,
        0x6590b59662f3e73bull, 0x9198f20e6f2e8f4full, 0xcf70db4dd0a30140ull, 0x3b789cd5dd7e6934ull,
        0xb981e2e66a5fd328ull, 0x4d89a57e6782bb5cull, 0x13618c3dd80f3553ull, 0xe769cba5d5d25d27ull,
        0xaeb1debaa714294dull, 0x5ab99922aac94139ull, 0x0451b0611544cf36ull, 0xf059f7f91899a742ull,
        0x97e19a5ff0c827e2ull, 0x63e9ddc7fd154f96ull, 0x3d01f4844298c199ull, 0xc909b31c4f45a9edull,
        0x80d1a6033d83dd87ull, 0x74d9e19b305eb5f3ull, 0x2a31c8d88fd33bfcull, 0xde398f40820e5388ull,
        0xe54113955f703abcull, 0x1149540d52ad52c8ull, 0x4fa17d4eed20dcc7ull, 0xbba93ad6e0fdb4b3ull,
        0xf2712fc9923bc0d9ull, 0x067968519fe6a8adull, 0x58914112206b26a2ull, 0xac99068a2db64ed6ull,
        0xcb216b2cc5e7ce76ull, 0x3f292cb4c83aa602ull, 0x61c105f777b7280dull, 0x95c9426f7a6a4079ull,
        0xdc11577008ac3413ull, 0x281910e805715c67ull, 0x76f139abbafcd268ull, 0x82f97e33b721ba1cull,
        0x31f324277d5590c3ull, 0xc5fb63bf7088f8b7ull, 0x9b134afccf0576b8ull, 0x6f1b0d64c2d81eccull,
        0x26c3187bb01e6aa6ull, 0xd2cb5fe3bdc302d2ull, 0x8c2376a0024e8cddull, 0x782b31380f93e4a9ull,
        0x1f935c9ee7c26409ull, 0xeb9b1b06ea1f0c7dull, 0xb573324555928272ull, 0x417b75dd584fea06ull,
        0x08a360c22a899e6cull, 0xfcab275a2754f618ull, 0xa2430e1998d97817ull, 0x564b498195041063ull,
        0x6d33d554487a7957ull, 0x993b92cc45a71123ull, 0xc7d3bb8ffa2a9f2cull, 0x33dbfc17f7f7f758ull,
        0x7a03e90885318332ull, 0x8e0bae9088eceb46ull, 0xd0e387d337616549ull, 0x24ebc04b3abc0d3dull,
        0x4353adedd2ed8d9dull, 0xb75bea75df30e5e9ull, 0xe9b3c33660bd6be6ull, 0x1dbb84ae6d600392ull,
        0x546391b11fa677f8ull, 0xa06bd629127b1f8cull, 0xfe83ff6aadf69183ull, 0x0a8bb8f2a02bf9f7ull,
        0x8872c6c1170a43ebull, 0x7c7a81591ad72b9full, 0x2292a81aa55aa590ull, 0xd69aef82a887cde4ull,
        0x9f42fa9dda41b98eull, 0x6b4abd05d79cd1faull, 0x35a2944668115ff5ull, 0xc1aad3de65cc3781ull,
        0xa612be788d9db721ull, 0x521af9e08040df55ull, 0x0cf2d0a33fcd515aull, 0xf8fa973b3210392eull,
        0xb122822440d64d44ull, 0x452ac5bc4d0b2530ull, 0x1bc2ecfff286ab3full, 0xefcaab67ff5bc34bull,
        0xd4b237b22225aa7full, 0x20ba702a2ff8c20bull, 0x7e52596990754c04ull, 0x8a5a1ef19da82470ull,
        0xc3820beeef6e501aull, 0x378a4c76e2b3386eull, 0x696265355d3eb661ull, 0x9d6a22ad50e3de15ull,
        0xfad24f0bb8b25eb5ull, 0x0eda0893b56f36c1ull, 0x503221d00ae2b8ceull, 0xa43a6648073fd0baull,
        0xede2735775f9a4d0ull, 0x19ea34cf7824cca4ull, 0x47021d8cc7a942abull, 0xb30a5a14ca742adfull,
        0x63e6484efaab2186ull, 0x97ee0fd6f77649f2ull, 0xc906269548fbc7fdull, 0x3d0e610d4526af89ull,
        0x74d6741237e0dbe3ull, 0x80de338a3a3db397ull, 0xde361ac985b03d98ull, 0x2a3e5d51886d55ecull,
        0x4d8630f7603cd54cull, 0xb98e776f6de1bd38ull, 0xe7665e2cd26c3337ull, 0x136e19b4dfb15b43ull,
        0x5ab60cabad772f29ull, 0xaebe4b33a0aa475dull, 0xf05662701f27c952ull, 0x045e25e812faa126ull,
        0x3f26b93dcf84c812ull, 0xcb2efea5c259a066ull, 0x95c6d7e67dd42e69ull, 0x61ce907e7009461dull,
        0x2816856102cf3277ull, 0xdc1ec2f90f125a03ull, 0x82f6ebbab09fd40cull, 0x76feac22bd42bc78ull,
        0x1146c18455133cd8ull, 0xe54e861c58ce54acull, 0xbba6af5fe743daa3ull, 0x4faee8c7ea9eb2d7ull,
        0x0676fdd89858c6bdull, 0xf27eba409585aec9ull, 0xac9693032a0820c6ull, 0x589ed49b27d548b2ull,
        0xda67aaa890f4f2aeull, 0x2e6fed309d299adaull, 0x7087c47322a414d5ull, 0x848f83eb2f797ca1ull,
        0xcd5796f45dbf08cbull, 0x395fd16c506260bfull, 0x67b7f82fefefeeb0ull, 0x93bfbfb7e23286c4ull,
        0xf407d2110a630664ull, 0x000f958907be6e10ull, 0x5ee7bccab833e01full, 0xaaeffb52b5ee886bull,
        0xe337ee4dc728fc01ull, 0x173fa9d5caf59475ull, 0x49d7809675781a7aull, 0xbddfc70e78a5720eull,
        0x86a75bdba5db1b3aull, 0x72af1c43a806734eull, 0x2c473500178bfd41ull, 0xd84f72981a569535ull,
        0x919767876890e15full, 0x659f201f654d892bull, 0x3b77095cdac00724ull, 0xcf7f4ec4d71d6f50ull,
        0xa8c723623f4ceff0ull, 0x5ccf64fa32918784ull, 0x02274db98d1c098bull, 0xf62f0a2180c161ffull,
        0xbff71f3ef2071595ull, 0x4bff58a6ffda7de1ull, 0x151771e54057f3eeull, 0xe11f367d4d8a9b9aull,
        0x52156c6987feb145ull, 0xa61d2bf18a23d931ull, 0xf8f502b235ae573eull, 0x0cfd452a38733f4aull,
        0x452550354ab54b20ull, 0xb12d17ad47682354ull, 0xefc53eeef8e5ad5bull, 0x1bcd7976f538c52full,
        0x7c7514d01d69458full, 0x887d534810b42dfbull, 0xd6957a0baf39a3f4ull, 0x229d3d93a2e4cb80ull,
        0x6b45288cd022bfeaull, 0x9f4d6f14ddffd79eull, 0xc1a5465762725991ull, 0x35ad01cf6faf31e5ull,
        0x0ed59d1ab2d158d1ull, 0xfaddda82bf0c30a5ull, 0xa435f3c10081beaaull, 0x503db4590d5cd6deull,
        0x19e5a1467f9aa2b4ull, 0xedede6de7247cac0ull, 0xb305cf9dcdca44cfull, 0x470d8805c0172cbbull,
        0x20b5e5a32846ac1bull, 0xd4bda23b259bc46full, 0x8a558b789a164a60ull, 0x7e5dcce097cb2214ull,
        0x3785d9ffe50d567eull, 0xc38d9e67e8d03e0aull, 0x9d65b724575db005ull, 0x696df0bc5a80d871ull,
        0xeb948e8feda1626dull, 0x1f9cc917e07c0a19ull, 0x4174e0545ff18416ull, 0xb57ca7cc522cec62ull,
        0xfca4b2d320ea9808ull, 0x08acf54b2d37f07cull, 0x5644dc0892ba7e73ull, 0xa24c9b909f671607ull,
        0xc5f4f636773696a7ull, 0x31fcb1ae7aebfed3ull, 0x6f1498edc56670dcull, 0x9b1cdf75c8bb18a8ull,
        0xd2c4ca6aba7d6cc2ull, 0x26cc8df2b7a004b6ull, 0x7824a4b1082d8ab9ull, 0x8c2ce32905f0e2cdull,
        0xb7547ffcd88e8bf9ull, 0x435c3864d553e38dull, 0x1db411276ade6d82ull, 0xe9bc56bf670305f6ull,
        0xa06443a015c5719cull, 0x546c0438181819e8ull, 0x0a842d7ba79597e7ull, 0xfe8c6ae3aa48ff93ull,
        0x9934074542197f33ull, 0x6d3c40dd4fc41747ull, 0x33d4699ef0499948ull, 0xc7dc2e06fd94f13cull,
        0x8e043b198f528556ull, 0x7a0c7c81828fed22ull, 0x24e455c23d02632dull, 0xd0ec125a30df0b59ull,
    },
    {
        0x0000000000000000ull, 0xc7cc909df556430cull, 0xcd69c0d04346b08bull, 0x0aa5504db610f387ull,
        0xd823604b2f675785ull, 0x1feff0d6da311489ull, 0x154aa09b6c21e70eull, 0xd28630069977a402ull,
        0xf2b6217df7249999ull, 0x357ab1e00272da95ull, 0x3fdfe1adb4622912ull, 0xf813713041346a1eull,
        0x2a954136d843ce1cull, 0xed59d1ab2d158d10ull, 0xe7fc81e69b057e97ull, 0x2030117b6e533d9bull,
        0xa79ca31047a305a1ull, 0x6050338db2f546adull, 0x6af563c004e5b52aull, 0xad39f35df1b3f626ull,
        0x7fbfc35b68c45224ull, 0xb87353c69d921128ull, 0xb2d6038b2b82e2afull, 0x751a9316ded4a1a3ull,
        0x552a826db0879c38ull, 0x92e612f045d1df34ull, 0x984342bdf3c12cb3ull, 0x5f8fd22006976fbfull,
        0x8d09e2269fe0cbbdull, 0x4ac572bb6ab688b1ull, 0x406022f6dca67b36ull, 0x87acb26b29f0383aull,
        0x0dc9a7cb26ac3dd1ull, 0xca053756d3fa7eddull, 0xc0a0671b65ea8d5aull, 0x076cf78690bcce56ull,
        0xd5eac78009cb6a54ull, 0x1226571dfc9d2958ull, 0x188307504a8ddadfull, 0xdf4f97cdbfdb99d3ull,
        0xff7f86b6d188a448ull, 0x38b3162b24dee744ull, 0x3216466692ce14c3ull, 0xf5dad6fb679857cfull,
        0x275ce6fdfeeff3cdull, 0xe09076600bb9b0c1ull, 0xea35262dbda94346ull, 0x2df9b6b048ff004aull,
        0xaa5504db610f3870ull, 0x6d99944694597b7cull, 0x673cc40b224988fbull, 0xa0f05496d71fcbf7ull,
        0x727664904e686ff5ull, 0xb5baf40dbb3e2cf9ull, 0xbf1fa4400d2edf7eull, 0x78d334ddf8789c72ull,
        0x58e325a6962ba1e9ull, 0x9f2fb53b637de2e5ull, 0x958ae576d56d1162ull, 0x524675eb203b526eull,
        0x80c045edb94cf66cull, 0x470cd5704c1ab560ull, 0x4da9853dfa0a46e7ull, 0x8a6515a00f5c05ebull,
        0x1b934f964d587ba2ull, 0xdc5fdf0bb80e38aeull, 0xd6fa8f460e1ecb29ull, 0x11361fdbfb488825ull,
        0xc3b02fdd623f2c27ull, 0x047cbf4097696f2bull, 0x0ed9ef0d21799cacull, 0xc9157f90d42fdfa0ull,
        0xe9256eebba7ce23bull, 0x2ee9fe764f2aa137ull, 0x244cae3bf93a52b0ull, 0xe3803ea60c6c11bcull,
        0x31060ea0951bb5beull, 0xf6ca9e3d604df6b2ull, 0xfc6fce70d65d0535ull, 0x3ba35eed230b4639ull,
        0xbc0fec860afb7e03ull, 0x7bc37c1bffad3d0full, 0x71662c5649bdce88ull, 0xb6aabccbbceb8d84ull,
        0x642c8ccd259c2986ull, 0xa3e01c50d0ca6a8aull, 0xa9454c1d66da990dull, 0x6e89dc80938cda01ull,
        0x4eb9cdfbfddfe79aull, 0x89755d660889a496ull, 0x83d00d2bbe995711ull, 0x441c9db64bcf141dull,
        0x969aadb0d2b8b01full, 0x51563d2d27eef313ull, 0x5bf36d6091fe0094ull, 0x9c3ffdfd64a84398ull,
        0x165ae85d6bf44673ull, 0xd19678c09ea2057full, 0xdb33288d28b2f6f8ull, 0x1cffb810dde4b5f4ull,
        0xce798816449311f6ull, 0x09b5188bb1c552faull, 0x031048c607d5a17dull, 0xc4dcd85bf283e271ull,
        0xe4ecc9209cd0dfeaull, 0x232059bd69869ce6ull, 0x298509f0df966f61ull, 0xee49996d2ac02c6dull,
        0x3ccfa96bb3b7886full, 0xfb0339f646e1cb63ull, 0xf1a669bbf0f138e4ull, 0x366af92605a77be8ull,
        0xb1c64b4d2c5743d2ull, 0x760adbd0d90100deull, 0x7caf8b9d6f11f359ull, 0xbb631b009a47b055ull,
        0x69e52b0603301457ull, 0xae29bb9bf666575bull, 0xa48cebd64076a4dcull, 0x63407b4bb520e7d0ull,
        0x43706a30db73da4bull, 0x84bcfaad2e259947ull, 0x8e19aae098356ac0ull, 0x49d53a7d6d6329ccull,
        0x9b530a7bf4148dceull, 0x5c9f9ae60142cec2ull, 0x563acaabb7523d45ull, 0x91f65a3642047e49ull,
        0x37269f2c9ab0f744ull, 0xf0ea0fb16fe6b448ull, 0xfa4f5ffcd9f647cfull, 0x3d83cf612ca004c3ull,
        0xef05ff67b5d7a0c1ull, 0x28c96ffa4081e3cdull, 0x226c3fb7f691104aull, 0xe5a0af2a03c75346ull,
        0xc590be516d946eddull, 0x025c2ecc98c22dd1ull, 0x08f97e812ed2de56ull, 0xcf35ee1cdb849d5aull,
        0x1db3de1a42f33958ull, 0xda7f4e87b7a57a54ull, 0xd0da1eca01b589d3ull, 0x17168e57f4e3cadfull,
        0x90ba3c3cdd13f2e5ull, 0x5776aca12845b1e9ull, 0x5dd3fcec9e55426eull, 0x9a1f6c716b030162ull,
        0x48995c77f274a560ull, 0x8f55ccea0722e66cull, 0x85f09ca7b13215ebull, 0x423c0c3a446456e7ull,
        0x620c1d412a376b7cull, 0xa5c08ddcdf612870ull, 0xaf65dd916971dbf7ull, 0x68a94d0c9c2798fbull,
        0xba2f7d0a05503cf9ull, 0x7de3ed97f0067ff5ull, 0x7746bdda46168c72ull, 0xb08a2d47b340cf7eull,
        0x3aef38e7bc1cca95ull, 0xfd23a87a494a8999ull, 0xf786f837ff5a7a1eull, 0x304a68aa0a0c3912ull,
        0xe2cc58ac937b9d10ull, 0x2500c831662dde1cull, 0x2fa5987cd03d2d9bull, 0xe86908e1256b6e97ull,
        0xc859199a4b38530cull, 0x0f958907be6e1000ull, 0x0530d94a087ee387ull, 0xc2fc49d7fd28a08bull,
        0x107a79d1645f0489ull, 0xd7b6e94c91094785ull, 0xdd13b9012719b402ull, 0x1adf299cd24ff70eull,
        0x9d739bf7fbbfcf34ull, 0x5abf0b6a0ee98c38ull, 0x501a5b27b8f97fbfull, 0x97d6cbba4daf3cb3ull,
        0x4550fbbcd4d898b1ull, 0x829c6b21218edbbdull, 0x88393b6c979e283aull, 0x4ff5abf162c86b36ull,
        0x6fc5ba8a0c9b56adull, 0xa8092a17f9cd15a1ull, 0xa2ac7a5a4fdde626ull, 0x6560eac7ba8ba52aull,
        0xb7e6dac123fc0128ull, 0x702a4a5cd6aa4224ull, 0x7a8f1a1160bab1a3ull, 0xbd438a8c95ecf2afull,
        0x2cb5d0bad7e88ce6ull, 0xeb79402722becfeaull, 0xe1dc106a94ae3c6dull, 0x261080f761f87f61ull,
        0xf496b0f1f88fdb63ull, 0x335a206c0dd9986full, 0x39ff7021bbc96be8ull, 0xfe33e0bc4e9f28e4ull,
        0xde03f1c720cc157full, 0x19cf615ad59a5673ull, 0x136a3117638aa5f4ull, 0xd4a6a18a96dce6f8ull,
        0x0620918c0fab42faull, 0xc1ec0111fafd01f6ull, 0xcb49515c4cedf271ull, 0x0c85c1c1b9bbb17dull,
        0x8b2973aa904b8947ull, 0x4ce5e337651dca4bull, 0x4640b37ad30d39ccull, 0x818c23e7265b7ac0ull,
        0x530a13e1bf2cdec2ull, 0x94c6837c4a7a9dceull, 0x9e63d331fc6a6e49ull, 0x59af43ac093c2d45ull,
        0x799f52d7676f10deull, 0xbe53c24a923953d2ull, 0xb4f692072429a055ull, 0x733a029ad17fe359ull,
        0xa1bc329c4808475bull, 0x6670a201bd5e0457ull, 0x6cd5f24c0b4ef7d0ull, 0xab1962d1fe18b4dcull,
        0x217c7771f144b137ull, 0xe6b0e7ec0412f23bull, 0xec15b7a1b20201bcull, 0x2bd9273c475442b0ull,
        0xf95f173ade23e6b2ull, 0x3e9387a72b75a5beull, 0x3436d7ea9d655639ull, 0xf3fa477768331535ull,
        0xd3ca560c066028aeull, 0x1406c691f3366ba2ull, 0x1ea396dc45269825ull, 0xd96f0641b070db29ull,
        0x0be9364729077f2bull, 0xcc25a6dadc513c27ull, 0xc680f6976a41cfa0ull, 0x014c660a9f178cacull,
        0x86e0d461b6e7b496ull, 0x412c44fc43b1f79aull, 0x4b8914b1f5a1041dull, 0x8c45842c00f74711ull,
        0x5ec3b42a9980e313ull, 0x990f24b76cd6a01full, 0x93aa74fadac65398ull, 0x5466e4672f901094ull,
        0x7456f51c41c32d0full, 0xb39a6581b4956e03ull, 0xb93f35cc02859d84ull, 0x7ef3a551f7d3de88ull,
        0xac7595576ea47a8aull, 0x6bb905ca9bf23986ull, 0x611c55872de2ca01ull, 0xa6d0c51ad8b4890dull,
    },
    {
        0x0000000000000000ull, 0x6e4d3e593561ee88ull, 0xdc9a7cb26ac3dd10ull, 0xb2d742eb5fa23398ull,
        0xfbc4188f7c6d8cb3ull, 0x958926d6490c623bull, 0x275e643d16ae51a3ull, 0x49135a6423cfbf2bull,
        0xb578d0f551312ff5ull, 0xdb35eeac6450c17dull, 0x69e2ac473bf2f2e5ull, 0x07af921e0e931c6dull,
        0x4ebcc87a2d5ca346ull, 0x20f1f623183d4dceull, 0x9226b4c8479f7e56ull, 0xfc6b8a9172fe90deull,
        0x280140010b886979ull, 0x464c7e583ee987f1ull, 0xf49b3cb3614bb469ull, 0x9ad602ea542a5ae1ull,
        0xd3c5588e77e5e5caull, 0xbd8866d742840b42ull, 0x0f5f243c1d2638daull, 0x61121a652847d652ull,
        0x9d7990f45ab9468cull, 0xf334aead6fd8a804ull, 0x41e3ec46307a9b9cull, 0x2faed21f051b7514ull,
        0x66bd887b26d4ca3full, 0x08f0b62213b524b7ull, 0xba27f4c94c17172full, 0xd46aca907976f9a7ull,
        0x500280021710d2f2ull, 0x3e4fbe5b22713c7aull, 0x8c98fcb07dd30fe2ull, 0xe2d5c2e948b2e16aull,
        0xabc6988d6b7d5e41ull, 0xc58ba6d45e1cb0c9ull, 0x775ce43f01be8351ull, 0x1911da6634df6dd9ull,
        0xe57a50f74621fd07ull, 0x8b376eae7340138full, 0x39e02c452ce22017ull, 0x57ad121c1983ce9full,
        0x1ebe48783a4c71b4ull, 0x70f376210f2d9f3cull, 0xc22434ca508faca4ull, 0xac690a9365ee422cull,
        0x7803c0031c98bb8bull, 0x164efe5a29f95503ull, 0xa499bcb1765b669bull, 0xcad482e8433a8813ull,
        0x83c7d88c60f53738ull, 0xed8ae6d55594d9b0ull, 0x5f5da43e0a36ea28ull, 0x31109a673f5704a0ull,
        0xcd7b10f64da9947eull, 0xa3362eaf78c87af6ull, 0x11e16c44276a496eull, 0x7fac521d120ba7e6ull,
        0x36bf087931c418cdull, 0x58f2362004a5f645ull, 0xea2574cb5b07c5ddull, 0x84684a926e662b55ull,
        0xa00500042e21a5e4ull, 0xce483e5d1b404b6cull, 0x7c9f7cb644e278f4ull, 0x12d242ef7183967cull,
        0x5bc1188b524c2957ull, 0x358c26d2672dc7dfull, 0x875b6439388ff447ull, 0xe9165a600dee1acfull,
        0x157dd0f17f108a11ull, 0x7b30eea84a716499ull, 0xc9e7ac4315d35701ull, 0xa7aa921a20b2b989ull,
        0xeeb9c87e037d06a2ull, 0x80f4f627361ce82aull, 0x3223b4cc69bedbb2ull, 0x5c6e8a955cdf353aull,
        0x8804400525a9cc9dull, 0xe6497e5c10c82215ull, 0x549e3cb74f6a118dull, 0x3ad302ee7a0bff05ull,
        0x73c0588a59c4402eull, 0x1d8d66d36ca5aea6ull, 0xaf5a243833079d3eull, 0xc1171a61066673b6ull,
        0x3d7c90f07498e368ull, 0x5331aea941f90de0ull, 0xe1e6ec421e5b3e78ull, 0x8fabd21b2b3ad0f0ull,
        0xc6b8887f08f56fdbull, 0xa8f5b6263d948153ull, 0x1a22f4cd6236b2cbull, 0x746fca9457575c43ull,
        0xf007800639317716ull, 0x9e4abe5f0c50999eull, 0x2c9dfcb453f2aa06ull, 0x42d0c2ed6693448eull,
        0x0bc39889455cfba5ull, 0x658ea6d0703d152dull, 0xd759e43b2f9f26b5ull, 0xb914da621afec83dull,
        0x457f50f3680058e3ull, 0x2b326eaa5d61b66bull, 0x99e52c4102c385f3ull, 0xf7a8121837a26b7bull,
        0xbebb487c146dd450ull, 0xd0f67625210c3ad8ull, 0x622134ce7eae0940ull, 0x0c6c0a974bcfe7c8ull,
        0xd806c00732b91e6full, 0xb64bfe5e07d8f0e7ull, 0x049cbcb5587ac37full, 0x6ad182ec6d1b2df7ull,
        0x23c2d8884ed492dcull, 0x4d8fe6d17bb57c54ull, 0xff58a43a24174fccull, 0x91159a631176a144ull,
        0x6d7e10f26388319aull, 0x03332eab56e9df12ull, 0xb1e46c40094bec8aull, 0xdfa952193c2a0202ull,
        0x96ba087d1fe5bd29ull, 0xf8f736242a8453a1ull, 0x4a2074cf75266039ull, 0x246d4a9640478eb1ull,
        0x02fae1e3f5a97d5bull, 0x6cb7dfbac0c893d3ull, 0xde609d519f6aa04bull, 0xb02da308aa0b4ec3ull,
        0xf93ef96c89c4f1e8ull, 0x9773c735bca51f60ull, 0x25a485dee3072cf8ull, 0x4be9bb87d666c270ull,
        0xb7823116a49852aeull, 0xd9cf0f4f91f9bc26ull, 0x6b184da4ce5b8fbeull, 0x055573fdfb3a6136ull,
        0x4c462999d8f5de1dull, 0x220b17c0ed943095ull, 0x90dc552bb236030dull, 0xfe916b728757ed85ull,
        0x2afba1e2fe211422ull, 0x44b69fbbcb40faaaull, 0xf661dd5094e2c932ull, 0x982ce309a18327baull,
        0xd13fb96d824c9891ull, 0xbf728734b72d7619ull, 0x0da5c5dfe88f4581ull, 0x63e8fb86ddeeab09ull,
        0x9f837117af103bd7ull, 0xf1ce4f4e9a71d55full, 0x43190da5c5d3e6c7ull, 0x2d5433fcf0b2084full,
        0x64476998d37db764ull, 0x0a0a57c1e61c59ecull, 0xb8dd152ab9be6a74ull, 0xd6902b738cdf84fcull,
        0x52f861e1e2b9afa9ull, 0x3cb55fb8d7d84121ull, 0x8e621d53887a72b9ull, 0xe02f230abd1b9c31ull,
        0xa93c796e9ed4231aull, 0xc7714737abb5cd92ull, 0x75a605dcf417fe0aull, 0x1beb3b85c1761082ull,
        0xe780b114b388805cull, 0x89cd8f4d86e96ed4ull, 0x3b1acda6d94b5d4cull, 0x5557f3ffec2ab3c4ull,
        0x1c44a99bcfe50cefull, 0x720997c2fa84e267ull, 0xc0ded529a526d1ffull, 0xae93eb7090473f77ull,
        0x7af921e0e931c6d0ull, 0x14b41fb9dc502858ull, 0xa6635d5283f21bc0ull, 0xc82e630bb693f548ull,
        0x813d396f955c4a63ull, 0xef700736a03da4ebull, 0x5da745ddff9f9773ull, 0x33ea7b84cafe79fbull,
        0xcf81f115b800e925ull, 0xa1cccf4c8d6107adull, 0x131b8da7d2c33435ull, 0x7d56b3fee7a2dabdull,
        0x3445e99ac46d6596ull, 0x5a08d7c3f10c8b1eull, 0xe8df9528aeaeb886ull, 0x8692ab719bcf560eull,
        0xa2ffe1e7db88d8bfull, 0xccb2dfbeeee93637ull, 0x7e659d55b14b05afull, 0x1028a30c842aeb27ull,
        0x593bf968a7e5540cull, 0x3776c7319284ba84ull, 0x85a185dacd26891cull, 0xebecbb83f8476794ull,
        0x178731128ab9f74aull, 0x79ca0f4bbfd819c2ull, 0xcb1d4da0e07a2a5aull, 0xa55073f9d51bc4d2ull,
        0xec43299df6d47bf9ull, 0x820e17c4c3b59571ull, 0x30d9552f9c17a6e9ull, 0x5e946b76a9764861ull,
        0x8afea1e6d000b1c6ull, 0xe4b39fbfe5615f4eull, 0x5664dd54bac36cd6ull, 0x3829e30d8fa2825eull,
        0x713ab969ac6d3d75ull, 0x1f778730990cd3fdull, 0xada0c5dbc6aee065ull, 0xc3edfb82f3cf0eedull,
        0x3f86711381319e33ull, 0x51cb4f4ab45070bbull, 0xe31c0da1ebf24323ull, 0x8d5133f8de93adabull,
        0xc442699cfd5c1280ull, 0xaa0f57c5c83dfc08ull, 0x18d8152e979fcf90ull, 0x76952b77a2fe2118ull,
        0xf2fd61e5cc980a4dull, 0x9cb05fbcf9f9e4c5ull, 0x2e671d57a65bd75dull, 0x402a230e933a39d5ull,
        0x0939796ab0f586feull, 0x6774473385946876ull, 0xd5a305d8da365beeull, 0xbbee3b81ef57b566ull,
        0x4785b1109da925b8ull, 0x29c88f49a8c8cb30ull, 0x9b1fcda2f76af8a8ull, 0xf552f3fbc20b1620ull,
        0xbc41a99fe1c4a90bull, 0xd20c97c6d4a54783ull, 0x60dbd52d8b07741bull, 0x0e96eb74be669a93ull,
        0xdafc21e4c7106334ull, 0xb4b11fbdf2718dbcull, 0x06665d56add3be24ull, 0x682b630f98b250acull,
        0x2138396bbb7def87ull, 0x4f7507328e1c010full, 0xfda245d9d1be3297ull, 0x93ef7b80e4dfdc1full,
        0x6f84f11196214cc1ull, 0x01c9cf48a340a249ull, 0xb31e8da3fce291d1ull, 0xdd53b3fac9837f59ull,
        0x9440e99eea4cc072ull, 0xfa0dd7c7df2d2efaull, 0x48da952c808f1d62ull, 0x2697ab75b5eef3eaull,
    },
};

// Slice-by-8, same result as byte by byte
static uint64_t tek_crc64(uint64_t length, const uint8_t* data) {
    uint64_t crc = 0;
    for (; length >= 8; length -= 8, data += 8) {
        crc = TEK_CRC64_TABLE[7][(uint8_t)(crc >> 56) ^ data[0]] ^ TEK_CRC64_TABLE[6][(uint8_t)(crc >> 48) ^ data[1]]
            ^ TEK_CRC64_TABLE[5][(uint8_t)(crc >> 40) ^ data[2]] ^ TEK_CRC64_TABLE[4][(uint8_t)(crc >> 32) ^ data[3]]
            ^ TEK_CRC64_TABLE[3][(uint8_t)(crc >> 24) ^ data[4]] ^ TEK_CRC64_TABLE[2][(uint8_t)(crc >> 16) ^ data[5]]
            ^ TEK_CRC64_TABLE[1][(uint8_t)(crc >>  8) ^ data[6]] ^ TEK_CRC64_TABLE[0][(uint8_t)(crc >>  0) ^ data[7]];
    }
    for (uint64_t i = 0; i < length; ++i) {
        crc = (crc << 8) ^ TEK_CRC64_TABLE[0][(uint8_t)(crc >> 56) ^ data[i]];
    }
    return crc;
}

// ===========================
// Helpers

// Align up to a power of two. No overflow check
static inline uint64_t tek_align(uint64_t x, uint64_t alignment) {
    return (x + (alignment - 1)) & ~(alignment - 1);
}

// Spec: chunk alignment depends only on data type
static inline uint64_t tek_chunk_alignment(uint32_t type) {
    return type == (uint32_t)tek_type_binary ? TEK_BINARY_ALIGN : TEK_ALIGN;
}

// Overflow-checked a + b. Returns 0 on overflow
static inline int tek_add_u64_checked(uint64_t a, uint64_t b, uint64_t* out) {
    if (a > UINT64_MAX - b) return 0;
    *out = a + b;
    return 1;
}

// Overflow-checked align up to a power of two. Returns 0 on overflow
static inline int tek_align_checked(uint64_t x, uint64_t alignment, uint64_t* out) {
    uint64_t sum;
    if (!tek_add_u64_checked(x, alignment - 1, &sum)) return 0;
    *out = sum & ~(alignment - 1);
    return 1;
}

// Checks every byte is in the spec's allowed ASCII range [32-126]
static int tek_is_valid_ascii(const uint8_t* s, uint64_t length) {
    for (uint64_t i = 0; i < length; ++i) {
        if (s[i] < 32 || s[i] > 126) return 0;
    }
    return 1;
}

// Checks every byte is zero (padding)
static int tek_is_zero(const uint8_t* s, uint64_t length) {
    for (uint64_t i = 0; i < length; ++i) {
        if (s[i] != 0) return 0;
    }
    return 1;
}

// Checks [offset, offset + length) lies inside [0, total], without overflowing
static inline int tek_range_fits(uint64_t total, uint64_t offset, uint64_t length) {
    return offset <= total && length <= total - offset;
}

static inline int tek_is_valid_access(tek_access access) {
    return access == tek_access_make_copy
        || access == tek_access_read_unowned
        || access == tek_access_claim_ownership;
}

// Lexicographical name comparison
// < 0 means a first, 0 equal, > 0 means b first
static int tek_name_comp(uint8_t a_length, const uint8_t* a, uint8_t b_length, const uint8_t* b) {
    uint8_t min_length = a_length < b_length ? a_length : b_length;

    int cmp = memcmp(a, b, min_length);
    if (cmp != 0) return cmp;

    if (a_length < b_length) return -1;
    if (a_length > b_length) return 1;
    return 0;
}

// Frees memory the API was handed as const; it owns that memory, so dropping const is fine
static void tek_free_const(const void* memory) {
    free((void*)(uintptr_t)memory);
}

// ===========================
// Viewer

// Verification cache values
#define TEK_ENTRY_NOT_VERIFIED  0u
#define TEK_ENTRY_VALID         1u
#define TEK_ENTRY_MALFORMED     2u

struct tek_viewer {
    tek_access  access;         // Buffer access
    const void* buffer;         // File data buffer
    uint64_t    bytes;          // File data length
    uint32_t    entries;        // Entries count
    uint64_t    index_begin;    // Byte offset of index array from buffer begin
    uint64_t    names_begin;    // Byte offset of names array from buffer begin
    uint32_t    names_bytes;    // Names array size in bytes
    uint64_t    content_begin;  // Byte offset of content section from buffer begin
    uint64_t    content_bytes;  // Content section size in bytes
    atomic_uchar* verified;     // Verification cache, TEK_ENTRY_ value per entry. NULL if all were verified on creation
};

typedef struct tek_view_entry {
    uint32_t    name_offset;
    uint32_t    type;
    uint64_t    data_bytes;
    uint64_t    data_offset;
    uint64_t    checksum;
} tek_view_entry;

// With assumption entry exists
static inline tek_view_entry tek_view_read_index(const tek_viewer* view, uint32_t entry) {
    const uint8_t* p = (const uint8_t*)view->buffer + view->index_begin + (uint64_t)entry * TEK_ENTRY_BYTES;
    tek_view_entry out;
    out.name_offset = tek_read_u32(p + 0);
    out.type        = tek_read_u32(p + 4);
    out.data_bytes  = tek_read_u64(p + 8);
    out.data_offset = tek_read_u64(p + 16);
    out.checksum    = tek_read_u64(p + 24);
    return out;
}

// Gets entry's at index name
// Returns 0 on out-of-bounds (corrupt file), 1 on success
// With assumption entry exists
static inline int tek_view_get_entry_name(
    const tek_viewer* view, uint32_t entry, uint8_t* out_bytes, const char** out_ptr
) {
    tek_view_entry idx = tek_view_read_index(view, entry);
    if ((uint64_t)idx.name_offset >= view->names_bytes) return 0;

    const uint8_t* name_ptr = (const uint8_t*)view->buffer + view->names_begin + idx.name_offset;
    uint8_t length = name_ptr[0];
    if ((uint64_t)idx.name_offset + 1 + length > view->names_bytes) return 0;

    *out_bytes = length;
    *out_ptr = (const char*)(name_ptr + 1);
    return 1;
}

// Checks [data_offset, data_offset + data_bytes) is in content section bounds (overflow safe)
static inline int tek_data_in_content_bounds(const tek_viewer* view, uint64_t data_offset, uint64_t data_bytes) {
    return tek_range_fits(view->content_bytes, data_offset, data_bytes);
}

// Metadata checks of all entries, does not read the content section; Discard malformed files
static tek_status tek_validate_entries(const tek_viewer* view) {
    const uint8_t* buf = (const uint8_t*)view->buffer;

    // Name cursors to ensure names order
    uint64_t        name_cursor = 0;    // Expected offset of the next name (names are tightly packed)
    const uint8_t*  prev_name = NULL;   // Previous name, for strict ordering (=> sorted and unique)
    uint8_t         prev_length = 0;

    // Content cursor, relative to content begin. A zero-length chunk occupies no bytes
    uint64_t chunk_end = 0;             // End (exclusive) of the previous chunk, 0 before the first one

    for (uint32_t i = 0; i < view->entries; ++i) {
        tek_view_entry idx = tek_view_read_index(view, i);

        // Name
        if (idx.name_offset != name_cursor)     return tek_status_err_malformed_file;
        if (name_cursor >= view->names_bytes)   return tek_status_err_malformed_file;

        const uint8_t* name_ptr = buf + view->names_begin + name_cursor;
        uint8_t length = name_ptr[0];

        if (name_cursor + 1 + length > view->names_bytes) return tek_status_err_malformed_file;

        const uint8_t* name = name_ptr + 1;
        if (!tek_is_valid_ascii(name, length))                                      return tek_status_err_malformed_file;
        if (prev_name && tek_name_comp(prev_length, prev_name, length, name) >= 0)  return tek_status_err_malformed_file;
        prev_name = name; prev_length = length; name_cursor += 1u + length;

        // Ensure type and minimal type sizes
        if (idx.type > TEK_LAST_TYPE) return tek_status_err_malformed_file;
        switch ((tek_type)idx.type) {
        // Exactly 8 bytes
        case tek_type_int: case tek_type_float: {
            if (idx.data_bytes != 8) return tek_status_err_malformed_file;
        } break;
        // At most TEK_MAX_STRING bytes
        case tek_type_label: {
            if (idx.data_bytes > TEK_MAX_STRING) return tek_status_err_malformed_file;
        } break;
        // At least 8 bytes for uncompressed size
        case tek_type_binary_compressed: {
            if (idx.data_bytes < 8) return tek_status_err_malformed_file;
        } break;
        // No constraint
        case tek_type_binary: break;
        }

        // Content layout. chunk_end <= content_bytes <= UINT64_MAX - 64 (content begins at 64 or later), align cannot wrap
        if (idx.data_offset != tek_align(chunk_end, tek_chunk_alignment(idx.type))) return tek_status_err_malformed_file;
        if (!tek_data_in_content_bounds(view, idx.data_offset, idx.data_bytes)) return tek_status_err_malformed_file;
        chunk_end = idx.data_offset + idx.data_bytes; // Cannot overflow, bounds checked above
    }

    // Names section must be fully and exactly consumed
    if (name_cursor != view->names_bytes) return tek_status_err_malformed_file;

    // Content section must end exactly where the last chunk ends
    if (chunk_end != view->content_bytes) return tek_status_err_malformed_file;
    return tek_status_ok;
}

// Chunk checks of a single entry, with assumption entry exists and metadata checks passed
static tek_status tek_validate_chunk(const tek_viewer* view, uint32_t entry) {
    const uint8_t* content = (const uint8_t*)view->buffer + view->content_begin;
    tek_view_entry idx = tek_view_read_index(view, entry);

    // End (exclusive) of the previous chunk, 0 if there is none
    uint64_t prev_end = 0;
    if (entry > 0) {
        tek_view_entry prev = tek_view_read_index(view, entry - 1);
        prev_end = prev.data_offset + prev.data_bytes;
    }

    // Checksum
    if (tek_crc64(idx.data_bytes, content + idx.data_offset) != idx.checksum) return tek_status_err_malformed_file;

    // Padding between previous chunk and this one must be zero
    if (!tek_is_zero(content + prev_end, idx.data_offset - prev_end)) return tek_status_err_malformed_file;

    // Check labels ASCII
    if (idx.type == tek_type_label) {
        if (!tek_is_valid_ascii(content + idx.data_offset, idx.data_bytes)) return tek_status_err_malformed_file;
    }
    return tek_status_ok;
}

tek_status tek_create_viewer(tek_viewer** target, const tek_viewer_create_info* info) {
    // Ensure arguments
    if (!target) return tek_status_err_null_pointer;

    *target = NULL;
    if (!info || !info->buffer) return tek_status_err_null_pointer;

    // An unknown access value would otherwise end up being free()d by tek_free_viewer
    if (!tek_is_valid_access(info->access)) return tek_status_err_invalid_argument;

    const uint8_t* buf  = (const uint8_t*)info->buffer;
    const uint64_t size = info->bytes;

    // Ensure magic value and version fit
    if (size < 16) return tek_status_err_malformed_file;

    // Ensure magic value
    if (memcmp(buf, TEK_MAGIC_VALUE, 8) != 0) return tek_status_err_malformed_file;

    // Version - only version 0 is implemented
    if (tek_read_u64(buf + 8) != 0) return tek_status_err_unknown_version;

    // Ensure header fits
    if (size < TEK_HEADER_BYTES) return tek_status_err_malformed_file;

    // Read sizing
    tek_viewer tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.access        = info->access;
    tmp.buffer        = info->buffer;
    tmp.bytes         = size;
    tmp.entries       = tek_read_u32(buf + 24);
    tmp.names_bytes   = tek_read_u32(buf + 28);
    tmp.content_bytes = tek_read_u64(buf + 32);

    // Spec: entries count is capped, bigger counts are malformed
    if (tmp.entries > TEK_MAX_ENTRIES) return tek_status_err_malformed_file;

    // Calculate section beginnings
    tmp.index_begin   = tek_align(TEK_HEADER_BYTES, TEK_ALIGN);
    tmp.names_begin   = tmp.index_begin + (uint64_t)tmp.entries * TEK_ENTRY_BYTES;
    tmp.content_begin = tek_align(tmp.names_begin + (uint64_t)tmp.names_bytes, TEK_BINARY_ALIGN);

    // Ensure sections fit, and the file ends exactly at the end of the content section
    if (!tek_range_fits(size, tmp.content_begin, tmp.content_bytes))    return tek_status_err_malformed_file;
    if (size != tmp.content_begin + tmp.content_bytes)                  return tek_status_err_malformed_file;

    // Ensure metadata checksum
    uint64_t current = tek_crc64(tmp.content_begin - TEK_CHECKED_BEGIN, buf + TEK_CHECKED_BEGIN);
    uint64_t stored  = tek_read_u64(buf + 16);
    if (current != stored) return tek_status_err_malformed_file;

    // Padding between names and content must be zero (gaps between chunks are checked with chunks)
    uint64_t names_end = tmp.names_begin + tmp.names_bytes;
    if (!tek_is_zero(buf + names_end, tmp.content_begin - names_end)) return tek_status_err_malformed_file;

    // Ensure names, index and content layout are consistent with the spec
    tek_status status = tek_validate_entries(&tmp);
    if (status != tek_status_ok) return status;

    // Ensure chunks, unless the user opted out. Then prepare the cache, zeroed so all entries are TEK_ENTRY_NOT_VERIFIED
    if (!info->skip_chunk_checks) {
        for (uint32_t i = 0; i < tmp.entries; ++i) {
            status = tek_validate_chunk(&tmp, i);
            if (status != tek_status_ok) return status;
        }
    }
    else if (tmp.entries > 0) {
        tmp.verified = (atomic_uchar*)calloc(tmp.entries, sizeof(atomic_uchar));
        if (!tmp.verified) return tek_status_err_allocation_failure;
    }

    // File is okay, publish the viewer
    tek_viewer* view = (tek_viewer*)malloc(sizeof(tek_viewer));
    if (!view) { free(tmp.verified); return tek_status_err_allocation_failure; }
    *view = tmp;

    // Copy file into viewer
    if (info->access == tek_access_make_copy) {
        void* copy = malloc((size_t)size);  // size >= TEK_HEADER_BYTES here
        if (!copy) { free(tmp.verified); free(view); return tek_status_err_allocation_failure; }
        memcpy(copy, info->buffer, (size_t)size);
        view->buffer = copy;
    }

    *target = view; return tek_status_ok;
}

void tek_free_viewer(tek_viewer* view) {
    if (!view) return;
    if (view->access != tek_access_read_unowned) tek_free_const(view->buffer);
    free(view->verified);
    free(view);
}

tek_status tek_viewer_verify_entry(tek_viewer* view, uint32_t entry) {
    if (!view)                  return tek_status_err_null_pointer;
    if (entry >= view->entries) return tek_status_err_no_entry;
    if (!view->verified)        return tek_status_ok;   // All entries were verified on creation

    // Relaxed order is enough: the result depends only on file bytes, which are never modified,
    // so threads verifying the same entry at once store the same value
    unsigned char state = atomic_load_explicit(&view->verified[entry], memory_order_relaxed);
    if (state == TEK_ENTRY_NOT_VERIFIED) {
        state = tek_validate_chunk(view, entry) == tek_status_ok ? TEK_ENTRY_VALID : TEK_ENTRY_MALFORMED;
        atomic_store_explicit(&view->verified[entry], state, memory_order_relaxed);
    }
    return state == TEK_ENTRY_VALID ? tek_status_ok : tek_status_err_malformed_file;
}

tek_status tek_viewer_query_entry_count(tek_viewer* view, uint32_t* count) {
    if (!view || !count) return tek_status_err_null_pointer;
    *count = view->entries;
    return tek_status_ok;
}

tek_status tek_viewer_query_entry_type(tek_viewer* view, uint32_t entry, tek_type* out_type) {
    if (!view || !out_type)     return tek_status_err_null_pointer;
    if (entry >= view->entries) return tek_status_err_no_entry;
    tek_view_entry idx = tek_view_read_index(view, entry);
    if (idx.type > TEK_LAST_TYPE) return tek_status_err_malformed_file;
    *out_type = (tek_type)idx.type;
    return tek_status_ok;
}

tek_status tek_viewer_query_name(tek_viewer* view, uint32_t entry, uint8_t* out_bytes, const char** out_name) {
    if (!view || !out_bytes || !out_name)                           return tek_status_err_null_pointer;
    if (entry >= view->entries)                                     return tek_status_err_no_entry;
    if (!tek_view_get_entry_name(view, entry, out_bytes, out_name)) return tek_status_err_malformed_file;
    return tek_status_ok;
}

tek_status tek_viewer_find(tek_viewer* view, const char* name, uint32_t* out) {
    if (!view || !name || !out) return tek_status_err_null_pointer;

    size_t length = strlen(name);
    if (length > TEK_MAX_STRING) return tek_status_err_name_too_long;

    uint32_t lo = 0, hi = view->entries;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        const char* mid_name; uint8_t mid_len;

        if (!tek_view_get_entry_name(view, mid, &mid_len, &mid_name)) return tek_status_err_malformed_file;
        int cmp = tek_name_comp(mid_len, (const uint8_t*)mid_name, (uint8_t)length, (const uint8_t*)name);

        if (cmp == 0) {
            *out = mid;  return tek_status_ok;
        }

        if (cmp < 0) lo = mid + 1;
        else         hi = mid;
    }

    return tek_status_err_no_entry;
}

tek_status tek_viewer_get_as_int(tek_viewer* view, uint32_t entry, int64_t* out) {
    if (!view || !out)          return tek_status_err_null_pointer;
    if (entry >= view->entries) return tek_status_err_no_entry;

    tek_view_entry idx = tek_view_read_index(view, entry);
    if (idx.type != tek_type_int)   return tek_status_err_type_mismatch;
    if (idx.data_bytes != 8)        return tek_status_err_malformed_file;
    if (!tek_data_in_content_bounds(view, idx.data_offset, idx.data_bytes)) return tek_status_err_malformed_file;

    const uint8_t* p = (const uint8_t*)view->buffer + view->content_begin + idx.data_offset;
    *out = tek_read_i64(p); return tek_status_ok;
}

tek_status tek_viewer_get_as_float(tek_viewer* view, uint32_t entry, double* out) {
    if (!view || !out)          return tek_status_err_null_pointer;
    if (entry >= view->entries) return tek_status_err_no_entry;

    tek_view_entry idx = tek_view_read_index(view, entry);
    if (idx.type != tek_type_float) return tek_status_err_type_mismatch;
    if (idx.data_bytes != 8)        return tek_status_err_malformed_file;
    if (!tek_data_in_content_bounds(view, idx.data_offset, idx.data_bytes)) return tek_status_err_malformed_file;

    const uint8_t* p = (const uint8_t*)view->buffer + view->content_begin + idx.data_offset;
    *out = tek_read_double(p); return tek_status_ok;
}

tek_status tek_viewer_get_as_label(tek_viewer* view, uint32_t entry, uint8_t* out_bytes, const char** out_label) {
    if (!view || !out_bytes || !out_label)  return tek_status_err_null_pointer;
    if (entry >= view->entries)             return tek_status_err_no_entry;

    tek_view_entry idx = tek_view_read_index(view, entry);
    if (idx.type != tek_type_label)         return tek_status_err_type_mismatch;
    if (idx.data_bytes > TEK_MAX_STRING)    return tek_status_err_malformed_file;
    if (!tek_data_in_content_bounds(view, idx.data_offset, idx.data_bytes)) return tek_status_err_malformed_file;

    // Label characters were validated as ASCII [32-126] in tek_create_viewer, unless chunk checks were skipped
    *out_bytes = (uint8_t)idx.data_bytes;
    *out_label = (const char*)view->buffer + view->content_begin + idx.data_offset;
    return tek_status_ok;
}

tek_status tek_viewer_get_bytes(tek_viewer* view, uint32_t entry, uint64_t* out_bytes, const uint8_t** out_data) {
    if (!view || !out_bytes || !out_data)   return tek_status_err_null_pointer;
    if (entry >= view->entries)             return tek_status_err_no_entry;

    tek_view_entry idx = tek_view_read_index(view, entry);
    if (!tek_data_in_content_bounds(view, idx.data_offset, idx.data_bytes)) return tek_status_err_malformed_file;

    *out_bytes = idx.data_bytes;
    *out_data  = (const uint8_t*)view->buffer + view->content_begin + idx.data_offset;
    return tek_status_ok;
}

// Reads the uncompressed size prefix without decompressing anything
tek_status tek_viewer_get_uncompressed_size(tek_viewer* view, uint32_t entry, uint64_t* out_bytes) {
    if (!view || !out_bytes)                return tek_status_err_null_pointer;
    if (entry >= view->entries)             return tek_status_err_no_entry;

    tek_view_entry idx = tek_view_read_index(view, entry);
    if (idx.type != tek_type_binary_compressed) return tek_status_err_type_mismatch;
    if (!tek_data_in_content_bounds(view, idx.data_offset, idx.data_bytes)) return tek_status_err_malformed_file;
    if (idx.data_bytes < 8) return tek_status_err_malformed_file;

    const uint8_t* p = (const uint8_t*)view->buffer + view->content_begin + idx.data_offset;
    *out_bytes = tek_read_u64(p); return tek_status_ok;
}

// Window size of a zstd frame, as defined in RFC 8878. With assumption frame is standard and its header is complete
static uint64_t tek_zstd_window_size(const uint8_t* frame, uint64_t bytes) {
    // Single segment frames have no window descriptor, their window is the whole content
    int is_single_segment = (frame[4] >> 5) & 1;
    if (is_single_segment) return ZSTD_getFrameContentSize(frame, (size_t)bytes);

    uint64_t window_base = 1ull << (10 + (frame[5] >> 3));  // At most 2^41
    return window_base + (window_base / 8) * (frame[5] & 7u);
}

// Decompresses fresh into the caller-supplied buffer every call - result is never cached
tek_status tek_viewer_get_decompress(tek_viewer* view, uint32_t entry, uint64_t out_buf_size, void* out_buf) {
    if (!view || !out_buf)      return tek_status_err_null_pointer;
    if (entry >= view->entries) return tek_status_err_no_entry;

    tek_view_entry idx = tek_view_read_index(view, entry);
    if (idx.type != tek_type_binary_compressed) return tek_status_err_type_mismatch;
    if (!tek_data_in_content_bounds(view, idx.data_offset, idx.data_bytes)) return tek_status_err_malformed_file;
    if (idx.data_bytes < 8)                                                 return tek_status_err_malformed_file;

    const uint8_t* p = (const uint8_t*)view->buffer + view->content_begin + idx.data_offset;
    uint64_t uncompressed_size = tek_read_u64(p); const uint8_t* compressed_data = p + 8; uint64_t compressed_bytes = idx.data_bytes - 8;

    if (out_buf_size < uncompressed_size) return tek_status_err_buffer_too_small;   // Ensure out buffer size

    // Spec: exactly one standard ZSTD frame. Skippable and legacy frames are not allowed, and neither is
    // anything past the frame (ZSTD_decompress alone would accept concatenated and skippable frames)
    if (compressed_bytes < 4 || tek_read_u32(compressed_data) != TEK_ZSTD_MAGIC) return tek_status_err_malformed_file;
    size_t frame_size = ZSTD_findFrameCompressedSize(compressed_data, (size_t)compressed_bytes);
    if (ZSTD_isError(frame_size) || (uint64_t)frame_size != compressed_bytes) return tek_status_err_malformed_file;

    // Spec: no dictionary and limited window, ZSTD_decompress does not enforce the latter
    if (ZSTD_getDictID_fromFrame(compressed_data, (size_t)compressed_bytes) != 0)       return tek_status_err_malformed_file;
    if (tek_zstd_window_size(compressed_data, compressed_bytes) > TEK_ZSTD_MAX_WINDOW)  return tek_status_err_malformed_file;

    // Capacity is the declared uncompressed size, never more: nothing past it is ever written, even if the
    // caller's buffer is bigger and the stored size lies
    size_t written = ZSTD_decompress(out_buf, (size_t)uncompressed_size, compressed_data, (size_t)compressed_bytes);

    // Zstd allocates its context, running out of memory says nothing about the file
    if (ZSTD_getErrorCode(written) == ZSTD_error_memory_allocation) return tek_status_err_allocation_failure;

    // Check decompression succeeded and produced exactly the declared size
    if (ZSTD_isError(written) || (uint64_t)written != uncompressed_size) return tek_status_err_malformed_file;

    return tek_status_ok;
}

// ===========================
// Builder

typedef struct tek_builder_entry {
    uint8_t  name_length;
    uint8_t  name[TEK_MAX_STRING];
    tek_type type;
    union {
        int64_t as_int;
        double  as_float;
        struct {
            char        do_free;
            uint64_t    uncompressed;
            uint64_t    length;
            const void* begin;
        } as_bytes;
    } value;
} tek_builder_entry;

struct tek_builder {
    uint32_t            entries_count;
    uint32_t            entries_capacity;
    tek_builder_entry*  entries;
};

tek_status tek_create_builder(tek_builder** target) {
    if (!target) return tek_status_err_null_pointer;
    *target = (tek_builder*)calloc(1, sizeof(tek_builder));
    if (!(*target)) return tek_status_err_allocation_failure;
    return tek_status_ok;
}

static inline int tek_is_fixed_size_type(tek_type type) {
    if (type == tek_type_int || type == tek_type_float) return 1;
    return 0;
}

void tek_free_builder(tek_builder* builder) {
    if (!builder) return;
    for (uint32_t i = 0; i < builder->entries_count; i++) {
        tek_builder_entry* entry = &builder->entries[i];
        if (tek_is_fixed_size_type(entry->type))continue;
        if (!entry->value.as_bytes.do_free)     continue;
        tek_free_const(entry->value.as_bytes.begin);
    }
    free(builder->entries);
    free(builder);
}

// On failure nothing is claimed from the caller and the entry owns nothing
static inline tek_status tek_link_data(tek_builder_entry* entry, uint64_t bytes, const void* data, tek_access access) {
    switch (access) {
    case tek_access_claim_ownership: {
        entry->value.as_bytes.do_free = 1;
        entry->value.as_bytes.length  = bytes;
        entry->value.as_bytes.begin   = data;
    } break;
    case tek_access_read_unowned: {
        entry->value.as_bytes.do_free = 0;
        entry->value.as_bytes.length  = bytes;
        entry->value.as_bytes.begin   = data;
    } break;
    case tek_access_make_copy: {
        entry->value.as_bytes.length  = bytes;
        if (bytes == 0) {
            entry->value.as_bytes.do_free = 0;
            entry->value.as_bytes.begin   = NULL;
            break;
        }
        void* copy = malloc((size_t)bytes);
        if (!copy) return tek_status_err_allocation_failure;
        memcpy(copy, data, (size_t)bytes);
        entry->value.as_bytes.do_free = 1;
        entry->value.as_bytes.begin   = copy;
    } break;
    default: return tek_status_err_invalid_argument;    // Never leave the entry half-initialised
    }
    return tek_status_ok;
}

static inline tek_status tek_link_data_and_compress(tek_builder_entry* entry, uint64_t bytes, const void* data, int level) {
    if (level <= 0) level = ZSTD_CLEVEL_DEFAULT;

    size_t bound = ZSTD_compressBound((size_t)bytes);
    if (bound == 0 || ZSTD_isError(bound)) return tek_status_err_invalid_argument;  // Input too big for zstd

    void* compressed = malloc(bound);
    if (!compressed) {
        return tek_status_err_allocation_failure;
    }

    size_t compressed_size = ZSTD_compress(compressed, bound, data, (size_t)bytes, level);
    if (ZSTD_isError(compressed_size)) {
        free(compressed);
        return tek_status_err_allocation_failure;
    }

    void* tmp = realloc(compressed, compressed_size ? compressed_size : 1);
    if (tmp) compressed = tmp;

    entry->value.as_bytes.do_free      = 1;
    entry->value.as_bytes.uncompressed = bytes;
    entry->value.as_bytes.begin        = compressed;
    entry->value.as_bytes.length       = compressed_size;

    return tek_status_ok;
}

static inline tek_status tek_try_grow(tek_builder* builder, uint32_t new_capacity) {
    tek_builder_entry* new_entries = (tek_builder_entry*)realloc(builder->entries, (size_t)new_capacity * sizeof(tek_builder_entry));
    if (!new_entries) return tek_status_err_allocation_failure;
    builder->entries          = new_entries;
    builder->entries_capacity = new_capacity;
    return tek_status_ok;
}

static inline tek_status tek_reserve_entry(tek_builder* builder) {
    if (builder->entries_count >= TEK_MAX_ENTRIES) return tek_status_err_too_many_entries;   // Spec: up to TEK_MAX_ENTRIES inclusive
    if (builder->entries_count == builder->entries_capacity) {
        uint32_t ambitious_strategy = builder->entries_capacity ? builder->entries_capacity * 2 : 16;
        if (ambitious_strategy > TEK_MAX_ENTRIES) ambitious_strategy = TEK_MAX_ENTRIES;
        uint32_t minimal_strategy   = builder->entries_capacity + 1;
        if (tek_try_grow(builder, ambitious_strategy) == tek_status_ok) return tek_status_ok;
        if (tek_try_grow(builder, minimal_strategy)   == tek_status_ok) return tek_status_ok;
        return tek_status_err_allocation_failure;
    }
    return tek_status_ok;
}

// Validates the name, makes room for a new entry and fills the name and type.
// The slot is zeroed so no field is ever read uninitialised. The entry is not part of the builder until push_entry
static inline tek_status tek_prepare_entry(tek_builder* builder, const char* name, tek_type type) {
    size_t length = strlen(name);
    if (length > TEK_MAX_STRING)                            return tek_status_err_name_too_long;
    if (!tek_is_valid_ascii((const uint8_t*)name, length))  return tek_status_err_invalid_ascii;

    tek_status status = tek_reserve_entry(builder); if (status != tek_status_ok) return status;
    tek_builder_entry* entry = &builder->entries[builder->entries_count];
    memset(entry, 0, sizeof(*entry));
    memcpy(entry->name, name, length); entry->name_length = (uint8_t)length;
    entry->type = type; return tek_status_ok;
}

static inline void tek_push_entry(tek_builder* builder) {
    builder->entries_count++;
}

tek_status tek_builder_add_int(tek_builder* builder, const char* name, int64_t value) {
    if (!builder || !name) return tek_status_err_null_pointer;
    tek_status status = tek_prepare_entry(builder, name, tek_type_int);
    if (status) return status;
    builder->entries[builder->entries_count].value.as_int = value;
    tek_push_entry(builder); return tek_status_ok;
}

tek_status tek_builder_add_float(tek_builder* builder, const char* name, double value) {
    if (!builder || !name) return tek_status_err_null_pointer;
    tek_status status = tek_prepare_entry(builder, name, tek_type_float);
    if (status) return status;
    builder->entries[builder->entries_count].value.as_float = value;
    tek_push_entry(builder); return tek_status_ok;
}

tek_status tek_builder_add_label(tek_builder* builder, const char* name, const char* value, tek_access access) {
    if (!builder || !name || !value) return tek_status_err_null_pointer;
    size_t length = strlen(value); if (length > TEK_MAX_STRING) return tek_status_err_name_too_long;
    if (!tek_is_valid_ascii((const uint8_t*)value, length))    return tek_status_err_invalid_ascii;
    tek_status status = tek_prepare_entry(builder, name, tek_type_label); if (status) return status;
    status = tek_link_data(&builder->entries[builder->entries_count], length, value, access); if (status) return status;
    tek_push_entry(builder); return tek_status_ok;
}

tek_status tek_builder_add_binary(tek_builder* builder, const char* name, uint64_t bytes, const void* data, tek_access access) {
    if (!builder || !name || (!data && bytes != 0)) return tek_status_err_null_pointer;
    tek_status status = tek_prepare_entry(builder, name, tek_type_binary); if (status) return status;
    status = tek_link_data(&builder->entries[builder->entries_count], bytes, data, access); if (status) return status;
    tek_push_entry(builder); return tek_status_ok;
}

tek_status tek_builder_add_binary_compressed(tek_builder* builder, const char* name, uint64_t bytes, const void* data, int level) {
    if (!builder || !name || (!data && bytes != 0)) return tek_status_err_null_pointer;
    tek_status status = tek_prepare_entry(builder, name, tek_type_binary_compressed); if (status) return status;
    status = tek_link_data_and_compress(&builder->entries[builder->entries_count], bytes, data, level); if (status) return status;
    tek_push_entry(builder); return tek_status_ok;
}

// Lexicographical name comparison for qsort of builder entry objects
static int tek_name_comp_for_builder_entries(const void* a, const void* b) {
    const tek_builder_entry* entry_a = (const tek_builder_entry*)a;
    const tek_builder_entry* entry_b = (const tek_builder_entry*)b;
    return tek_name_comp(entry_a->name_length, entry_a->name, entry_b->name_length, entry_b->name);
}

// Get entry content size
static inline int tek_entry_data_bytes(const tek_builder_entry* entry, uint64_t* out) {
    switch (entry->type) {
    case tek_type_int:                  *out = 8;                               return 1;
    case tek_type_float:                *out = 8;                               return 1;
    case tek_type_label:                *out = entry->value.as_bytes.length;    return 1;
    case tek_type_binary:               *out = entry->value.as_bytes.length;    return 1;
    case tek_type_binary_compressed:    return tek_add_u64_checked(8, entry->value.as_bytes.length, out);
    } return 0; // unreachable
}

tek_status tek_builder_serialize(tek_builder* builder, void** out_buffer, uint64_t* out_bytes) {
    if (!builder || !out_buffer || !out_bytes) return tek_status_err_null_pointer;
    *out_buffer = NULL; *out_bytes = 0;

    // Spec: entries count is capped
    if (builder->entries_count > TEK_MAX_ENTRIES) return tek_status_err_too_many_entries;

    // Sort entries
    if (builder->entries_count > 1) {
        qsort(builder->entries, builder->entries_count, sizeof(tek_builder_entry), tek_name_comp_for_builder_entries);
    }

    // Ensure no names are equal, calculate names size, calculate content bytes
    // name_bytes cannot overflow: TEK_MAX_ENTRIES * 256 < 2^32
    // Sizes that do not fit in 64 bit are reported as allocation failure: such a file cannot be allocated anyway
    uint32_t name_bytes = 0; uint64_t content_bytes = 0;
    for (uint32_t i = 0; i < builder->entries_count; ++i) {
        const tek_builder_entry* curr = &builder->entries[i];
        name_bytes += 1u + curr->name_length;

        uint64_t data_bytes;

        // Spec: each chunk starts at alignment of its type
        uint64_t alignment = tek_chunk_alignment((uint32_t)curr->type);
        if (!tek_align_checked(content_bytes, alignment, &content_bytes))   return tek_status_err_allocation_failure;
        if (!tek_entry_data_bytes(curr, &data_bytes))                       return tek_status_err_allocation_failure;
        if (!tek_add_u64_checked(content_bytes, data_bytes, &content_bytes))return tek_status_err_allocation_failure;

        if (i == 0) continue;

        const tek_builder_entry* prev = &builder->entries[i - 1];
        if (prev->name_length == curr->name_length &&
            memcmp(prev->name, curr->name, prev->name_length) == 0) {
            return tek_status_err_duplicate_names;
        }
    }

    // Calculate section positions and required file size (header + index + names cannot overflow, < 2^33)
    uint64_t index_bytes   = (uint64_t)builder->entries_count * TEK_ENTRY_BYTES;
    uint64_t content_begin = tek_align((uint64_t)TEK_HEADER_BYTES + index_bytes + name_bytes, TEK_BINARY_ALIGN);
    uint64_t file_size;
    if (!tek_add_u64_checked(content_begin, content_bytes, &file_size))     return tek_status_err_allocation_failure;
    if (file_size > (uint64_t)SIZE_MAX)                                     return tek_status_err_allocation_failure;

    // Alloc with calloc to ensure padding bytes are 0-initialized
    uint8_t* result = (uint8_t*)calloc(1, (size_t)file_size);
    if (!result) return tek_status_err_allocation_failure;

    uint64_t position = 0;

    // Write header
    tek_write_bytes(result, &position, TEK_MAGIC_VALUE, 8);
    tek_write_u64(result,  &position, 0); // Version
    tek_write_u64(result,  &position, 0); // Metadata checksum, filled in at the end
    tek_write_u32(result,  &position, builder->entries_count);
    tek_write_u32(result,  &position, name_bytes);
    tek_write_u64(result,  &position, content_bytes);

    // Write index
    uint32_t name_offset = 0;
    uint64_t data_offset = 0;

    for (uint32_t i = 0; i < builder->entries_count; ++i) {
        const tek_builder_entry* entry = &builder->entries[i];
        uint64_t data_bytes = 0; tek_entry_data_bytes(entry, &data_bytes);  // Cannot fail, checked above
        data_offset = tek_align(data_offset, tek_chunk_alignment((uint32_t)entry->type)); // Spec: alignment of its type

        tek_write_u32(result, &position, name_offset);
        tek_write_u32(result, &position, (uint32_t)entry->type);
        tek_write_u64(result, &position, data_bytes);   // Real length, a zero-length entry stays 0
        tek_write_u64(result, &position, data_offset);
        tek_write_u64(result, &position, 0);            // Chunk checksum, filled in with the content

        name_offset += 1u + entry->name_length;
        data_offset += data_bytes;
    }

    // Write names
    for (uint32_t i = 0; i < builder->entries_count; ++i) {
        const tek_builder_entry* entry = &builder->entries[i];
        tek_write_bytes(result, &position, &entry->name_length, 1);
        tek_write_bytes(result, &position, entry->name, entry->name_length);
    }

    // Write content, and fill in checksums in the index
    position = content_begin;
    for (uint32_t i = 0; i < builder->entries_count; ++i) {
        const tek_builder_entry* entry = &builder->entries[i];
        position = tek_align(position, tek_chunk_alignment((uint32_t)entry->type)); // Spec: alignment of its type
        uint64_t chunk_begin = position;
        switch (entry->type) {
        case tek_type_int: {
            tek_write_i64(result, &position, entry->value.as_int);
        } break;
        case tek_type_float: {
            tek_write_double(result, &position, entry->value.as_float);
        } break;
        case tek_type_label: case tek_type_binary: {
            tek_write_bytes(result, &position, entry->value.as_bytes.begin, entry->value.as_bytes.length);
        } break;
        case tek_type_binary_compressed: {
            tek_write_u64  (result, &position, entry->value.as_bytes.uncompressed);
            tek_write_bytes(result, &position, entry->value.as_bytes.begin, entry->value.as_bytes.length);
        } break;
        }

        // Checksum is the last field of the index entry
        uint64_t chunk_checksum_position = TEK_HEADER_BYTES + ((uint64_t)i + 1) * TEK_ENTRY_BYTES - 8;
        tek_write_u64(result, &chunk_checksum_position, tek_crc64(position - chunk_begin, result + chunk_begin));
    }

    // Fill in metadata checksum, the index is complete now
    uint64_t checksum_position = 16;
    tek_write_u64(result, &checksum_position, tek_crc64(content_begin - TEK_CHECKED_BEGIN, result + TEK_CHECKED_BEGIN));

    // Return
    *out_buffer = result;
    *out_bytes  = file_size;
    return tek_status_ok;
}

#endif // TEKA_IMPL
