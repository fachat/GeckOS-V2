# Buffer pool tests

Run `make -C tests/kernel/buffers test` with `xa`, `reloc65`, and a C99
compiler. The simulator tests default and configured pool dimensions,
including 1 and 127 buffers and buffers larger than 256 bytes; 128 buffers
must fail assembly. It checks descending allocation order,
initialization from nonzero BSS, unique nonoverlapping addresses, exhaustion,
free/reuse, invalid IDs, double frees, and unchanged interrupt state throughout
each operation.
It also compares mixed allocation and free operations against a pool model,
and verifies that a buffer ID's address stays stable across reuse.
