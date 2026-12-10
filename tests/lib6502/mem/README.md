# libmem tests

Run `make -C tests/lib6502/mem test` with a C99 compiler, the `xa` 6502
assembler and `reloc65` installed. The runner reports each case and exits
nonzero on a failure. `make -C tests/lib6502/mem clean` removes generated files.
The simulator can also be checked independently with
`make -C tests/lib6502/mem check-simulator`.

The fixture assembles the actual allocator twice, with and without
`LIBMEM_ALLOC_SBRK`. The fixture includes `lib6502/libmem.a65` directly.
The assembler builds relocatable o65 files with text at `$2000`, zero page
at `$80` and data at `$0300`; `reloc65` extracts the text and data segments
for the simulator. The simulator intercepts SBRK, GETPID and semaphore calls.
Individual cases control the current PID, heap end, growth limit and SBRK
failure or extra pages, and check lock balance. A step limit catches hangs.
The simulator implements the instruction subset used by this fixture and
rejects unsupported opcodes and decimal arithmetic; it is not a full machine.

Failures are not marked as expected: they identify discrepancies in the
allocator or its documented API and cause the test command to fail.

## Test cases

The first ten cases run against both the fixed-heap (`fixed`) and
SBRK-enabled (`grow`) builds. The remaining five run only against `grow`.
Each case starts with a fresh heap at `$6000` and PID 7; heap ends and
limits below are exclusive, page-aligned addresses. Cases stop at their
first failed assertion, so later checks in that case may not run.

After allocator calls, the harness checks for a returned stack and released
semaphore; it detects nested or unbalanced locks, unsupported instructions
and calls exceeding two million simulated instructions. Where a case calls
`heap_ok`, it also walks the block list, checking header magic and flags,
address ordering, bounds, non-overlapping payloads and lock balance. This is
an internal consistency check, not a proof that every byte is accounted for.

### Both allocator builds

1. **allocation and exhaustion** (`basic`): With heap end and limit `$6200`,
   allocate 24 and 40 bytes, check their addresses do not overlap, and write
   distinct patterns to them. Free both, check the heap, then allocate the
   entire 504-byte initial payload and verify another byte returns `E_NOMEM`.

2. **split boundaries** (`split_boundaries`): From the 504-byte payload,
   allocate 488 bytes, leaving exactly 16 bytes: an eight-byte header and an
   eight-byte payload. Check that the eight-byte allocation succeeds at the
   expected address. After freeing both, allocate 489 bytes, leaving only
   15 bytes, and check that another eight-byte allocation fails.

3. **fragmentation and coalescing** (`fragmentation`): Allocate three
   80-byte blocks, then free the middle, first and last blocks. Check that the
   list is consistent and that the whole initial 504-byte payload can be
   allocated again, exercising merging with free neighbors.

4. **repeated allocation and free** (`repeated`): Repeat 500 cycles of
   allocating 7, 51 and 19 bytes and freeing them in middle, first, last
   order. Check the heap after each cycle and finally allocate the entire
   504-byte payload. This checks for cumulative loss of reusable space.

5. **invalid pointers and owners** (`errors_and_owners`): Allocate 32 bytes
   as PID 7. As PID 8, verify both free and realloc reject the block with
   `E_ILLADDR`. As PID 7, verify an interior pointer is rejected, the original
   pointer can be freed, and a second free is rejected; then check the heap.

6. **realloc shrink** (`realloc_shrink`): Fill a 300-byte block with a
   pattern, shrink it to 80 bytes, and require the same address and intact
   first 80 bytes. Allocate another 200 bytes to exercise reuse of the
   released space and check the block list.

7. **realloc growth and data** (`realloc_grow`): Fill a 300-byte block with
   a pattern and place a 40-byte allocation after it. Grow the first block to
   500 bytes, requiring a different address and preservation of all 300
   original bytes, including data beyond the first page. Free the result and
   check the heap.

8. **realloc page boundary** (`realloc_page_boundary`): Fill a 256-byte
   block, place a 40-byte allocation after it, and grow it to 300 bytes.
   Require a new address and preservation of all 256 bytes. This targets a
   copy length exactly equal to one 6502 page; then free and check the heap.

9. **realloc failure preserves old block** (`realloc_failure`): Fill a
   100-byte block, request 1,280 bytes with the heap limited to `$6200`, and
   expect `E_NOMEM`. Verify all original bytes remain intact, then free the
   original block and check the heap.

10. **process cleanup** (`cleanup`): Allocate two 50-byte blocks as PID 7
    and one as PID 8. Clean PID 7 while preserving its second address: the
    first must be invalid and the preserved block must still be freeable.
    Clean PID 8, verify its block is invalid, and check the full 1,016-byte
    payload is reusable.

### SBRK-enabled build only

1. **grow free tail** (`grow_free_tail`): Start with heap end `$6100` and
   limit `$6200`. Allocate 400 bytes, which requires extending the final free
   block; require at least one growth request and a new end of `$6200`.
   Check the heap before and after freeing the allocation.

2. **use extra granted pages** (`grow_extra_pages`): Allow growth up to
   `$6500` and configure SBRK to grant one extra page when possible. After a
   400-byte allocation grows the heap, allocate another 200 bytes and require
   no additional growth request. Check the heap and free both blocks.

3. **grow unaligned tail** (`grow_unaligned_tail`): With initial end
   `$6100` and limit `$6300`, allocate 64 bytes, leaving a free block whose
   header is not page-aligned. Allocate 464 bytes, requiring one or two growth
   requests, then check the heap and free both allocations.

4. **grow used tail** (`grow_used_tail`): Consume the initial 248-byte
   payload completely, leaving the last block in use. Allocate another
   80 bytes and require growth and a non-overlapping address. Check the heap
   and free both blocks.

5. **growth failure and overflow** (`growth_failures`): Force SBRK failure
   for a 300-byte request and expect `E_NOMEM`. Then allow growth but reject
   a `$ffff`-byte request and, after consuming the initial payload, a
   768-byte request beyond the `$6200` limit. Check heap consistency after
   failures, free the existing block, and require a successful 504-byte
   allocation using growth to `$6200`.

### Simulator self-test

`check-simulator` runs `tests/sim6502_test.c` independently of libmem. It
checks binary ADC overflow and negative flags, stack and JSR/RTS behavior,
indexed zero-page addressing, comparison and branching, wrapping of an
indirect-indexed pointer and effective address, and rejection of an
unsupported opcode.
