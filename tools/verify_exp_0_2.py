#!/usr/bin/env python3
"""Verificador independiente para GHI EXP 0.2 (FNV-1a 32/64 + exportacion PNG)."""
import struct
import sys
import zlib
from pathlib import Path

W, H = 256, 256
EXPECTED_BYTES = W * H * 4

def fnv1a_32(data: bytes) -> int:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h

def fnv1a_64(data: bytes) -> int:
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x00000100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h

def write_png_rgba(path: Path, data: bytes, w: int, h: int) -> None:
    def chunk(tag: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(tag + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)

    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)
        raw.extend(data[y * stride:(y + 1) * stride])

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
        + chunk(b"IEND", b"")
    )
    path.write_bytes(png)

def main() -> int:
    if len(sys.argv) < 2:
        print("Uso: python3 tools/verify_exp_0_2.py <ruta/exp_0_2_pixels.rgba> [salida.png]")
        return 2

    src = Path(sys.argv[1])
    data = src.read_bytes()
    print(f"archivo={src} bytes={len(data)} esperados={EXPECTED_BYTES}")
    if len(data) != EXPECTED_BYTES:
        print("ERROR: tamano inesperado para 256x256 RGBA8")
        return 1

    h32 = fnv1a_32(data)
    h64 = fnv1a_64(data)
    pixels = struct.unpack(f">{W * H}I", data)
    corner = pixels[0]
    center = pixels[(H // 2) * W + (W // 2)]
    sentinels = sum(1 for p in pixels if p == 0x55555555)
    non_clear = sum(1 for p in pixels if p != corner)
    distinct = len(set(pixels))

    print(f"fnv1a_32_active=0x{h32:08x}")
    print(f"fnv1a_64_active=0x{h64:016x}")
    print(f"px_0_0=0x{corner:08x} px_center_128_128=0x{center:08x}")
    print(f"distinct_colors={distinct} non_clear_pixels={non_clear} sentinel_0x55={sentinels}")

    out_png = Path(sys.argv[2]) if len(sys.argv) >= 3 else src.with_suffix(".png")
    write_png_rgba(out_png, data, W, H)
    print(f"png_generado={out_png}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
