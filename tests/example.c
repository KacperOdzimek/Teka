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
