# Streams tests ported to channels

Run `make -C tests/kernel/chanstreams test`. This is the `tests/kernel/streams`
suite re-targeted to the channel API (GETCHAN, FRECHAN, CPUT, CGET, CHANCMD),
with 4 channels of 64-byte ring buffers. Not ported: UNGETC, standard streams,
`NO_STREAMS` variants and watermarks (none in channels). The suite also checks
the actual kernel jump table, legacy standard-stream translation, `UNGETC`
when enabled and disabled, and the foreground-PID helper. Differences from
streams: `SC_NUMBYTES` returns the used bytes in A/Y, errors for bad channels
are `E_ILLPAR`, and commands return with carry clear on success.
