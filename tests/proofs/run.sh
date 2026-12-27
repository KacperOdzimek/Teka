#!/bin/bash
#
# Proves properties of include/teka/teka.h, see README.md
#
# Usage: tests/proofs/run.sh [pattern]     runs proofs with names matching the pattern (bash regex), all by default
#
# Environment:
#   TEKA_INCLUDE    directory with teka/teka.h to prove, the one from this repository by default
#   JOBS            solvers run at once, by default as many as fit in half of the available memory
#   TIMEOUT         seconds for a single proof, 300 by default

set -u
PROOFS=$(cd "$(dirname "$0")" && pwd)
TEKA_INCLUDE=$(cd "${TEKA_INCLUDE:-$PROOFS/../../include}" && pwd) || exit 1
TIMEOUT=${TIMEOUT:-300}
PATTERN=${1:-.}

# A solver may use all memory of the machine, so each one has a limit
MEMORY_LIMIT_KB=3670016

READS="tek_read_u32 tek_read_u64 tek_read_i64 tek_read_double"
WRITES="tek_write_u32 tek_write_u64 tek_write_i64 tek_write_double tek_write_bytes"
ADD_CONTRACTS="memcpy memset"
ADD_OPTIONS="--unwind 5 --memory-leak-check --no-malloc-may-fail"

# name | file | defines | loops | functions replaced with contracts | cbmc options
# loops:        unwind     - loops are unrolled, CBMC checks that the limit is enough
#               contracts  - loops are proved by induction for any number of steps, see loop_contracts.patch
# functions:    x is replaced with contract_x, x:y is replaced with y
TABLE="
name_order                | name_order.c        |                                       | unwind    |                                                      | --unwind 256
builder_serialize         | builder_serialize.c | -DMAX_ENTRIES=2 -DDATA_BITS=32        | unwind    | $WRITES tek_crc64 calloc qsort memcmp                | --unwind 3
helper_crc64_bounds       | helper_loops.c      | -DLOOP=loop_crc64                     | contracts |                                                      |
helper_is_zero            | helper_loops.c      | -DLOOP=loop_is_zero                   | contracts |                                                      |
helper_is_valid_ascii     | helper_loops.c      | -DLOOP=loop_is_valid_ascii            | contracts |                                                      |
helper_values             | helpers.c           |                                       | unwind    |                                                      | --unwind 9
viewer_create             | viewer_create.c     |                                       | contracts | tek_validate_entries tek_validate_chunk tek_crc64 tek_is_zero | --unwind 9 --memory-leak-check
viewer_entries            | viewer_entries.c    |                                       | contracts | tek_view_read_index tek_is_valid_ascii tek_name_comp |
viewer_chunk              | viewer_chunk.c      |                                       | unwind    | tek_view_read_index tek_is_valid_ascii tek_crc64 tek_is_zero |
viewer_find               | viewer_find.c       |                                       | contracts | strlen tek_view_get_entry_name tek_name_comp:contract_tek_name_comp_sorted |
viewer_verify             | viewer_verify.c     |                                       | unwind    | tek_validate_chunk                                   |
viewer_get_info           | viewer_get.c        | -DGETTER=get_info                     | unwind    | $READS                                               |
viewer_get_number         | viewer_get.c        | -DGETTER=get_number                   | unwind    | $READS                                               |
viewer_get_label          | viewer_get.c        | -DGETTER=get_label                    | unwind    | $READS                                               |
viewer_get_bytes          | viewer_get.c        | -DGETTER=get_bytes                    | unwind    | $READS                                               |
viewer_get_size           | viewer_get.c        | -DGETTER=get_uncompressed_size        | unwind    | $READS                                               |
viewer_get_decompress     | viewer_get.c        | -DGETTER=get_decompress               | unwind    | $READS                                               |
builder_create            | builder_create.c    |                                       | unwind    |                                                      | --memory-leak-check
builder_reserve           | builder_reserve.c   |                                       | unwind    | realloc                                              |
builder_add_int           | builder_add.c       | -DFIRST=add_int -DSECOND=add_none     | unwind    | $ADD_CONTRACTS                                       | $ADD_OPTIONS
builder_add_float         | builder_add.c       | -DFIRST=add_float -DSECOND=add_none   | unwind    | $ADD_CONTRACTS                                       | $ADD_OPTIONS
builder_add_label         | builder_add.c       | -DFIRST=add_label -DSECOND=add_none   | unwind    | $ADD_CONTRACTS                                       | $ADD_OPTIONS
builder_add_binary        | builder_add.c       | -DFIRST=add_binary -DSECOND=add_none  | unwind    | $ADD_CONTRACTS                                       | $ADD_OPTIONS
builder_add_compressed    | builder_add.c       | -DFIRST=add_compressed -DSECOND=add_none      | unwind | $ADD_CONTRACTS                                  | $ADD_OPTIONS
builder_add_label_binary  | builder_add.c       | -DFIRST=add_label -DSECOND=add_binary         | unwind | $ADD_CONTRACTS                                  | $ADD_OPTIONS
builder_add_binary_compressed | builder_add.c   | -DFIRST=add_binary -DSECOND=add_compressed    | unwind | $ADD_CONTRACTS                                  | $ADD_OPTIONS
builder_add_compressed_label  | builder_add.c   | -DFIRST=add_compressed -DSECOND=add_label     | unwind | $ADD_CONTRACTS                                  | $ADD_OPTIONS
"

CHECKS="--bounds-check --pointer-check --pointer-overflow-check --signed-overflow-check --unsigned-overflow-check
    --undefined-shift-check --div-by-zero-check --unwinding-assertions --object-bits 10"

# ===========================
# Single proof

