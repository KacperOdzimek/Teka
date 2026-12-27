// tek_create_builder and free functions: clean failure, no leaks, NULL is accepted
#include "proof.h"

int main(void) {
    __CPROVER_assert(tek_create_builder(NULL) == tek_status_err_null_pointer, "NULL target is reported");
    tek_free_builder(NULL);
    tek_free_viewer(NULL);

    tek_builder* builder = (tek_builder*)&builder;  // Must be reset to NULL on failure
    tek_status status = tek_create_builder(&builder);
    if (status != tek_status_ok) {
        __CPROVER_assert(status == tek_status_err_allocation_failure && builder == NULL, "NULL on failure");
        return 0;
    }
    __CPROVER_assert(builder->entries_count == 0 && builder->entries_capacity == 0 && !builder->entries, "builder is empty");
    REACHABLE(1);
    tek_free_builder(builder);
}
