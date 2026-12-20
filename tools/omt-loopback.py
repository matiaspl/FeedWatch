#!/usr/bin/env python3
"""Send moving VMX1 video and stereo PCM over OMT 1.0 using upstream libvmx."""
import argparse
import ctypes
import math
import socket
import struct
import time


class Size(ctypes.Structure):
    _fields_ = [("width", ctypes.c_int), ("height", ctypes.c_int)]


def encode_cycle(path, width, height, fps, alpha):
    vmx = ctypes.CDLL(path)
    vmx.VMX_Create.argtypes = [Size, ctypes.c_int, ctypes.c_int]
    vmx.VMX_Create.restype = ctypes.c_void_p
    encode = vmx.VMX_EncodeBGRA if alpha else vmx.VMX_EncodeUYVY
    encode.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
    vmx.VMX_SaveTo.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int]
    vmx.VMX_Destroy.argtypes = [ctypes.c_void_p]
    handle = vmx.VMX_Create(Size(width, height), 166, 709)
    if not handle:
        raise RuntimeError("VMX_Create failed")
    out = ctypes.create_string_buffer(width * height * 8)
    try:
        for index in range(fps):
            marker = (index * (width - 64) // fps) & ~1
            if alpha:
                def pixel(b, g, r, a):
                    if alpha == "premultiplied":
                        return bytes((round(b * a / 255), round(g * a / 255), round(r * a / 255), a))
                    return bytes((b, g, r, a))

                background = pixel(20, 170, 240, 0)
                solid = pixel(20, 170, 240, 255)
                translucent = pixel(20, 170, 240, 128)
                row = background * marker + solid * 32 + translucent * 32 + background * (width - marker - 64)
                stripe = pixel(240, 150, 40, 128) * width
                stride = width * 4
            else:
                background = bytes((128, 45, 128, 45))
                bar = bytes((70, 190, 160, 190))
                row = background * (marker // 2) + bar * 32 + background * ((width - marker - 64) // 2)
                stripe = bytes((170, 142, 90, 142)) * (width // 2)
                stride = width * 2
            pixels = row * (height * 3 // 4) + stripe * (height - height * 3 // 4)
            if encode(handle, pixels, stride, 0) != 0:
                raise RuntimeError("libvmx encode failed")
            size = vmx.VMX_SaveTo(handle, out, len(out))
            if size <= 0:
                raise RuntimeError("VMX_SaveTo failed")
            yield out.raw[:size]
    finally:
        vmx.VMX_Destroy(handle)


def packet(kind, timestamp, payload):
    return struct.pack("<BBqHi", 1, kind, timestamp, 0, len(payload)) + payload


def send(client, frames, width, height, fps, alpha):
    client.settimeout(4)
    flags = 6 if alpha == "premultiplied" else 2 if alpha == "straight" else 0
    video_header = struct.pack("<4siiiifii", b"VMX1", width, height, fps, 1, width / height, flags, 709)
    sample_rate = 48000
    samples = sample_rate // fps
    audio_header = struct.pack("<4siiiii", b"FPA1", sample_rate, samples, 2, 3, 0)
    # Precompute a second of continuous 440 Hz tone, then packetize it on video frame boundaries.
    tone = struct.pack(f"<{sample_rate}f", *(0.08 * math.sin(math.tau * 440 * i / sample_rate)
                                            for i in range(sample_rate)))
    plane_bytes = samples * 4
    audio_frames = [tone[offset:offset + plane_bytes]
                    for offset in range(0, fps * plane_bytes, plane_bytes)]
    with client.makefile("rb") as commands:
        subscriptions = bytearray()
        while b'Video="true"' not in subscriptions or b'Audio="true"' not in subscriptions:
            header = commands.read(16)
            if not header:
                return
            version, kind, _, _, length = struct.unpack("<BBqHi", header)
            if (version, kind) != (1, 1) or not 1 <= length <= 4096:
                raise ValueError("Invalid subscribe packet")
            subscriptions.extend(commands.read(length))
        print("OMT video and audio subscribed", flush=True)
        start = time.monotonic()
        index = 0
        while True:
            pts = 10_000_000 + index * 10_000_000 // fps
            slot = index % fps
            mono = audio_frames[slot]
            client.sendall(packet(2, pts, video_header + frames[slot])
                           + packet(4, pts, audio_header + mono + mono))
            index += 1
            time.sleep(max(0, start + index / fps - time.monotonic()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--libvmx", required=True, help="Path to host libvmx shared library")
    parser.add_argument("--port", type=int, default=16400)
    parser.add_argument("--alpha", choices=("straight", "premultiplied"))
    args = parser.parse_args()
    width, height, fps = 640, 360, 30
    frames = list(encode_cycle(args.libvmx, width, height, fps, args.alpha))
    with socket.create_server(("127.0.0.1", args.port)) as listener:
        print(f"OMT listening on 127.0.0.1:{args.port}", flush=True)
        while True:
            client, _ = listener.accept()
            with client:
                try:
                    send(client, frames, width, height, fps, args.alpha)
                except (OSError, ValueError) as error:
                    print(error, flush=True)


if __name__ == "__main__":
    main()
