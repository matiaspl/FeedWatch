# FeedWatch

__Disclaimer: This fork uses libnoidea and ffmpeg SpeedHQ codecs for Full NDI and libndi for NDI HX.__

FeedWatch is an independent fork of [FeedWatch by daubli](https://github.com/daubli/FeedWatch).
It uses the Android application ID `de.daubli.feedwatch`. Android installs it separately, with its own settings.

Android app to view [NDI®](https://ndi.video/), [OMT](https://www.openmediatransport.org/) or UVC (**U**SB **V**ideo **C**lass) feeds 
on an Android phone, with the monitoring tools of a field monitor. The same app also runs on [Android TV](#android-tv), 
operated with the remote.

- **[Try the original FeedWatch demo](https://feedwatch.daubli.de)**: the app runs right in your browser, with virtual sources and all
  monitoring tools.
- See [the fork’s releases page](https://github.com/matiaspl/FeedWatch/releases) for published builds.
  The app runs on Android 7.1 (API level 25) and newer, including Android TV.

## Contents

- [Features](#features)
- [Remote control](#remote-control)
- [Building from source](#building-from-source)
- [FAQ](#faq)
- [Project status](#project-status)
- [License](#license)

## Features

### Sources

- **Open Media Transport (OMT)** on ARM64, with software VMX1 decoding and stereo monitoring of FPA1 audio.
  Sources appear through local DNS-SD, or can be added in Settings by selecting OMT and entering `host:port`.
  OMT alpha is displayed over a checkerboard in the preview.
- **NDI® High Bandwidth** sources from the network. NDI® can be network-intensive, so a **USB-C Ethernet adapter** is
  strongly recommended.
- **SpeedHQ SHQ2** uses FFmpeg. NDI audio supports float and signed 16-bit PCM.
- **Discovery** uses local mDNS. Add an exact sender endpoint such as `camera.local:5962` in Settings.
  A bare host or IPv4 address lists senders via TCP 5960, falling back to port 5961 if no list is available. An explicit port bypasses lookup. Transport is TCP at full quality.
- See [TODO](TODO.md) for missing SDK features, alpha limitations and outstanding device tests.
- **UVC capture cards**, such as USB HDMI grabbers, show up as sources as soon as they are plugged in. See
  [Which UVC capture cards work?](#which-uvc-capture-cards-work)
- **Default source**: long-press a source to open it automatically when the app starts, after a short countdown.

### Monitoring tools

Tap a tool button to turn the tool on or off, long-press it for its settings.

| Tool              | What it does                                                                                           |
|-------------------|--------------------------------------------------------------------------------------------------------|
| **Focus peaking** | Marks edges by their sharpness, not by their contrast, in red, yellow or blue, with adjustable sensitivity |
| **Zebra**         | Stripes above a threshold from 50 to 100 IRE, 95 IRE by default                                        |
| **Waveform**      | Luma or RGB; drag to move it, pinch to resize it                                                       |
| **Vectorscope**   | Rec. 709 with targets for the 75% color bars and a skin tone line, trace in color or white, zoom 1× or 2× |
| **Framing guides** | Rule of thirds or center cross, frame lines for 2.39:1, 4:3 or 9:16, a 90% title safe area, in white, yellow or red |

### Stream

- **NDI® tally**: red for program, green for preview, in the top bar and as a border around the picture.
- **Audio**: NDI® audio in sync with the picture, with a stereo level meter and a jitter buffer of up to 400 ms with video. Muted,
  the picture is shown with the lowest latency. For UVC sources the card's USB audio input is played and metered as
  well. This needs the microphone permission, which the app asks for together with the camera permission.
- **Audio settings** (long-press AUDIO):
  - **NDI® level**: senders differ in which of their levels they put at NDI®'s reference, so the level can be picked
    as in NDI® Studio Monitor: +20 dB (full scale), +10 dB, +6 dB (EBU), +2 dB (EBU R68, e.g. Avid Media Composer
    at -18 dBFS) or 0 dB (SMPTE). It is kept per source.
  - **Meter**: Peak shows the sample peaks in dBFS with peak hold, VU the average level with VU ballistics, with 0 VU at
    -20 dBFS (SMPTE RP 155) or -18 dBFS (EBU R 68). Off leaves its place to the tools.
  - **Show**: with the controls, or always, so the meter stays over the picture when the controls hide.
  - **Place and orientation**: drag the meter off the bar to let it float over the picture, lying or upright; Place
    puts it back on the bar or sets it free.
- **Resolution** (UVC only): tap the resolution chip in the top bar to pick 480p, 576p, 720p or 1080p. The choice is
  stored and the stream is reopened with it; if the card does not offer that height, the closest one is used.
- **Stream statistics**: frame rates, dropped and skipped frames, bandwidth and audio buffer, updated twice a second.
  For UVC sources also the data rate and the time to copy a frame.
- **Viewer mode**: only the picture, with the close and audio buttons.
- **Touch lock**: the lock at the end of the top bar blocks all touches on the stream, the back gesture included, e.g.
  while the phone sits on a rig. A touch only brings up the lock; hold it for a second to unlock.
- **Split screen, pop-up window and picture-in-picture**: the stream can sit next to the source list in a split screen
  or a pop-up window, and a source picked in the list switches the open stream. When you leave the app, e.g. with the
  home button, the stream shrinks into a picture-in-picture window (Android 8 and newer) that shows only the picture
  and the tally.

### Android TV

FeedWatch shows up in the Android TV launcher and works entirely with the D-pad remote, so a TV can serve as a large
NDI® monitor.

- **Viewer mode is on by default** on a TV, since it shows the feed rather than being used to set up the shot. Once
  turned off in the Settings, it stays off.
- **In the stream**, OK or an arrow key brings up the monitoring tools, long-press OK opens a tool's settings, and Back
  hides the tools before it closes the stream.
- **In the source list**, long-press OK to set the default source. Any key cancels its countdown.
- **Touch lock and picture-in-picture** are for phones and tablets. A TV has no touch lock, and the stream keeps the
  TV's own behavior when the app is left.
- **The audio meter stays on the bar** on a TV, since it is placed by dragging.

Tested on a Philips TV with Android 12. The APK is the same as for phones; install it on the TV by sideloading.

## Remote control

Enable **Settings → Remote control (HTTP)** and copy the displayed bearer token.
The API defaults to off. When enabled it listens on all interfaces on TCP port 8765
while a FeedWatch activity is resumed. Use a trusted network only. HTTP carries the
token and stream details in clear text. Turning the switch off revokes the token.
The next time you enable it, update your clients with the new token.

### Bitfocus Companion

1. Use a generic HTTP connection with the phone's LAN address, for example
   `http://192.168.1.42:8765`. Send the header `Authorization: Bearer YOUR_TOKEN`
   on every request.
2. Return to the source list and run the sources request below. Copy the desired
   entry's `id`. It stays stable while the protocol and source name stay the same.
3. Assign an HTTP POST action to a button press with path `/v1/play/ID`, replacing
   `ID` with that value. Leave the body empty. Use separate buttons for
   `/v1/audio/off`, `/v1/audio/on` and `/v1/stop`.
4. For feedback, poll `GET /v1/status` about once per second. Match `source.id`
   to show selection and check `videoReceived` for signal. A screen transition can
   briefly disconnect the listener.

### Debugging with curl

For USB debugging, run `adb forward tcp:8765 tcp:8765` and use
`http://127.0.0.1:8765/v1` below. Forwarding still leaves the LAN listener enabled.

```sh
base=http://192.168.1.42:8765/v1
read -rs TOKEN
auth="Authorization: Bearer $TOKEN"
curl -sS -H "$auth" "$base/sources"
id='REPLACE_WITH_SOURCE_ID'
curl -sS -H "$auth" -X POST "$base/play/$id"
curl -sS -H "$auth" "$base/status"
curl -sS -H "$auth" -X POST "$base/zebra/on"
curl -sS -H "$auth" -X POST "$base/stop"
```

| Request | Result |
| --- | --- |
| `GET /v1/sources` | Array of NDI and OMT sources with `id`, `name`, `type` and `address`. Discovery pauses during playback. Return to the list to refresh. |
| `GET /v1/status` | Always includes `screen`. During playback adds source, signal, dimensions, fps, format, program/preview tally, audio, tool settings and the HUD's formatted `stats` values. Available stats vary by receiver. |
| `POST /v1/play/{id}` | Start from the source list or switch network streams. USB selection and permissions stay local. Stop USB playback first. |
| `POST /v1/stop` | Close the player. |
| `POST /v1/{tool}/on` or `/off` | Set `audio`, `zebra`, `focus`, `grid`, `waveform` or `vectorscope`. These settings persist like the on-screen controls. Viewer mode accepts audio only among these tools. |

Commands return HTTP 202 when accepted. Check status for actual playback.
Errors include 400 for malformed requests or nonempty bodies, 401 for a missing
or invalid token, 404 for an unknown route or source, 409 for a command unavailable
on the current screen and 503 when the app cannot respond in time.

## Building from source

### Requirements

- Java Development Kit (JDK) 17
- Android SDK Platform 36, NDK 27.3.13750724 and CMake 3.22.1
- Linux or macOS with Git, patch, curl, shasum, tar with xz support, GNU Make and a POSIX shell

### 1. Set up JDK 17

Build the project with JDK 17, like the release workflow does. If your default JDK is a different one, point Gradle to
JDK 17:

```sh
./gradlew -Dorg.gradle.java.home=<JDK_17_HOME> assembleDebug
```

The JDK only runs the build. The app itself is compiled for Java 8.

### 2. Install the Android SDK components

Install Android SDK Platform 36 and, from the SDK Manager's SDK Tools, NDK 27.3.13750724 and CMake 3.22.1. See
[Set up the Android 16 SDK](https://developer.android.com/about/versions/16/setup-sdk).

### 3. Vendored libnoidea

The source is included in `third_party/libnoidea`. It is based on upstream
`ed1fe23` and includes local bounds fixes for PCM and metadata. See
[the vendor notes](third_party/libnoidea/FEEDWATCH.md).

The first native build downloads
[FFmpeg 9.1](https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz), checks its SHA-256, applies the
SpeedHQ patches in `app/src/main/cpp/ffmpeg-patches`, and builds the decoder and pixel
conversion code per ABI under `app/build/speedhq/9.1`.
Remove any legacy SDK files previously copied into `app/src/main/jniLibs`.

### 4. Check out libvmx

OMT on ARM64 uses the upstream MIT licensed libvmx NEON decoder. From the project directory:

```sh
git clone https://github.com/openmediatransport/libvmx.git ../libvmx
git -C ../libvmx checkout 31724bb96530325a989bc157c8e07538d6f1c4db
```

Override the checkout with `-PlibvmxDir=/path/to/libvmx`.

### 5. Build

```sh
./gradlew assembleDebug
```

The APK is written to `app/build/outputs/apk/debug/`.

### 6. Exercise the receiver on an emulator

Run `python3 tools/ndi-loopback.py` on the host. This requires a C compiler and a host FFmpeg
with SpeedHQ encoding. Add `10.0.2.2:15963` to FeedWatch on the Android
emulator, then open the source. It sends SHQ2 with silent PCM.
After each cycle the sender closes the connection to exercise automatic reconnection.

For a 30-minute stream, run `python3 tools/ndi-loopback.py --seconds 1800`.
Use `adb logcat -s FeedWatch NdiAudioPlayer` for periodic frame and audio counters.
The emulator cannot establish physical decoder performance or compatibility with commercial senders.

To exercise OMT on an ARM64 Android device over USB, build libvmx for the host
using its upstream build script, then run:

```sh
python3 tools/omt-loopback.py --libvmx /path/to/host/libvmx.dylib
adb reverse tcp:16400 tcp:16400
```

In Settings, select OMT and add `127.0.0.1:16400`. The stream shows a moving bar with a
stereo tone. Use `--alpha straight` or `--alpha premultiplied` to send opaque,
translucent and transparent regions over the checkerboard. Remove the forward
with `adb reverse --remove tcp:16400` after the test.


## FAQ

### Is NDI® HX supported?

Standard NDI uses the vendored libnoidea receiver and FFmpeg SpeedHQ decoder.
HX uses the optional official NDI SDK and its MediaCodec FFmpeg libraries.
The default local build has no SDK binaries and does not offer HX. GitHub release builds
set up the official SDK and build the MediaCodec libraries to include HX.

For an HX build, install the official NDI Android SDK locally. Pass its
directory (containing `include/Processing.NDI.Lib.h` and `lib/<abi>/libndi.so`)
as `-PndiSdkDir=/path/to/sdk`. Build the original MediaCodec wrappers with
`ffmpeg/build-android.sh` as described in [ffmpeg/README.md](ffmpeg/README.md).
The script writes `app/ffmpeg-libs/<abi>/`. The app loads those libraries
before libndi. Keep SDK files and generated binaries out of Git.

NDI sources use the normal discovery and settings. The receiver first tries
libnoidea for SpeedHQ. If it receives no supported video within four seconds,
or encounters another video codec, it tries libndi when the SDK is included.
The SDK handles HX decoding through the MediaCodec wrappers.

### Why can Test Patterns start with audio before the picture?

A sender may transmit audio before its first video frame.

### Do I need Ethernet, or does Wi-Fi work?

NDI® High Bandwidth streams need a lot of bandwidth, so a USB-C Ethernet adapter gives the most stable picture.

### My NDI® sender does not show up in the source list

Sources are found by mDNS. Some networks, especially Wi-Fi networks with multicast filtering, do not pass mDNS traffic.
Enter the sender host and stream port manually in Settings.

### Which UVC capture cards work?

Capture goes through [libuvc](https://github.com/libuvc/libuvc), so cards that stream over isochronous endpoints work
as well as bulk-only ones. The frame size is chosen from the formats the card actually reports, and MJPEG is preferred.
Tested with a low-cost UGREEN Video Capture Card and a MACROSILICON MS2109 based HDMI grabber.

### A UVC card shows no picture and logcat says `failed start_streaming (-5)`

The card got stuck, usually because an app was killed while it was streaming. Unplug the card and plug it in again; it
needs its power cycled.

### A UVC card does not open at all

Another app that opens USB cameras when they are attached can hold the card. Close it or keep it from opening the card.

## License

The Android build includes [libnoidea](third_party/libnoidea/README.md) and [FFmpeg](https://ffmpeg.org/), both under LGPL 2.1 or later. See the pinned sources and build instructions above.

This project is licensed under the Apache License 2.0. See [LICENSE](LICENSE) and the [fork and dependency notices](app/src/main/assets/licenses/feedwatch-plus-notice.txt).

NDI® is a registered trademark of Vizrt NDI AB. Visit [ndi.video](https://ndi.video/) for details.

## Export a public source tree

From the repository, run `python3 tools/export-public.py /path/to/new-directory`.
The export copies the current tracked source and vendored libnoidea into a new
directory without Git history. Local SDKs, captures and build trees are excluded.
Initialize a new Git repository in the export if publishing it separately.
