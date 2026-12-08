#!/usr/bin/env python3
"""Makes a printable ChArUco board PDF from config/calibration/charuco.json.

    pip install "opencv-python>=4.7"
    python3 tools/gen_charuco.py                            # board as in config
    python3 tools/gen_charuco.py --config /tmp/test.json    # try a board, real config untouched

- Board = config. To change the board, edit the config.
- calibrate reads config/calibration/charuco.json. Copy a tried config there first.
- Page = board + --margin-mm.
- Vector PDF. Print at 100 %. Measure a square, fix the config if off.
- Optional "hollow" in the config: black squares keep only corner patches, that share of a
  square. 0 < hollow < 0.5. Corner refinement only looks near corners. Synthetic tests:
  0.25 to 0.30 as good as full. Check the print in calibrate.
"""

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from charuco import board as cb  # noqa: E402

PT_PER_MM = 72 / 25.4
LABEL_MM = 3


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--config", type=Path, default=cb.DEFAULT_CONFIG, help="board config (default config/calibration/charuco.json)")
    parser.add_argument("--out", type=Path, default=Path("charuco.pdf"), help="PDF path (default charuco.pdf)")
    parser.add_argument("--margin-mm", type=float, default=10, help="white border around the board (default 10)")
    return parser.parse_args()


def pdf_bytes(rects, board_w, board_h, margin, label):
    """One page PDF, mm. Board at margin, label in bottom margin."""
    page_w = (board_w + 2 * margin) * PT_PER_MM
    page_h = (board_h + 2 * margin) * PT_PER_MM
    # White page, else viewers show it transparent.
    ops = [f"1 g 0 0 {page_w:.4f} {page_h:.4f} re f", "0 g"]
    for x, y, w, h in rects:
        # PDF y is up. Flip from top-left origin.
        left = (margin + x) * PT_PER_MM
        bottom = page_h - (margin + y + h) * PT_PER_MM
        ops.append(f"{left:.4f} {bottom:.4f} {w * PT_PER_MM:.4f} {h * PT_PER_MM:.4f} re")
    # One fill for all rects. Separate fills show seams.
    ops.append("f")
    font_pt = LABEL_MM * PT_PER_MM
    label_y = (margin - LABEL_MM) / 2 * PT_PER_MM
    if margin > LABEL_MM:
        text = label.replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)")
        ops.append(f"BT /F1 {font_pt:.2f} Tf {margin * PT_PER_MM:.4f} {label_y:.4f} Td ({text}) Tj ET")
    content = "\n".join(ops).encode()

    objects = [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        (f"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {page_w:.4f} {page_h:.4f}] "
         f"/Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>").encode(),
        b"<< /Length " + str(len(content)).encode() + b" >>\nstream\n" + content + b"\nendstream",
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
    ]
    out = bytearray(b"%PDF-1.4\n")
    offsets = []
    for number, body in enumerate(objects, start=1):
        offsets.append(len(out))
        out += f"{number} 0 obj\n".encode() + body + b"\nendobj\n"
    xref = len(out)
    out += f"xref\n0 {len(objects) + 1}\n0000000000 65535 f \n".encode()
    for offset in offsets:
        out += f"{offset:010d} 00000 n \n".encode()
    out += f"trailer\n<< /Size {len(objects) + 1} /Root 1 0 R >>\nstartxref\n{xref}\n%%EOF\n".encode()
    return bytes(out)


def main():
    args = parse_args()
    if args.margin_mm < 0:
        raise ValueError("margin_mm must not be negative.")
    config = cb.load_board(args.config)
    hollow = config.get("hollow")
    square, marker = config["square_size_mm"], config["marker_size_mm"]
    board, dictionary = cb.make_board(config, square, marker)
    board_w, board_h = cb.size_mm(config, square)

    design = f"  hollow {hollow:.0%}" if hollow is not None else ""
    label = (f"{config['columns']}x{config['rows']} {config['dictionary']}  "
             f"square {square:.3f} mm  marker {marker:.3f} mm{design}  print at 100 %")
    rects = cb.black_rects(config, square, board, dictionary, hollow)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(pdf_bytes(rects, board_w, board_h, args.margin_mm, label))

    print(f"Wrote {args.out}")
    print(f"  board  {board_w:.1f} x {board_h:.1f} mm, page {board_w + 2 * args.margin_mm:.1f} x "
          f"{board_h + 2 * args.margin_mm:.1f} mm")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError) as error:
        print(f"gen_charuco failed: {error}", file=sys.stderr)
        sys.exit(1)
