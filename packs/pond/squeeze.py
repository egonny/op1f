#!/usr/bin/env python3
"""Lossless single-part Adaptive Golomb-Rice squeezer for pond.bin ("PND6" -> "PNDZ" v6).

Uses zero external packages (pure Python + struct) so build.py can run under `python3 -I` on any system.
"""
import struct
import sys

SQUEEZED_MARK = b"PNDZ"
VERSION = 6
MAX_ZONES = 64
SQUEEZED_HEAD = (10 + MAX_ZONES) * 4   # 296 bytes (74 u32s)
BLOCK = 480
HALF_BLOCK = 240
BLOCK_HEAD = 20
MARKED = 4


def _checksum(raw):
    s = 0
    ss = 0
    mask = 0xffffffff
    for (w,) in struct.iter_unpack("<I", raw):
        s = (s + w) & mask
        ss = (ss + s) & mask
    return (ss ^ (((s << 16) | (s >> 16)) & mask)) & mask


class _BitWriter:
    __slots__ = ("words", "buf", "bits")

    def __init__(self):
        self.words = []
        self.buf = 0
        self.bits = 0

    def put(self, val, n):
        buf = (self.buf << n) | (val & ((1 << n) - 1))
        bits = self.bits + n
        words = self.words
        while bits >= 16:
            bits -= 16
            words.append((buf >> bits) & 0xffff)
            buf &= (1 << bits) - 1
        self.buf = buf
        self.bits = bits

    def put_u16s(self, data):
        for (w,) in struct.iter_unpack("<H", data):
            self.put(w, 16)

    def finish(self):
        if self.bits:
            self.words.append((self.buf << (16 - self.bits)) & 0xffff)
        if len(self.words) & 1:
            self.words.append(0)
        self.words.extend((0, 0))
        return struct.pack(f"<{len(self.words)}H", *self.words)


# Precomputed zig-zag table for u8 byte -> unsigned zig-zag value (0..255)
_ZIGZAG = tuple(((b - 256) * -2 - 1) if b >= 128 else (b * 2) for b in range(256))


def _choose_k(raw_bytes):
    u = [_ZIGZAG[b] for b in raw_bytes]
    best_k = 7
    best_bits = len(u) * 8
    max_u = max(u) if u else 0
    for k in range(7):
        if (max_u >> k) > 20:
            continue
        bits = sum((v >> k) for v in u) + len(u) * (1 + k)
        if bits < best_bits:
            best_k = k
            best_bits = bits
    return best_k, u


def squeeze(raw):
    if len(raw) & 3:
        raise ValueError("pond.bin must be 4-byte aligned")
    magic, ver, zones, total = struct.unpack_from("<4s3I", raw, 0)
    if magic != b"PND6" or ver != 6 or total != len(raw) or not (1 <= zones <= MAX_ZONES):
        raise ValueError("not a PND6 pond.bin")
    as_is = (8 + zones * 8) * 4
    zone_meta = [0] * MAX_ZONES
    bw = _BitWriter()
    events = []

    as_is_raw = raw[:as_is]
    pos = as_is
    for z in range(zones):
        key, pitch, off, count, loop, slope, level, lf_turn = struct.unpack_from("<8I", raw, 32 + z * 32)
        if off != pos:
            raise ValueError(f"zone {z} offset mismatch")
        turn = lf_turn >> 8
        zone_meta[z] = count | (turn << 16)
        for b in range(count):
            blen = BLOCK if b < turn else HALF_BLOCK
            bsize = BLOCK_HEAD + 2 * blen
            in_before = as_is + len(bw.words) * 2
            hdr = bytearray(raw[pos : pos + BLOCK_HEAD])
            if hdr[19] != 0:
                raise ValueError("reserved header byte non-zero")
            c0 = raw[pos + BLOCK_HEAD : pos + BLOCK_HEAD + blen]
            c1 = raw[pos + BLOCK_HEAD + blen : pos + bsize]
            k0, u0 = _choose_k(c0)
            k1, u1 = _choose_k(c1)
            hdr[19] = (k0 & 7) | ((k1 & 7) << 4)
            bw.put_u16s(bytes(hdr))
            for k, u, c_raw in ((k0, u0, c0), (k1, u1, c1)):
                if k == 7:
                    for val in c_raw:
                        bw.put(val, 8)
                else:
                    mask = (1 << k) - 1
                    bit = 1 << k
                    put = bw.put
                    for v in u:
                        put(bit | (v & mask), (v >> k) + 1 + k)
            pos += bsize
            events.append((pos, in_before))
        marks_bytes = (((count + MARKED - 1) // MARKED) + 1) * 16
        in_before = as_is + len(bw.words) * 2
        bw.put_u16s(raw[pos : pos + marks_bytes])
        pos += marks_bytes
        events.append((pos, in_before))

    if pos != total:
        raise ValueError("unexpected trailing bytes in pond.bin")
    payload = as_is_raw + bw.finish()
    squeezed_bytes = len(payload)
    need = 64
    for out_after, in_before in events:
        d = out_after - in_before + squeezed_bytes - total + 64
        if d > need:
            need = d
    spare = (need + 3) & ~3
    file_bytes = SQUEEZED_HEAD + squeezed_bytes
    csum = _checksum(raw)
    head = struct.pack(
        f"<4s9I{MAX_ZONES}I",
        SQUEEZED_MARK, VERSION, total, file_bytes, as_is, squeezed_bytes, spare, csum, zones, 0,
        *zone_meta,
    )
    return head + payload


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: squeeze.py <pond.bin> <out.sq>")
    with open(sys.argv[1], "rb") as f:
        raw = f.read()
    sq = squeeze(raw)
    with open(sys.argv[2], "wb") as f:
        f.write(sq)
    print(f"{len(raw):,} -> {len(sq):,} bytes ({len(sq) * 100.0 / len(raw):.1f}%)")
