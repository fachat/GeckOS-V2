# usercopy tests

Run `make -C tests/kernel/usercopy test` (needs a C99 compiler, `xa` and
`reloc65`). Each architecture's `kernel/kusercopy.a65` is assembled together
with `kernel/usercopy.a65` and run in the 6502 simulator by `test_usercopy`.

- `c64`, `pet32k`: flat copy, counts 1, 5, 255 and 256 (0), both directions.
- `csa65`: the simulator emulates MMU page 1; checks env mapping tables,
  4k block crossing, restoration of the active environment's page 1 mapping,
  and rejection of addresses beyond the mapped blocks.
- `cbm8x96`: the simulator emulates the two RAM banks selected by `$fff0`;
  checks that env 1 accesses RAM0 while the kernel buffer is in RAM1,
  that env 0 is copied directly, and that the map is restored.
