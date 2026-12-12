# Channel tests

Run `make -C tests/kernel/channels test` with `xa`, `reloc65`, and a C99
compiler. The simulator runs the channel module with 8/12, 3/2 and 127/127
channels/buffers (64-, 32- and 128-byte buffers). It checks channel and
buffer allocation and exhaustion, the buffer record layout (base address,
byte offsets, kernel task marker, ring type), CPUT/CGET ring behaviour including
wraparound and the full/empty states, the bypass of the send buffer for
kernel-owned receive buffers, task-owned receive buffers, 256-byte and
non-power-of-two rings (NUMBYTES in A/Y), all CHANCMD commands, buffer release
on free, invalid channels, and interrupt/memory-map state. Invalid
`NGCHAN_NUM` values must fail assembly.
