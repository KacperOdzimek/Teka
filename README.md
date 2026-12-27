# Teka

Teka is a lightweight, minimalist binary archive format designed for efficient serialization and deserialization of large data blocks. It uses an indexed key-value structure to provide predictable, O(log n) lookup, with support for arbitrary binary data, and embedded compression.
Designed for minimal runtime overhead, Teka enables zero-copy reads and requires minimal application state, making it suitable for real-time applications and efficient binary storage.
Metadata and every entry have separate checksums, so big files can be opened without reading their contents, and verified entry by entry. Binary data is aligned to 64 bytes, so it can be used in place.

# Example

```c
#define TEKA_IMPL
#include "teka/teka.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    // Build a document
    tek_builder* b; tek_create_builder(&b);
    tek_builder_add_int(b, "score", 1337);
    tek_builder_add_label(b, "title", "Hello Teka", tek_access_read_unowned);

    void* file; uint64_t bytes;
    tek_builder_serialize(b, &file, &bytes); // Serialize file (possibly for file disc write)
    tek_free_builder(b);

    // Open a zero-copy view over the serialized buffer
    tek_viewer* v; tek_create_viewer(&v, &(tek_viewer_create_info){
        .access = tek_access_claim_ownership,
        .buffer = file,
        .bytes  = bytes,
    });

    // Read entry
    uint32_t entry; if (tek_viewer_find(v, "title", &entry) == tek_status_ok) {
        uint8_t len; const char* text;
        tek_viewer_get_as_label(v, entry, &len, &text);
        printf("%.*s\n", (int)len, (const char*)text);  // Prints: Hello Teka
    }

    tek_free_viewer(v);
}
```

By default the viewer validates the whole file on creation. For big files, set ``.skip_chunk_checks = 1`` to read only metadata, and verify just the entries you need:

```c
if (tek_viewer_verify_entry(v, entry) == tek_status_ok) { /* Entry is valid, the result is cached */ }
```

# Contents

This repository contains teka standard documents in ``formats`` folder, a C11 single-header-library for teka read/write inside ``include/teka``, and sample files for testing other implementations inside ``tests/samples``.

# Building

Teka viewer/builder library is implemented as a single-header-library. To build it, in a .c file include:
```
#define TEKA_IMPL
#include "teka/teka.h"
```
Preferably use an empty file, to avoid naming collision.

The library requires a C11 compiler (`-std=c11` or newer). C++ is not supported.

Teka depends on the Zstandard (Zstd) compression library. Version ``1.5.5`` or newer is required, Teka does not compile with older ones. https://github.com/facebook/zstd

> Packages in some distributions are too old, for example Debian 12 (``1.5.4``) and Ubuntu 22.04 (``1.4.8``). There you must install zstd from another source.

When compiling your application, ensure the Zstandard headers are available in your include path and the library is linked.

# Testing

Run from the repository root:

```
cc -std=c11 -Wall -Wextra -pedantic -Iinclude tests/unit_tests.c -lzstd -o unit_tests && ./unit_tests
```

# Portability

Format uses uint64 for data sizes - which practically discards 32bit systems.
The implementation also does not allow 32 bit systems, and requires C11 atomics.
Also implementation does not support machines that use ``double`` standard other than ``IEEE 754 binary64.``

# Versions

| Index | Markdown Document | Changes | Implementations |
| - | - | - | - |
| 0 | [Format Version 0](formats/V0.md) | First Version | [C11 API](include/teka/teka.h)

## License

This project is licensed under MIT License. See [LICENSE.md](LICENSE.md).

## Zstandard license

This project uses Zstandard (zstd) under the BSD 3-Clause License. The library is not included in this repository.
Copyright (c) Meta Platforms, Inc. and affiliates.
Zstandard: https://github.com/facebook/zstd

If you distribute an application together with zstd (linked statically, or as a bundled shared library), you must include the zstd copyright notice and license text with it, for example in a third-party licenses file. See the ``LICENSE`` file in the zstd repository.
