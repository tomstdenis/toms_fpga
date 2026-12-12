#!/usr/bin/env python3
import argparse
import sys

# Standard 16-sector Disk II 6-and-2 write translation table (64 entries -> disk nibbles)
NIBBLE_6AND2 = [
    0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6,
    0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3,
    0xB4, 0xB5, 0xB6, 0xB7, 0xB9, 0xBA, 0xBB, 0xBC,
    0xBD, 0xBE, 0xBF, 0xCB, 0xCD, 0xCE, 0xCF, 0xD3,
    0xD6, 0xD7, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE,
    0xDF, 0xE5, 0xE6, 0xE7, 0xE9, 0xEA, 0xEB, 0xEC,
    0xED, 0xEE, 0xEF, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6,
    0xF7, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF,
]

DOS33_SECTOR_SKEW = [
    0x0, 0x7, 0xE, 0x6, 0xD, 0x5, 0xC, 0x4,
    0xB, 0x3, 0xA, 0x2, 0x9, 0x1, 0x8, 0xF,
]

PASCAL_SECTOR_SKEW = [
    0x0, 0x8, 0x1, 0x9, 0x2, 0xA, 0x3, 0xB,
    0x4, 0xC, 0x5, 0xD, 0x6, 0xE, 0x7, 0xF,
]

CPM_SECTOR_SKEW = [
    0x0, 0xB, 0x6, 0x1, 0xC, 0x7, 0x2, 0xD,
    0x8, 0x3, 0xE, 0x9, 0x4, 0xF, 0xA, 0x5,
]


def encode_4and4(val: int) -> bytes:
    """Encode a byte into two Disk II 4-and-4 bytes: (odd bits | 0xAA), (even bits | 0xAA)."""
    val &= 0xFF
    return bytes([((val >> 1) & 0x55) | 0xAA, (val & 0x55) | 0xAA])


def encode_sector_6and2(sector_256: bytes) -> bytes:
    """Encode 256 bytes into 343 Disk II 6-and-2 nibbles."""
    if len(sector_256) != 256:
        raise ValueError("Expected exactly 256 bytes per sector")

    SWAP2 = (0, 2, 1, 3)
    #SWAP2 = (0, 1, 2, 3)

    aux = bytearray(86)
    for i, b in enumerate(sector_256):
        aux[i % 86] |= SWAP2[b & 0x03] << (2 * (i // 86))

    primary = [b >> 2 for b in sector_256]
    stream_6bit = list((aux)) + primary
    
    out = bytearray()
    prev = 0
    for cur in stream_6bit:
        out.append(NIBBLE_6AND2[cur ^ prev])
        prev = cur
    out.append(NIBBLE_6AND2[prev])
    return bytes(out)


def build_512_block(
    sector_256: bytes,
    track: int,
    sector: int,
    volume: int = 254,
) -> bytes:
    block = bytearray(b"\xFF" * 512)
    pos = 16  # 16 lead-in sync/gap bytes (0xFF) at indices 0..15

    def put(data: bytes) -> None:
        nonlocal pos
        end = pos + len(data)
        if end > 512:
            raise ValueError(f"Block overflow at offset {end}")
        block[pos:end] = data
        pos = end

    # Address header: D5 AA 96 + vol, track, sector, checksum (4x4) + DE AA EB
    checksum = (volume ^ track ^ sector) & 0xFF
    put(b"\xD5\xAA\x96")
    put(encode_4and4(volume))
    put(encode_4and4(track))
    put(encode_4and4(sector))
    put(encode_4and4(checksum))
    put(b"\xDE\xAA\xEB")

    # Small gap before data field (8 bytes of 0xFF)
    pos += 8

    # Data field: D5 AA AD + 343 nibbles + DE AA EB
    put(b"\xD5\xAA\xAD")
    put(encode_sector_6and2(sector_256))
    put(b"\xDE\xAA\xEB")

    return bytes(block)


def main() -> None:
    parser = argparse.ArgumentParser(description="Convert .dsk to 512B 6-and-2 blocks.")
    parser.add_argument("input_dsk")
    parser.add_argument("output_img")
    parser.add_argument("--volume", type=int, default=254)
    parser.add_argument("--skew", choices=["cpm", "pascal", "dos", "po"], default="dos")
    parser.add_argument("--append", action="store_true")
    args = parser.parse_args()

    with open(args.input_dsk, "rb") as f:
        src = f.read()

    out = bytearray()
    for track in range(35):
        for phys_sec in range(16):
            if (args.skew == "dos"):
                log_sec = DOS33_SECTOR_SKEW[phys_sec]
            elif args.skew == "pascal":
                log_sec = PASCAL_SECTOR_SKEW[phys_sec]
            elif args.skew == "cpm":
                log_sec = CPM_SECTOR_SKEW[phys_sec]
            else:
                log_sec = phys_sec
            off = ((track * 16) + log_sec) * 256
            sec_data = src[off : off + 256]
            if len(sec_data) < 256:
                print(f"sec data is too short!!! {len(sec_data)}");
                sec_data = sec_data.ljust(256, b"\x00")
            out.extend(build_512_block(sec_data, track, phys_sec, args.volume))

    with open(args.output_img, "ab" if args.append else "wb") as f:
        f.write(out)

if __name__ == "__main__":
    main()