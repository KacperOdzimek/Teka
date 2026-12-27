# Proofs

Proofs of [teka.h](../../include/teka/teka.h), made with [CBMC](https://github.com/diffblue/cbmc), a model checker for C. Unlike a test,
a proof covers all inputs within its limits. `teka.h` is proved as it is, it holds nothing related to the proofs.

## Running

The proofs run on Linux. They need CBMC 6 (checked with 6.6.0), `patch`, a C compiler, and zstd:

```
sudo apt install cbmc patch
```

Run from the repository root:

```
tests/proofs/run.sh
```

It takes about 80 seconds with 3 solvers at once. To run chosen proofs only, give a pattern: `tests/proofs/run.sh viewer`.

> A solver may need a lot of memory. Each one is limited to 3.5 GB, and the script runs only as many as fit in half of the
> available memory. Set `JOBS` to change their number, for example `JOBS=1 tests/proofs/run.sh`.

## What Is Proved

All proofs except `crc64` also check that there are no reads and writes out of bounds, no integer overflows (signed and
unsigned), no invalid pointers and no invalid shifts.

| Proof                 | Property                                                                                      | Limits |
| --------------------- | --------------------------------------------------------------------------------------------- | ------ |
| `viewer_create`       | Header, metadata checksum and padding follow the spec. On failure the target is `NULL`, nothing leaks, and ownership is not claimed | Files below 2^46 bytes |
| `viewer_entries`      | Accepted index and names follow the spec: positions are canonical, names are valid and strictly increase | Files below 2^46 bytes, any entries count |
| `viewer_chunk`        | A chunk is accepted exactly when its checksum, padding and label characters are valid          | As above |
| `viewer_find`         | A name is found exactly when it exists                                                        | Any entries count |
| `viewer_verify`       | The result is right on every call, whatever another thread left in the cache                  | None |
| `viewer_get_*`        | Reads and returned pointers are in bounds, even if only the header was validated              | Files below 2^46 bytes |
| `name_order`          | `tek_name_comp` gives the order from the spec                                                 | None |
| `helper_*`            | Little endian reads and writes and overflow checks are right, checks of whole buffers accept only valid ones | Buffers below 2^46 bytes |
| `crc64`               | `tek_crc64` gives the checksum from the spec                                                  | None |
| `builder_create`      | Failure is clean, free functions accept `NULL`                                                | None |
| `builder_reserve`     | Growth never overflows, and stops exactly at `16'777'215` entries                             | None |
| `builder_add_*`       | An entry is added only on success, ownership is right, nothing leaks when an allocation fails | Up to 2 operations, names and labels up to 3 characters, data up to 4 bytes |
| `builder_serialize`   | Writes are inside of the file, and its size is exact                                          | Up to 2 entries, data below 2^32 bytes each |

## What Is Not Proved

1. Zstd and the C library. They are assumed to work as documented, see [zstd_contracts.h](zstd_contracts.h)
2. That every valid file is accepted, and that the builder gives files the viewer accepts. [Unit tests](../unit_tests.c) and
    [sample files](../samples/README.md) check that
3. Absence of data races. `viewer_verify` proves only that any state of the cache gives the right result
4. The compiler, and platforms other than the one the proofs run on
5. That the proofs fit together. Each function is proved separately, and what one proof assumes is proved by another one.
    Comments in the proofs say by which, but no tool checks that

## How It Works

1. A proof is a `main` function that calls the tested one with *any* values (functions beginning with `nondet_`),
    and states what must be true with `__CPROVER_assert`
2. Functions proved elsewhere are replaced with their *contracts* (functions beginning with `contract_`). A contract checks
    that it is called correctly, and returns anything the function may return. The table in [run.sh](run.sh) lists them
3. Loops with no fixed limit are proved by induction. It needs *loop invariants*, which are added to a temporary copy of `teka.h` by
    [loop_contracts.patch](loop_contracts.patch). The script checks that nothing else differs
4. `g_index` is an entry index that nothing is assumed about. What is proved for this entry, is proved for every entry
5. Every proof ends with `REACHABLE`, a check that **must** fail. If it does not, the assumptions contradict each other and
    the proof would hold for any code. The script reports it as a failure
6. `crc64` does not use CBMC. It is an ordinary program, that checks every table value and every input bit, see [crc64.c](crc64.c)

## After Changing teka.h

1. Run the proofs
2. If `loop_contracts.patch` does not match, code near a loop was changed. Copy `teka.h`, add the contracts from the patch to
    the copy, correct them if the loop works differently, and save the output of `diff -u` as the new patch
3. If a counterexample was found, the script prints failed checks and the path of a log. To see values that break the code,
    run the command written in the log with `--trace --property <check>` added, for example `--property main.assertion.4`
4. A failed proof does not always mean a bug: a limit, a contract or an invariant may need an update too.
    A new limit must be written in the table above
