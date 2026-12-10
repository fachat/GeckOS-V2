# Stream tests

Run `make -C tests/kernel/streams test` with a C99 compiler, `xa` (xa65)
and `reloc65`. `make -C tests/kernel/streams clean` removes generated files.
The fixture assembles the actual kernel module with four streams, using the
same o65 segment layout and simulator as the libmem tests. It exercises both
normal and `MAP_ZERO` storage, plus builds with `UNGETC` and all streams
disabled. The simulator self-test runs first.

The host substitutes memory-map switching, standard-stream translation and
signal delivery; it verifies balanced mapping, stack restoration, interrupt
state and bounded execution. The standard-stream stub maps `$fd` to stream 1;
it does not test the task module's real mapping implementation.

Each case starts with a fresh simulated machine and stops at its first failed
assertion. The harness limits each call to 100,000 instructions and rejects
unsupported opcodes. It checks stack and interrupt-state restoration and that
kernel memory mapping calls are balanced. The simulator is not a full machine;
in particular, it rejects decimal arithmetic.

## Normal and MAP_ZERO builds

The following cases run once with ordinary storage and once with `MAP_ZERO`.
Both enable `UNGETC`.

1. **Allocation and reuse** (`allocation`): Allocate all four streams in
   order and check that another allocation returns `E_NOSTR`. Free stream 2,
   allocate it again, and check its reader and writer counts. Reject an
   out-of-range `FRESTR`, and exercise `SC_GET` and `SC_FRE`, including
   allocation failure and reuse. Reinitialize the module and confirm stream 0
   is available again.

2. **FIFO and wraparound** (`fifo_and_wrap`): Check an empty read, then write
   63 distinct bytes and verify both a further write and `SC_STAT` report
   `E_SFULL`. Read 40 bytes, write 40 more across the ring boundary, and
   verify the remaining bytes come out in order. A byte on a second stream
   checks that its buffer is independent. Check the first stream is empty.

3. **Pushback** (`pushback`): Push two bytes onto an empty stream and verify
   they are read in reverse order. Push 63 bytes, reject a further byte as
   full, and verify all 63 come back in reverse order. Close the reader and
   check that pushback returns `E_NUL`.

4. **Reader/writer lifecycle** (`lifecycle`): Register an additional reader
   and writer and check both counts with `SC_RWCNT` and its deprecated
   `SC_RWANZ` alias. Close each side incrementally, checking
   that a buffered byte remains readable after the last writer closes and
   that an empty stream then reports `E_EOF`. Repeated EOF and NUL commands
   return `E_NOTIMP`; writing or checking status with no reader reports
   `E_NUL`. Reallocate the stream, set error bits and a foreground PID, write
   a byte, free it, and verify reallocation clears data and error status and
   resets the PID. Also check freeing a stream with no readers and its
   subsequent reuse.

5. **Commands and status** (`commands`): Check empty status and free slots,
   then fill the ring and check `E_OK` at 1 and 31 bytes, `E_SHWM` at 32 and
   62, and zero free slots at 63. Set and clear selected out-of-band bits,
   read them with `SC_ESTAT`, and confirm `SC_CLR` clears both data and bits.
   Reject an unknown command and out-of-range stream numbers for status,
   read, write and pushback. Verify the standard-stream stub translates
   `$fd` to stream 1, and exercise an error return with interrupts initially
   disabled.

6. **Foreground and signals** (`foreground`): Verify the initial `$ff`
   foreground PID and that signaling it does nothing. Assign PID 7, replace
   it with PID 8 as its current owner, and check that a subsequent assignment
   by PID 7 is ignored. Check the delivered signal's PID and mask, propagate a
   simulated signal error, and exercise the internal `sig_fgpid` entry.

7. **Mixed operations** (`sequence`): Run 4,000 deterministic writes, reads
   and `SC_NUMBYTES` calls against a 63-byte FIFO model. Check returned bytes,
   full and empty errors, and free-slot counts throughout; finally drain and
   compare the remaining bytes.

## Disabled-feature builds

- **UNGETC disabled** (`ungetc_disabled`): Allocate a stream, confirm
  `UNGETC` returns `E_NOTIMP`, and verify it did not insert a byte.
- **Streams disabled** (`disabled`): Confirm `GETSTR`, `FRESTR`, `GETC`,
  `PUTC`, `UNGETC` and `STRCMD` all return `E_NOTIMP`.

## Simulator self-test

`check-simulator` runs independently of the streams fixture. It checks
arithmetic flags, stack and subroutine calls, indexed and indirect address
wrapping, branches, the instructions added for streams, and unsupported
opcode rejection.

## Implementation discrepancies

These are characterization tests, not fixes for differences from the public
documentation: `SC_NUMBYTES` returns free slots and several commands report
nonzero result bytes with carry set.
