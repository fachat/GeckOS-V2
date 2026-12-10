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

Cases cover initialization, allocation/exhaustion and reuse; FIFO, capacity,
wraparound and pushback; invalid streams, EOF and missing readers; commands,
status thresholds, counters, out-of-band flags, foreground ownership and
signals. Tests capture actual behavior where it differs from the public
documentation: `SC_NUMBYTES` returns free slots, `SC_RWANZ` returns counts,
and several commands report nonzero result bytes with carry set.
The mixed-operations case compares 4,000 deterministic operations with a FIFO
model. These are characterization tests, not fixes for those discrepancies.
