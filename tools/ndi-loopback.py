#!/usr/bin/env python3
"""Stream synthetic test patterns to one Android emulator over TCP.

Requires a host ffmpeg with libx264, libx265 and SpeedHQ encoding, a C
compiler and the same libnoidea checkout used for the app. Checks the receiver's SpeedHQ
capabilities. No mDNS. The localhost-only server accepts manual connections.
"""
import argparse
import ctypes
import os
from pathlib import Path
import socket
import struct
import subprocess
import tempfile
import time


def encode(codec):
    args = ["ffmpeg", "-v", "error", "-f", "lavfi", "-i"]
    if codec.startswith("SHQ"):
        fmt = "yuv420p" if codec == "SHQ0" else "yuv422p"
        return [subprocess.check_output(args + [
            "smptehdbars=size=640x360", "-frames:v", "1", "-pix_fmt", fmt,
            "-c:v", "speedhq", "-f", "rawvideo", "-"])]
    hevc = codec == "HEVC"
    encoder = "265" if hevc else "264"
    params = "aud=1:keyint=50:scenecut=0"
    if hevc:
        params += ":log-level=error"
    raw = subprocess.check_output(args + [
        "testsrc2=size=640x360:rate=25", "-frames:v", "50",
        "-c:v", "libx" + encoder, "-preset", "ultrafast", "-tune", "zerolatency",
        "-x" + encoder + "-params", params, "-f", codec.lower(), "-"])
    aud = bytes([0, 0, 0, 1, 70 if hevc else 9])
    frames = [aud + part for part in raw.split(aud)[1:]]
    if len(frames) != 50:
        raise ValueError(f"{codec}: expected 50 Annex B access units, got {len(frames)}")
    return frames


def packet(scramble, kind, header, data):
    buf = ctypes.create_string_buffer(header)
    scramble(buf, len(header), len(header) + len(data))
    common = struct.pack("<BBHII", 3 - kind, 128, kind, len(header), len(data))
    return common + buf.raw[:-1] + data


def check_handshake(client, unscramble):
    # Synthetic FFmpeg frames always use classic SHQ. Real senders choose a
    # different bitstream if the receiver advertises the extended coding tools.
    with client.makefile("rb", buffering=0) as source:
        def read_exact(size):
            data = bytearray()
            while len(data) < size:
                part = source.read(size - len(data))
                if not part:
                    raise ConnectionError("Receiver disconnected during negotiation")
                data.extend(part)
            return data

        for _ in range(5):
            version, marker, kind, sub, length = struct.unpack("<BBHII", read_exact(12))
            if (version, marker, kind, sub) != (1, 128, 2, 8) or length > 4096:
                raise ValueError("Unexpected libnoidea handshake packet")
            data = read_exact(sub + length)
            buf = ctypes.create_string_buffer(bytes(data))
            unscramble(buf, len(data), len(data))
            xml = buf.raw[sub:len(data)]
            if xml.startswith(b"<ndi_enabled_streams"):
                for option in (b"shq_skip_block", b"shq_short_dc"):
                    if option + b'="false"' not in xml:
                        raise ValueError(f"Expected classic SpeedHQ negotiation, got {xml!r}")
                return
    raise ValueError("No ndi_enabled_streams packet")


def stream(client, scramble, clips, seconds):
    start = time.monotonic()
    index = 0
    for codec, frames in clips:
        print(f"Sending {codec} for {seconds}s", flush=True)
        for i in range(seconds * 25):
            pts = 10_000_000 + index * 400_000
            header = struct.pack("<4sIIII28xQ72x", codec.encode(), 640, 360, 25, 1, pts)
            body = frames[i % len(frames)]
            if not codec.startswith("SHQ"):
                body = struct.pack("<I4sQQ8xIII", 44, codec.encode(), pts, pts,
                                   int(i % len(frames) == 0), len(body), 0) + body
            # One frame of stereo PCM silence at 48 kHz.
            audio = struct.pack("<4sIIIQ9x", b"sowt", 1920, 2, 48000, pts)
            client.sendall(packet(scramble, 0, header, body)
                           + packet(scramble, 1, audio, bytes(7680)))
            index += 1
            if index % 1500 == 0:
                print(f"{index} frames sent", flush=True)
            time.sleep(max(0, start + index / 25 - time.monotonic()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--libnoidea", type=Path, default=Path(__file__).resolve().parents[2] / "libnoidea")
    parser.add_argument("--port", type=int, default=15963)
    parser.add_argument("--seconds", type=int, default=12, help="Duration per codec")
    parser.add_argument("--codecs", nargs="+", choices=["H264", "HEVC", "SHQ0", "SHQ2"],
                        default=["H264", "HEVC", "SHQ0", "SHQ2"])
    args = parser.parse_args()
    clips = [(name, encode(name)) for name in args.codecs]
    with tempfile.TemporaryDirectory() as tmp, socket.socket() as server:
        library = Path(tmp) / "scramble.so"
        subprocess.run([os.environ.get("CC", "cc"), "-shared", "-fPIC",
                        "-I", args.libnoidea / "include", args.libnoidea / "src/scramble.c",
                        "-o", library], check=True)
        lib = ctypes.CDLL(str(library))
        lib.unscramble_type1.restype = None
        scramble = lib.scramble_type1
        scramble.restype = None
        server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        server.bind(("127.0.0.1", args.port))
        server.listen(1)
        print(f"Add 10.0.2.2:{args.port} in emulator settings", flush=True)
        while True:
            client, _ = server.accept()
            with client:
                try:
                    client.settimeout(5)
                    check_handshake(client, lib.unscramble_type1)
                    stream(client, scramble, clips, args.seconds)
                except ConnectionError as error:
                    print(error, flush=True)


if __name__ == "__main__":
    main()
