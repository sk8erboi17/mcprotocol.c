#!/usr/bin/env python3
"""Compare two screenshots of the same scene (stdlib only: zlib PNG codec).

    compare.py VANILLA.png OURS.png [--out-dir DIR] [--name NAME]
               [--max-mae N] [--min-ssim X] [--min-psnr DB] [--amplify K]

Writes, when --out-dir is given:
    NAME.diff.png     per-pixel absolute difference, amplified (default x4)
    NAME.compare.png  side by side: vanilla | ours | amplified difference
    NAME.json         the report

Metrics (RGB 8 bit, 0..255):
    mae      mean absolute error over all channels
    rmse / psnr
    ssim     mean SSIM of the luma (Rec. 601) over non-overlapping 8x8 blocks
             (C1 = (0.01*255)^2, C2 = (0.03*255)^2), 1.0 = identical
Each is also computed per region, as fractions of the image so they do not
depend on the GUI scale:
    hud    bottom 14%: hotbar, hearts, hunger, experience bar
    hand   right 40% of the rows between 45% and 86%: first person hand/item
    world  everything else (terrain, sky, crosshair)

Exit status 0 when every given threshold holds (a threshold left out is not
checked), 1 when one fails, 2 on bad input (size mismatch, unreadable PNG).
The module is also importable: load_png, write_png, compare().
"""

from __future__ import annotations

import argparse
import json
import math
import struct
import sys
import zlib
from pathlib import Path

PNG_SIG = b"\x89PNG\r\n\x1a\n"


# ------------------------------------------------------------------ PNG codec

def _chunks(data: bytes):
    pos = 8
    while pos + 8 <= len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        yield kind, data[pos + 8:pos + 8 + length]
        pos += 12 + length


def load_png(path: str | Path) -> tuple[int, int, bytes]:
    """Returns (width, height, rgb bytes). 8 bit, non-interlaced PNGs only."""
    data = Path(path).read_bytes()
    if data[:8] != PNG_SIG:
        raise ValueError(f"{path}: not a PNG")
    width = height = depth = ctype = interlace = 0
    palette = b""
    idat = []
    for kind, body in _chunks(data):
        if kind == b"IHDR":
            width, height, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = body
        elif kind == b"IDAT":
            idat.append(body)
    if depth != 8 or interlace != 0 or ctype not in (0, 2, 3, 4, 6):
        raise ValueError(f"{path}: unsupported PNG (depth {depth}, type {ctype}, interlace {interlace})")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    raw = zlib.decompress(b"".join(idat))
    stride = width * channels
    out = bytearray(height * stride)
    prev = bytearray(stride)
    pos = 0
    for y in range(height):
        ft = raw[pos]
        line = bytearray(raw[pos + 1:pos + 1 + stride])
        pos += 1 + stride
        if ft == 1:
            for i in range(channels, stride):
                line[i] = (line[i] + line[i - channels]) & 255
        elif ft == 2:
            line = bytearray((a + b) & 255 for a, b in zip(line, prev))
        elif ft == 3:
            for i in range(stride):
                left = line[i - channels] if i >= channels else 0
                line[i] = (line[i] + ((left + prev[i]) >> 1)) & 255
        elif ft == 4:
            for i in range(stride):
                a = line[i - channels] if i >= channels else 0
                b = prev[i]
                c = prev[i - channels] if i >= channels else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[i] = (line[i] + pred) & 255
        elif ft != 0:
            raise ValueError(f"{path}: bad filter {ft}")
        out[y * stride:(y + 1) * stride] = line
        prev = line
    rgb = bytearray(width * height * 3)
    if ctype == 2:
        rgb = out
    elif ctype == 6:
        rgb[0::3], rgb[1::3], rgb[2::3] = out[0::4], out[1::4], out[2::4]
    elif ctype == 0:
        rgb[0::3] = rgb[1::3] = rgb[2::3] = out
    elif ctype == 4:
        rgb[0::3] = rgb[1::3] = rgb[2::3] = out[0::2]
    else:
        for i, index in enumerate(out):
            rgb[i * 3:i * 3 + 3] = palette[index * 3:index * 3 + 3]
    return width, height, bytes(rgb)


