# Streams tests ported to channels

Run `make -C tests/kernel/chanstreams test`. This is the `tests/kernel/streams`
suite re-targeted to the channel API (GETCHAN, FRECHAN, CPUT, CGET, CHANCMD),
with 4 channels of 64-byte ring buffers. The suite also checks the actual
kernel jump table, standard-stream translation, `UNGETC` and `CUNGET`
with and without `NEED_UNGETC`, and the foreground-PID helper. `NO_STREAMS`
variants and watermarks do not apply to channels. Differences from
streams: `SC_NUMBYTES` returns the used bytes in A/Y, invalid channel commands
return `E_ILLPAR`, and commands return with carry clear on success.
