# initsp tests

Run `make -C tests/kernel/initsp test` with a C99 compiler, `xa` (xa65) and `reloc65`.
`make -C tests/kernel/initsp clean` removes generated files.

The fixture assembles the csa65 `initsp` routine (`arch/csa65/kernel/initsp.a65`) with the
real thread table definitions of `kernel/env.a65` and runs it on the simulator of the stream
tests (`tests/sim6502.c`). The cases fill the thread table the way the kernel does and check the
stack pointer a new thread gets and the carry flag: the three slices of the stack page,
a fourth thread being refused, a slice that is free again after its thread ended in any order, a
thread whose stack has grown (it keeps its slice), threads of other tasks and free entries not
counting, the new thread's own old entry not counting, and the whole thread table being searched.