def write_png(path: str | Path, width: int, height: int, rgb: bytes) -> None:
    stride = width * 3
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        raw += rgb[y * stride:(y + 1) * stride]

    def chunk(kind: bytes, body: bytes) -> bytes:
        return (struct.pack(">I", len(body)) + kind + body
                + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF))

    Path(path).write_bytes(PNG_SIG
                           + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                           + chunk(b"IDAT", zlib.compress(bytes(raw), 6))
                           + chunk(b"IEND", b""))


# ------------------------------------------------------------------ metrics

def regions_for(width: int, height: int) -> dict[str, tuple[int, int, int, int]]:
    """Name -> (x0, y0, x1, y1) of the rectangles; world is the remainder."""
    hud_y = int(height * 0.86)
    return {
        "hud": (0, hud_y, width, height),
        "hand": (int(width * 0.60), int(height * 0.45), width, hud_y),
        "world": (0, 0, width, height),
    }


def region_masks(width: int, height: int):
    """Per-row list of (x0, x1, region) spans partitioning the image."""
    rects = regions_for(width, height)
    hud, hand = rects["hud"], rects["hand"]
    rows = []
    for y in range(height):
        if y >= hud[1]:
            rows.append([(0, width, "hud")])
        elif hand[1] <= y < hand[3]:
            rows.append([(0, hand[0], "world"), (hand[0], width, "hand")])
        else:
            rows.append([(0, width, "world")])
    return rows