fail() {
    echo "FAILED  $1: $2"
    grep -E 'FAILURE$' "$WORK/$1.log" | grep -v 'REACHABLE: FAILURE$' | head -5 | sed 's/^/        /'
    exit 1
}

# Args: name file defines loops functions options
prove() {
    local name=$1 file=$2 defines=$3 loops=$4 functions=$5 options=$6
    local log=$WORK/$name.log program=$WORK/$name.gb include=$TEKA_INCLUDE begin=$SECONDS function
    ulimit -v "$MEMORY_LIMIT_KB"

    if [ "$loops" = contracts ]; then include=$WORK/include; fi
    goto-cc -std=c11 -I"$include" -I"$PROOFS" $defines "$PROOFS/$file" -o "$program" >"$log" 2>&1 || fail "$name" "does not compile, see $log"

    local steps=()
    for function in $functions; do
        case $function in
            *:*) steps+=(--replace-calls "$function") ;;
            *)   steps+=(--replace-calls "$function:contract_$function") ;;
        esac
    done
    if [ ${#steps[@]} -gt 0 ]; then
        goto-instrument "${steps[@]}" "$program" "$program" >>"$log" 2>&1 || fail "$name" "cannot use contracts, see $log"
    fi
    if [ "$loops" = contracts ]; then
        goto-instrument --dfcc main --apply-loop-contracts "$program" "$program" >>"$log" 2>&1 || fail "$name" "cannot use loop contracts, see $log"
    fi

    # Functions without loops still need a limit, as the C library has some
    case $options in *--unwind*) ;; *) options="--unwind 2 $options" ;; esac
    echo "Command: cbmc $program" $CHECKS $options >>"$log"
    timeout "$TIMEOUT" cbmc "$program" $CHECKS $options >>"$log" 2>&1
    local result=$?

    # 0 is all checks passed, 10 is some failed, anything else is no result
    case $result in
        0)   fail "$name" "end of the proof is not reachable, so it proves nothing" ;;
        10)  ;;
        124) fail "$name" "no result in $TIMEOUT seconds" ;;
        *)   fail "$name" "no result, cbmc returned $result, see $log" ;;
    esac

    # Exactly the REACHABLE check must fail
    local failures; failures=$(grep -cE 'FAILURE$' "$log")
    if [ "$failures" != 1 ] || ! grep -qE 'REACHABLE: FAILURE$' "$log"; then fail "$name" "found a counterexample, see $log"; fi
    echo "proved  $name ($((SECONDS - begin)) s)"
}

prove_crc64() {
    local log=$WORK/crc64.log
    "${CC:-cc}" -std=c11 -O1 -I"$TEKA_INCLUDE" "$PROOFS/crc64.c" -lzstd -o "$WORK/crc64" >"$log" 2>&1 || fail crc64 "does not compile, see $log"
    "$WORK/crc64" >>"$log" 2>&1 || fail crc64 "checksum differs from the spec, see $log"
    echo "proved  crc64 (0 s)"
}

# Called back by xargs
if [ "${WORK:-}" ] && [ "${1:-}" = --prove ]; then
    shift
    if [ "$1" = crc64 ]; then prove_crc64; else prove "$@"; fi
    exit
fi

# ===========================
# All proofs

for tool in cbmc goto-cc goto-instrument patch; do
    command -v "$tool" >/dev/null || { echo "$tool is required, see README.md"; exit 1; }
done

export WORK; WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
export TEKA_INCLUDE TIMEOUT

# Loop contracts are added to a copy of teka.h, and must be the only difference
mkdir -p "$WORK/include/teka"
if ! patch -s -r - -o "$WORK/include/teka/teka.h" "$TEKA_INCLUDE/teka/teka.h" "$PROOFS/loop_contracts.patch"; then
    echo "loop_contracts.patch does not match teka.h, code near loops was changed. See README.md"; exit 1
fi
if ! cmp -s <(grep -v __CPROVER_ "$WORK/include/teka/teka.h" | tr -d ' \n') <(tr -d ' \n' <"$TEKA_INCLUDE/teka/teka.h"); then
    echo "loop_contracts.patch changes code of teka.h"; exit 1
fi

if [ -z "${JOBS:-}" ]; then
    JOBS=$(( $(awk '/^MemAvailable/ { print $2 }' /proc/meminfo) / 2 / MEMORY_LIMIT_KB ))
    if [ "$JOBS" -gt "$(nproc)" ]; then JOBS=$(nproc); fi
    if [ "$JOBS" -lt 1 ]; then JOBS=1; fi
fi

# Every proof is six arguments, separated with zero bytes
trim() { local text=$1; text=${text#"${text%%[![:space:]]*}"}; printf '%s' "${text%"${text##*[![:space:]]}"}"; }
list() {
    local field fields
    while IFS='|' read -ra fields; do
        if [ ${#fields[@]} -lt 5 ]; then continue; fi
        if ! [[ $(trim "${fields[0]}") =~ $PATTERN ]]; then continue; fi
        for field in 0 1 2 3 4 5; do trim "${fields[$field]:-}"; printf '\0'; done
    done <<<"$TABLE"
    if [[ crc64 =~ $PATTERN ]]; then printf '%s\0' crc64 '' '' '' '' ''; fi
}

total=$(list | tr -cd '\0' | wc -c); total=$((total / 6))
if [ "$total" = 0 ]; then echo "No proof matches $PATTERN"; exit 1; fi

list | xargs -0 -n 6 -P "$JOBS" "$PROOFS/run.sh" --prove | tee "$WORK/summary"
proved=$(grep -c '^proved' "$WORK/summary")
echo "$proved of $total proved"
if [ "$proved" != "$total" ]; then
    trap - EXIT
    echo "Logs and compiled proofs are in $WORK"; exit 1
fi
