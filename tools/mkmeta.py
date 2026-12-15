#!/usr/bin/env python3
"""frank-nes — the game metadata as one file, /nes/metadata.bin.

  tools/mkmeta.py METADATA_DIR OUT.bin

METADATA_DIR is a ScreenScraper download in the layout murmnes used:
  descr/<C>/<CRC>.txt          the game's XML (name, desc, publisher, ...)
  images/160/<C>/<CRC>.555     its box art: u16 w, u16 h, then w*h RGB555
CRC is the CRC32 of the ROM after its 16-byte iNES header.

The file (little-endian; src/app/romdb.c reads it):
  header  "FNMD", u16 version 1, u16 0, u32 count, u32 index offset,
          u16 cover w, u16 cover h, 12 bytes 0                    (32 bytes)
  index   count entries sorted by CRC:
          u32 crc, u32 text offset, u32 cover offset (0: none),
          u16 text length, u16 0                                 (16 bytes)
  text    title, year, publisher, genre, players, description: UTF-8, each
          ended by a 0
  cover   u8 colours (1..112), u8 w, u8 h, u8 0, colours * RGB, w*h colour
          numbers: scaled to fit the browser's 150x207, reduced to 112 colours

SPDX-License-Identifier: GPL-3.0-or-later
"""
import html
import os
import re
import struct
import sys

from PIL import Image

COVER_W, COVER_H = 150, 207          # the browser's art box (browser_view.h BV_ART_W/H)
COLORS = 112                         # the art's palette entries (art.h ART_MAX_COLORS)
LIMITS = (96, 8, 64, 80, 12, 1200)   # romdb.h rom_info_t's fields, their 0 included


def tag(xml, name):
    m = re.search(r"<%s>(.*?)</%s>" % (name, name), xml, re.S)
    return " ".join(html.unescape(m.group(1)).split()) if m else ""


def clip(s, n):
    """at most n-1 bytes of UTF-8, not cutting a character"""
    b = s.encode("utf-8")[:n - 1]
    return b.decode("utf-8", "ignore")


def text_of(path):
    xml = open(path, encoding="utf-8", errors="replace").read()
    date = tag(xml, "releasedate")
    fields = (tag(xml, "name"), date[:4] if len(date) >= 4 else "",
              tag(xml, "publisher") or tag(xml, "developer"), tag(xml, "genre"),
              tag(xml, "players"), tag(xml, "desc"))
    if not fields[0]:
        return None
    return b"".join(clip(f, n).encode("utf-8") + b"\0" for f, n in zip(fields, LIMITS))


def cover_of(path):
    data = open(path, "rb").read()
    w, h = struct.unpack_from("<HH", data)
    if w <= 0 or h <= 0 or len(data) < 4 + w * h * 2:
        return None
    img = Image.new("RGB", (w, h))
    px = struct.unpack_from("<%dH" % (w * h), data, 4)
    img.putdata([((p >> 10 & 31) * 255 // 31, (p >> 5 & 31) * 255 // 31, (p & 31) * 255 // 31) for p in px])
    s = min(COVER_W / w, COVER_H / h)
    dw, dh = max(1, min(COVER_W, round(w * s))), max(1, min(COVER_H, round(h * s)))
    img = img.resize((dw, dh), Image.LANCZOS)
    q = img.quantize(COLORS, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    pal = q.getpalette()[:3 * COLORS]
    idx = q.tobytes()
    used = max(idx) + 1
    return struct.pack("<BBBB", used, dw, dh, 0) + bytes(pal[:3 * used]) + idx


def scan(root, sub, ext):
    out = {}
    base = os.path.join(root, sub)
    for d, _, files in os.walk(base):
        for f in files:
            stem, e = os.path.splitext(f)
            if e.lower() == ext and re.fullmatch(r"[0-9A-Fa-f]{8}", stem):
                out[int(stem, 16)] = os.path.join(d, f)
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    root, dst = sys.argv[1], sys.argv[2]
    texts, covers = scan(root, "descr", ".txt"), scan(root, os.path.join("images", "160"), ".555")
    crcs = sorted(set(texts) | set(covers))
    blobs, index = bytearray(), []
    head = 32 + 16 * len(crcs)
    for crc in crcs:
        t = text_of(texts[crc]) if crc in texts else None
        c = cover_of(covers[crc]) if crc in covers else None
        if t is None and c is None:
            continue
        t = t or b"\0" * 6
        t_off = head + len(blobs)
        blobs += t
        c_off = 0
        if c:
            c_off = head + len(blobs)
            blobs += c
        index.append((crc, t_off, c_off, len(t)))
    # the index was sized for every CRC: entries left out move the data
    head2 = 32 + 16 * len(index)
    shift = head - head2
    out = bytearray(struct.pack("<4sHHIIHH12x", b"FNMD", 1, 0, len(index), 32, COVER_W, COVER_H))
    for crc, t_off, c_off, t_len in index:
        out += struct.pack("<IIIHH", crc, t_off - shift, c_off - shift if c_off else 0, t_len, 0)
    out += blobs
    open(dst, "wb").write(out)
    n_cov = sum(1 for e in index if e[2])
    print("%s: %d games, %d covers, %.1f MB" % (dst, len(index), n_cov, len(out) / 1e6))


if __name__ == "__main__":
    main()
