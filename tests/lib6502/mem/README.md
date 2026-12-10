# libmem tests

Run `make -C tests/lib6502/mem test` with a C99 compiler and
the `xa` 6502 assembler and `reloc65` installed. The runner reports each case and exits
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
