# libmem tests

Run `make -C tests/lib6502/mem test` with a C99 compiler, Python 3 and
the `xa` 6502 assembler installed. The runner reports each case and exits
nonzero on a failure. `make -C tests/lib6502/mem clean` removes generated files.
The simulator can also be checked independently with
`make -C tests/lib6502/mem check-simulator`.

The fixture assembles the actual allocator twice, with and without
`LIBMEM_ALLOC_SBRK`. `prepare.py` assigns fixed addresses to its zero-page and
data workspaces for the absolute-address fixture; it does not change allocator
instructions. The simulator intercepts SBRK, GETPID and semaphore calls.
Individual cases control the current PID, heap end, growth limit and SBRK
failure or extra pages, and check lock balance. A step limit catches hangs.
The simulator implements the instruction subset used by this fixture and
rejects unsupported opcodes and decimal arithmetic; it is not a full machine.

Failures are not marked as expected: they identify discrepancies in the
allocator or its documented API and cause the test command to fail.
