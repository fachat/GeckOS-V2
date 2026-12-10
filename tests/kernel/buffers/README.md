# Buffer pool tests

Run `make -C tests/kernel/buffers test` with `xa`, `reloc65`, and a C99
compiler. The simulator tests 32-, 64-, and 128-byte buffers, including
1 and 127 buffers. Unsupported sizes and 128 buffers must fail assembly.
It checks exact buffer addresses and descending allocation order,
initialization from nonzero BSS, unique nonoverlapping addresses, exhaustion,
free/reuse, invalid IDs, double frees, and unchanged interrupt state throughout
each operation.
It also compares mixed allocation and free operations against a pool model,
and verifies that a buffer ID's address stays stable across reuse.
