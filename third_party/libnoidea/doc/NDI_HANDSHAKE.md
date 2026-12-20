# Protocol Handshake

This document describes the TCP handshake and wire framing that libnoidea
implements, as observed on the network between a receiver (client) and a
source (server).

## Overview

A receiver connects to a source over TCP (default port 5961). After the TCP
connection is established, the two sides exchange a short series of metadata
messages using a simple framed protocol. Once the handshake completes, the
source begins streaming video, audio, and metadata back to the receiver over
the same TCP connection.

All stream data is delivered over the single TCP connection. A source conserves
bandwidth by sending a new video frame only when the content changes: a static
source (for example, color bars) sends one video frame followed by continuous
audio, while a dynamic source sends video frames continuously.

## Wire Format

Every message on the TCP connection uses a 12-byte packet header followed by a
sub-header and a data body.

### Packet Header (12 bytes, little-endian)

| Offset | Size | Field      | Description                                       |
|--------|------|------------|---------------------------------------------------|
| 0      | 1    | version    | Protocol version (1 metadata, 5 audio, 7 video)   |
| 1      | 1    | id         | Always 0x80 for valid packets                     |
| 2      | 2    | type       | 0 = video, 1 = audio, 2 = metadata                |
| 4      | 4    | header_len | Length of the sub-header that follows             |
| 8      | 4    | data_len   | Length of the data body that follows the sub-header |

The total payload following the 12-byte header is `header_len + data_len` bytes.

### Scrambling

The payload is not encrypted but is passed through a reversible scramble:

- Type 1 (`scramble_type1` / `unscramble_type1`): an XorShift-based stream
  transform seeded with the payload length. Used for metadata (version <= 2)
  and older video/audio sub-headers.
- Type 2 (`unscramble_type2`): a multiplicative-hash plus XOR-table transform.
  Used for metadata (version > 2) and newer video/audio sub-headers.

The seed is always `header_len + data_len` (the total payload size).

- Metadata (type 2), version 1: `unscramble_type1` over the whole chunk.
- Video (type 0): `unscramble_type1` for version <= 3, `unscramble_type2` for
  version > 3 (current: 7).
- Audio (type 1): `unscramble_type1` for version <= 2, `unscramble_type2` for
  version > 2 (current: 5).

## Handshake Sequence

### Receiver -> Source (5 metadata messages)

The receiver sends five metadata messages immediately after the TCP connect.

1. Version declaration:

```xml
<ndi_version text="3" video="7" audio="5" sdk="6.3.0.3" platform="APPLE"/>
```

Declares the protocol versions the receiver supports: `text` (metadata text
protocol), `video` (determines scramble type and sub-header format), `audio`,
an `sdk` version string, and the OS `platform` (APPLE, WIN64, LINUX).

2. Receiver identification:

```xml
<ndi_identify name="HOST (app)"/>
```

Identifies the receiver to the source. This message is required; without it a
source may withhold video.

3. Video quality request:

```xml
<ndi_video quality="high" quality_timestamp="0"/>
```

Requests the video quality level. Sources expect the `quality_timestamp`
attribute to be present.

4. Enabled streams:

```xml
<ndi_enabled_streams video="true" audio="true" text="true" shq_skip_block="true" shq_short_dc="true"/>
```

Selects the stream types the receiver wants. The `shq_skip_block` and
`shq_short_dc` attributes advertise that the receiver understands the SpeedHQ
skip-block and short-DC formats. They are required for a source to send video;
without them a source sends only audio and metadata.

5. Tally state:

```xml
<ndi_tally on_program="false" on_preview="false"/>
```

Sets the initial program/preview tally state.

### Source -> Receiver (3 metadata messages, then data)

1. Version declaration (mirrors the receiver's format).
2. Source identification:

```xml
<ndi_identify name="HOST (source)"/>
```

3. Tally echo:

```xml
<ndi_tally_echo on_program="false" on_preview="false"/>
```

The source then begins sending frames.

### Video frames

| Field      | Value (observed)          |
|------------|---------------------------|
| type       | 0 (video)                 |
| version    | 7                         |
| header_len | 128 bytes                 |
| fourcc     | SHQ2 (SpeedHQ 4:2:2)      |
| resolution | 1920x1080                 |
| framerate  | 30000/1001 (29.97 fps)    |
| data_len   | compressed frame size     |

The 128-byte video sub-header, after unscrambling:

| Offset | Size | Field                                             |
|--------|------|---------------------------------------------------|
| 0      | 4    | FourCC (SHQ2)                                      |
| 4      | 4    | Width                                             |
| 8      | 4    | Height                                            |
| 12     | 4    | FPS numerator                                     |
| 16     | 4    | FPS denominator                                   |
| 20     | 4    | Aspect ratio (float, e.g. 1.778 for 16:9)         |
| 48     | 8    | Timecode                                          |
| 64+    | var  | Embedded XML (e.g. `<ndi_color_info primaries="bt_709" .../>`) |

### Audio packets

| Field       | Value (observed)          |
|-------------|---------------------------|
| type        | 1 (audio)                 |
| version     | 5                         |
| header_len  | 33 bytes                  |
| fourcc      | fowt (32-bit float PCM)   |
| sample_rate | 48000 Hz                  |
| channels    | 2 (stereo)                |
| samples     | 4800 per packet (~100 ms) |

Audio arrives continuously, at roughly 10 packets per second, regardless of
whether the video content is changing.

## Data flow summary

```
RECEIVER                                  SOURCE
  |                                          |
  |--- TCP connect (port 5961) ------------->|
  |                                          |
  |--- ndi_version ------------------------->|
  |--- ndi_identify ------------------------>|
  |--- ndi_video quality ------------------->|
  |--- ndi_enabled_streams ----------------->|
  |--- ndi_tally --------------------------->|
  |                                          |
  |<--- ndi_version -------------------------|
  |<--- ndi_identify ------------------------|
  |<--- ndi_tally_echo ----------------------|
  |                                          |
  |<--- VIDEO (SHQ2, as content changes) ----|
  |<--- AUDIO (continuous) ------------------|
  |<--- AUDIO ...                            |
```

## Static vs dynamic sources

A source only sends a video frame when the content changes:

- Static source (e.g. color bars): one video frame after the handshake, then
  continuous audio. A receiver should keep displaying the last frame until a new
  one arrives.
- Dynamic source (e.g. a live camera): continuous video frames at the source's
  native frame rate over the same TCP connection.

A receiver can turn this push model into a pull model by caching the last frame
and re-delivering it whenever the application asks for one, repeating the last
frame when no new frame has arrived.

## Codec: SpeedHQ (SHQ2)

Video uses the SpeedHQ codec (FourCC SHQ2): 4:2:2 chroma subsampling,
intra-frame only (each frame is independently decodable), designed for
low-latency real-time production. libnoidea passes the compressed SHQ2 data
through to the caller as-is; decoding is left to the application.

## What triggers a source to send video

The metadata attributes that cause a source to start sending video are:

1. `<ndi_identify>` must be present so the source knows the receiver's identity.
2. `shq_skip_block="true"` in `<ndi_enabled_streams>`.
3. `shq_short_dc="true"` in `<ndi_enabled_streams>`.

Without these, a source sends only audio and metadata.

## UDP channel

Continuous full-rate video may use a separate UDP channel. libnoidea currently
receives the initial frame and audio over TCP; the UDP channel is not yet
implemented.
