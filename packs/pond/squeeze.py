#!/usr/bin/env python3
"""Lossless single-part 4-tap LPC + Golomb-Rice squeezer for pond.bin ("PND7" -> "PNDZ" v7).

Uses only Python stdlib + local predict.c (compiled via cc) so build.py runs under `python3 -I`.
"""
import ctypes
import os
import struct
import subprocess
import sys
import tempfile

SQUEEZED_MARK = b"PNDZ"
VERSION = 7
MAX_ZONES = 64
SQUEEZED_HEAD = (10 + MAX_ZONES) * 4   # 296 bytes (74 u32s)
BLOCK = 512

_LIB = None


def _load_lib():
    global _LIB
    if _LIB is None:
        here = os.path.dirname(os.path.abspath(__file__))
        tmp = tempfile.mkdtemp(prefix="pond_sq_")
        so = os.path.join(tmp, "predict.so")
        subprocess.run(
            ["cc", "-O2", "-shared", "-fPIC", "-o", so, os.path.join(here, "predict.c"), "-lm"],
            check=True,
        )
        lib = ctypes.CDLL(so)
        lib.squeeze_pnd7.argtypes = [
            ctypes.c_void_p,
            ctypes.c_int,
            ctypes.c_void_p,
            ctypes.c_int,
            ctypes.c_int,
            ctypes.c_void_p,
            ctypes.c_uint32,
            ctypes.c_void_p,
        ]
        lib.squeeze_pnd7.restype = ctypes.c_uint32
        _LIB = lib
    return _LIB


def _checksum(raw):
    s = 0
    ss = 0
    mask = 0xffffffff
    for (w,) in struct.iter_unpack("<I", raw):
        s = (s + w) & mask
        ss = (ss + s) & mask
    return (ss ^ (((s << 16) | (s >> 16)) & mask)) & mask


def squeeze(raw):
    if len(raw) & 3:
        raise ValueError("pond.bin must be 4-byte aligned")
    magic, ver, zones, total, shift = struct.unpack_from("<4s4I", raw, 0)
    if magic != b"PND7" or ver != 7 or total != len(raw) or not (1 <= zones <= MAX_ZONES):
        raise ValueError("not a PND7 pond.bin")
    if shift > 12:
        raise ValueError(f"invalid shift {shift}")

    as_is = (8 + zones * 8) * 4
    as_is_raw = raw[:as_is]
    zone_meta = [0] * MAX_ZONES
    zone_blocks = []
    zone_out_ends = []
    pcm_chunks = []

    pos = as_is
    for z in range(zones):
        key, pitch, off, frames, loop_start, loop_ratio, level, _ = struct.unpack_from("<8I", raw, 32 + z * 32)
        if off != pos or frames == 0 or (frames % BLOCK) != 0:
            raise ValueError(f"zone {z} layout mismatch")
        nb = frames // BLOCK
        zone_meta[z] = nb
        zone_blocks.append(nb)
        # Skip 1 leading guard frame (4 B), take `frames` stereo frames (4*frames B), skip 4 trailing guard frames (16 B)
        pcm_start = pos + 4
        pcm_end = pcm_start + frames * 4
        pcm_chunks.append(raw[pcm_start:pcm_end])
        # Track output byte position after each block (including leading guard and trailing guards on last block)
        out_p = pos + 4
        for b in range(nb):
            out_p += BLOCK * 4
            if b == nb - 1:
                out_p += 16
            zone_out_ends.append(out_p)
        pos = pcm_end + 16

    if pos != total:
        raise ValueError("unexpected trailing bytes in pond.bin")

    pcm_all = b"".join(pcm_chunks)
    total_blocks = sum(zone_blocks)
    zb_arr = (ctypes.c_int32 * zones)(*zone_blocks)
    out_cap = (len(pcm_all) // 2) + total_blocks * 16 + 1024
    out_words = (ctypes.c_uint16 * out_cap)()
    block_word_pos = (ctypes.c_uint32 * total_blocks)()

    lib = _load_lib()
    pcm_buf = ctypes.create_string_buffer(pcm_all, len(pcm_all))
    nwords = lib.squeeze_pnd7(
        pcm_buf,
        zones,
        zb_arr,
        BLOCK,
        shift,
        out_words,
        out_cap,
        block_word_pos,
    )
    if nwords == 0:
        raise RuntimeError("squeeze_pnd7 failed or overflowed buffer")

    bitstream = ctypes.string_at(out_words, nwords * 2)
    payload = as_is_raw + bitstream
    squeezed_bytes = len(payload)

    need = 64
    for i in range(total_blocks):
        in_before = as_is + int(block_word_pos[i]) * 2
        out_after = zone_out_ends[i]
        d = out_after - in_before + squeezed_bytes - total + 64
        if d > need:
            need = d
    spare = (need + 3) & ~3
    file_bytes = SQUEEZED_HEAD + squeezed_bytes
    csum = _checksum(raw)
    head = struct.pack(
        f"<4s9I{MAX_ZONES}I",
        SQUEEZED_MARK, VERSION, total, file_bytes, as_is, squeezed_bytes, spare, csum, zones, shift,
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
