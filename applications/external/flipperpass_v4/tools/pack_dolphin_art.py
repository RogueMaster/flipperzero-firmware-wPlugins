from pathlib import Path

from PIL import Image


def pack_sprite(source: Path, size: tuple[int, int]) -> bytes:
    with Image.open(source) as image:
        reduced = image.convert("L").resize(size, Image.Resampling.LANCZOS)

    # Keep thin dark strokes that cover only part of an output pixel.
    ink = reduced.point(lambda value: 255 if value < 175 else 0, "1")
    return ink.tobytes("raw", "1;R")


if __name__ == "__main__":
    assets = Path(__file__).resolve().parents[1] / "extras" / "dolphin"
    welcome = pack_sprite(assets / "DolphinDone_80x58.png", (54, 39))
    unlocking = pack_sprite(assets / "DolphinWait_59x54.png", (43, 39))
    (assets / "packed" / "flipperpass_dolphin.bin").write_bytes(welcome + unlocking)