def luma(rgb: bytes, width: int, height: int) -> list[int]:
    r, g, b = rgb[0::3], rgb[1::3], rgb[2::3]
    return [(299 * r[i] + 587 * g[i] + 114 * b[i]) // 1000 for i in range(width * height)]


def _ssim_blocks(la: list[int], lb: list[int], width: int, height: int,
                 spans) -> dict[str, list[float]]:
    c1, c2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    out: dict[str, list[float]] = {"hud": [], "hand": [], "world": []}
    n = 64.0
    for by in range(0, height - 7, 8):
        for bx in range(0, width - 7, 8):
            sa = sb = saa = sbb = sab = 0
            for y in range(by, by + 8):
                o = y * width + bx
                ra, rb = la[o:o + 8], lb[o:o + 8]
                sa += sum(ra)
                sb += sum(rb)
                saa += sum(v * v for v in ra)
                sbb += sum(v * v for v in rb)
                sab += sum(x * y2 for x, y2 in zip(ra, rb))
            ma, mb = sa / n, sb / n
            va, vb, cov = saa / n - ma * ma, sbb / n - mb * mb, sab / n - ma * mb
            score = ((2 * ma * mb + c1) * (2 * cov + c2)) / ((ma * ma + mb * mb + c1) * (va + vb + c2))
            cy, cx = by + 4, bx + 4
            region = "world"
            for x0, x1, name in spans[cy]:
                if x0 <= cx < x1:
                    region = name
            out[region].append(score)
    return out


def compare(a: tuple[int, int, bytes], b: tuple[int, int, bytes],
            amplify: int = 4) -> tuple[dict, bytes]:
    """Returns (report, diff rgb bytes). Both images must have the same size."""
    wa, ha, ra = a
    wb, hb, rb = b
    if (wa, ha) != (wb, hb):
        raise ValueError(f"size mismatch: {wa}x{ha} vs {wb}x{hb}")
    spans = region_masks(wa, ha)
    diff = bytearray(len(ra))
    sums = {"hud": [0, 0, 0], "hand": [0, 0, 0], "world": [0, 0, 0]}   # abs, sq, pixels
    for y in range(ha):
        row_a = ra[y * wa * 3:(y + 1) * wa * 3]
        row_b = rb[y * wa * 3:(y + 1) * wa * 3]
        d = [abs(p - q) for p, q in zip(row_a, row_b)]
        diff[y * wa * 3:(y + 1) * wa * 3] = bytes(min(255, v * amplify) for v in d)
        for x0, x1, name in spans[y]:
            seg = d[x0 * 3:x1 * 3]
            s = sums[name]
            s[0] += sum(seg)
            s[1] += sum(v * v for v in seg)
            s[2] += (x1 - x0)
    ssim = _ssim_blocks(luma(ra, wa, ha), luma(rb, wa, ha), wa, ha, spans)

    def metrics(parts: list[str]) -> dict:
        ab = sum(sums[p][0] for p in parts)
        sq = sum(sums[p][1] for p in parts)
        px = sum(sums[p][2] for p in parts)
        scores = [s for p in parts for s in ssim[p]]
        mse = sq / (px * 3) if px else 0.0
        return {
            "pixels": px,
            "mae": round(ab / (px * 3), 3) if px else 0.0,
            "rmse": round(math.sqrt(mse), 3),
            "psnr": round(10 * math.log10(255 * 255 / mse), 2) if mse > 0 else 99.0,
            "ssim": round(sum(scores) / len(scores), 4) if scores else 1.0,
        }

    report = {"width": wa, "height": ha, **metrics(["hud", "hand", "world"]),
              "regions": {name: metrics([name]) for name in ("hud", "hand", "world")}}
    return report, bytes(diff)


def side_by_side(a: tuple[int, int, bytes], b: tuple[int, int, bytes],
                 diff: bytes) -> tuple[int, int, bytes]:
    w, h, ra = a
    rb = b[2]
    out = bytearray()
    stride = w * 3
    for y in range(h):
        out += ra[y * stride:(y + 1) * stride]
        out += rb[y * stride:(y + 1) * stride]
        out += diff[y * stride:(y + 1) * stride]
    return w * 3, h, bytes(out)


def check(report: dict, thresholds: dict) -> list[str]:
    """Names of the failed thresholds (max_mae, min_ssim, min_psnr)."""
    failed = []
    if thresholds.get("max_mae") is not None and report["mae"] > thresholds["max_mae"]:
        failed.append(f"mae {report['mae']} > {thresholds['max_mae']}")
    if thresholds.get("min_ssim") is not None and report["ssim"] < thresholds["min_ssim"]:
        failed.append(f"ssim {report['ssim']} < {thresholds['min_ssim']}")
    if thresholds.get("min_psnr") is not None and report["psnr"] < thresholds["min_psnr"]:
        failed.append(f"psnr {report['psnr']} < {thresholds['min_psnr']}")
    return failed


def compare_files(vanilla: Path, ours: Path, out_dir: Path | None, name: str,
                  thresholds: dict, amplify: int = 4) -> dict:
    a, b = load_png(vanilla), load_png(ours)
    report, diff = compare(a, b, amplify)
    report["name"] = name
    report["vanilla"], report["ours"] = str(vanilla), str(ours)
    report["thresholds"] = thresholds
    report["failed"] = check(report, thresholds)
    if out_dir is not None:
        out_dir.mkdir(parents=True, exist_ok=True)
        write_png(out_dir / f"{name}.diff.png", a[0], a[1], diff)
        w3, h3, sbs = side_by_side(a, b, diff)
        write_png(out_dir / f"{name}.compare.png", w3, h3, sbs)
        report["diff_png"] = str(out_dir / f"{name}.diff.png")
        report["compare_png"] = str(out_dir / f"{name}.compare.png")
        (out_dir / f"{name}.json").write_text(json.dumps(report, indent=2) + "\n")
    return report


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("vanilla")
    parser.add_argument("ours")
    parser.add_argument("--out-dir", type=Path)
    parser.add_argument("--name", default="scene")
    parser.add_argument("--max-mae", type=float)
    parser.add_argument("--min-ssim", type=float)
    parser.add_argument("--min-psnr", type=float)
    parser.add_argument("--amplify", type=int, default=4)
    args = parser.parse_args(argv)
    thresholds = {"max_mae": args.max_mae, "min_ssim": args.min_ssim, "min_psnr": args.min_psnr}
    try:
        report = compare_files(Path(args.vanilla), Path(args.ours), args.out_dir,
                               args.name, thresholds, args.amplify)
    except (ValueError, OSError, zlib.error) as error:
        print(f"compare: {error}", file=sys.stderr)
        return 2
    print(json.dumps({k: v for k, v in report.items() if k not in ("thresholds",)}, indent=2))
    return 1 if report["failed"] else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
