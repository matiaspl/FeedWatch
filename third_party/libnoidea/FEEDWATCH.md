# Vendored libnoidea

Source snapshot from upstream libnoidea commit ed1fe23 (origin/master in the
local upstream checkout). The source is licensed under LGPL 2.1 or later.
See COPYING and the notices in each source file.

The receiver has local bounds fixes for PCM allocation, channel gains and
metadata termination. Android connection options and classic SpeedHQ
negotiation are applied by the app build in app/src/main/cpp.

The snapshot excludes the subsequent NDI HX passthrough and sender work.

The preview and TCP framing backport is recorded in
`patches/libnoidea/0001-preview-and-receiver-framing.patch` at the project root.
The vendored copy already contains this patch. Apply it with `patch -p1` from
the root of a fresh ed1fe23 snapshot after the existing bounds fixes.
Preview FourCCs are normalized for the existing packet ABI. HX decoding remains
in the optional NDI SDK receiver.

Apply `patches/libnoidea/0002-video-field-markers.patch` after 0001 to retain
interlaced field markers. The Android receiver reconstructs each field at full height.

Apply `patches/libnoidea/0003-audio-packet-sync.patch` after 0002 so that an audio
packet with an unsupported channel or sample count is skipped whole, not left to
be read as the next packet. `tools/tests/libnoidea-audio.c` covers it.
