# NDI SDK replacement

FeedWatch uses the libnoidea HX checkout over TCP. See [the build instructions](README.md#building-from-source) for the exact revision.
The UI omits unavailable controls. Existing preferences are retained.

## Transport and discovery

- [ ] **High · Discovery Server.** Add client support in libnoidea. Verify discovery on a network with multicast disabled and restore server settings.
- [ ] **High · Proxy streams.** Expose quality selection in libnoidea. Restore low-bandwidth mode once full and preview streams can be switched and distinguished by resolution and bitrate.
- [ ] **Medium · Remote control.** Implement receiver advertisement, permissions, source switching and disconnect. Test with an external controller.
- [ ] **Medium · UDP.** Add UDP transport in libnoidea and verify playback under loss, jitter and network changes.

## Playback and diagnostics

- [ ] **High · Synchronization.** Measure flash/click offset and drift over 30 minutes on a physical device. Exercise jitter, mute, audio-only operation and sender timestamp discontinuities.
- [ ] **Medium · Interlaced video.** Confirm field order with a moving 1080i test pattern and implement deinterlacing where required.
- [ ] **Medium · Statistics.** Distinguish transport loss, decoder skips and actual display drops. Current counters measure received frames, local drops and frames submitted for display.
- [ ] **Low · Alpha.** Verify A264 and AEVC opacity with a full range ramp on Android, including code values clipped by SurfaceTexture on limited range streams. Retain SHQ7 alpha through GL.
- [ ] **Low · Multi-channel Opus.** Supply channel mapping for more than two channels and verify the stereo monitor pair.

## Validation

- [ ] **High · Real HX2/HX3 senders.** Exercise AVC and HEVC with inline and separate parameter sets, join mid-GOP, change resolution, reconnect and switch sources. Verify actual hardware codec names and record CPU, memory and drops over 30 minutes.
- [ ] **High · High Bandwidth and audio.** Verify SHQ0 and SHQ7 with real senders. Listen to float PCM, int16, AAC and Opus and compare gain, channels and meters.
- [ ] **Medium · Monitoring tools.** Verify orientation, cropping and colour range with bars and multi-pixel colour patches. Compare waveform, vectorscope, zebra, focus assist and framing overlays across SurfaceTexture and UYVY paths.
- [ ] **Medium · Android lifecycle.** Test rotation, PiP, screen-off audio, GL context recreation and repeated source switching. Check stale frames and resource usage.
- [ ] **Medium · Discovery and tally.** Test source arrival/loss on Ethernet and Wi-Fi, manual endpoints and program/preview echoes.
- [ ] **Medium · UVC regression.** Verify MJPEG and raw capture on physical USB devices and switching between USB and network sources.

## Emulator checks, 13–14 December 2026

- [x] Built debug and unsigned release APKs for all four ABIs. The wrapper and libnoidea have 16 KB ELF segment alignment. Neither APK contains or links the proprietary runtime.
- [x] Ran a 30-minute H.264 loop on the Pixel 8 emulator using 640×360 at 25 fps, a two-second GOP and silent stereo PCM. At minute 30 the app reported 45,031 received, 44,725 submitted, 298 dropped and six queued. The drop count stopped growing after minute three. The first attempts reconnected and audio underruns occurred. The measured output delay ended at 335 ms.
- [x] Sampled process CPU and memory during playback. Median CPU was 44% of one emulated core across 23 top samples. Android reported about 71 MB PSS and 35 MB swap PSS late in the run. These figures describe the emulator, not phone performance.
- [ ] Repeat the endurance test on the final build and on a physical device. The run preceded the interrupted-read retry and runtime decoder fallback changes. Investigate initial drops, reconnects and audio underruns under load. Use a flash/click source for drift measurements.
- [x] Tested decoder fallback on the final debug APK. The emulator's goldfish HEVC decoder stalled twice without producing a picture on a moving test sequence. The Android software HEVC decoder then displayed the sequence through the same GL path.

## Motorola edge 20 pro, 14 December 2026

- [x] Verified full-bandwidth SHQ2 over an ADB reverse tunnel with the Mac Test Patterns sender and a separate moving-bar source. The static 1920×1080 frame was submitted once with zero drops. PixelCopy confirmed a nonblank GL surface and changing pixel values during motion.
- [ ] Verify sustained playback and audio over Wi-Fi. Test Patterns can retain an incompatible cached still until the pattern changes. The phone test saw audio underruns.
