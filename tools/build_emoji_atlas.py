"""Generate REmoji's offline, lossless atlas in catalog order.

Fluent Flat is authoritative. Twemoji 15.1 is an exact-sequence fallback,
never a substitute for a different skin tone or a missing ZWJ component.
The uncompressed one-byte source map is 0=unavailable, 1=Fluent, 2=Twemoji.
"""
import argparse
import io
import json
from pathlib import Path
import shutil
import struct

from PIL import Image, PngImagePlugin

TILE = 32
COLS = 64
BLOCK_TILES = 8
EDGE = 1
ICON_SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)
TONES = dict(zip(range(0x1F3FB, 0x1F400),
                 ("Light", "Medium-Light", "Medium", "Medium-Dark", "Dark")))


def normalize(sequence):
    return tuple(cp for cp in sequence if cp != 0xFE0F)


def codepoints(value):
    return tuple(int(part, 16) for part in value.split())


def flat_file(folder):
    files = sorted((folder / "Flat").glob("*.svg"))
    # Never choose arbitrarily if upstream changes the layout.
    return files[0] if len(files) == 1 else None


def fluent_index(root):
    index = {}
    for metadata in sorted((root / "assets").glob("*/metadata.json")):
        folder = metadata.parent
        obj = json.loads(metadata.read_text(encoding="utf-8-sig"))
        base = codepoints(obj["unicode"])
        for encoded in [obj["unicode"], *obj.get("unicodeSkintones", [])]:
            seq = codepoints(encoded)
            tones = {TONES[cp] for cp in seq if cp in TONES}
            if seq == base:
                path = flat_file(folder) or flat_file(folder / "Default")
                # Some dedicated variant folders have their own metadata.
                if path is None and len(tones) == 1:
                    path = flat_file(folder / next(iter(tones)))
            elif len(tones) == 1:
                path = flat_file(folder / next(iter(tones)))
            else:
                # Do not silently use the default or a single skin tone
                # for an unsupported mixed-tone sequence.
                path = None
            if path:
                key = normalize(seq)
                if key in index and index[key] != path:
                    # Prefer direct metadata over generated tone variants.
                    if seq == base:
                        index[key] = path
                else:
                    index[key] = path
    return index


def twemoji_index(root):
    index = {}
    for path in sorted((root / "assets" / "svg").glob("*.svg")):
        try:
            seq = tuple(int(part, 16) for part in path.stem.split("-"))
        except ValueError:
            continue
        index[normalize(seq)] = path
    return index


def catalog(path):
    rows = []
    for line in path.read_text(encoding="utf-8").splitlines():
        fields = line.split("\t", 4)
        if len(fields) >= 4 and fields[0] == "E" and fields[2]:
            rows.append((fields[2], fields[3]))
        else:
            raise ValueError(f"Unexpected emoji catalog row: {line!r}")
    return rows


def rasterize_svg(path, side):
    import cairosvg
    png = cairosvg.svg2png(url=str(path), output_width=side, output_height=side)
    with Image.open(io.BytesIO(png)) as image:
        result = image.convert("RGBA")
    if result.size != (side, side) or not result.getbbox():
        raise ValueError(f"Empty or invalid artwork: {path}")
    return result


def rasterize(path):
    return rasterize_svg(path, TILE - 2 * EDGE)


def generate_icon(fluent_root, output):
    # U+1F60F, Smirking face, from the pinned Fluent Flat checkout.
    folder = fluent_root / "assets" / "Smirking face"
    source = flat_file(folder)
    if source is None or codepoints(json.loads(
            (folder / "metadata.json").read_text(encoding="utf-8-sig"))["unicode"]) != (0x1F60F,):
        raise ValueError("Missing selected Fluent Flat application icon")
    output.mkdir(parents=True, exist_ok=True)
    # Rasterize from the vector independently at each native size; preserve
    # transparent edges rather than interpolating the 30-pixel atlas tile.
    images = [rasterize_svg(source, size) for size in ICON_SIZES]
    icon = output / "remoji.ico"
    sizes = [(size, size) for size in ICON_SIZES]
    images[-1].save(icon, format="ICO", sizes=sizes, append_images=images[:-1])
    with Image.open(icon) as result:
        if result.ico.sizes() != set(sizes):
            raise ValueError("Incorrect application icon sizes")
        for size in sizes:
            frame = result.ico.getimage(size).convert("RGBA")
            if not frame.getbbox() or frame.getpixel((0, 0))[3] != 0:
                raise ValueError(f"Invalid application icon: {size}")
    print(f"Application icon: {icon.stat().st_size:,} bytes, sizes {ICON_SIZES}")


def write_atlas_pages(image, count, output):
    """Pack independent lossless PNG strips in original tile order.

    RMP1 + little-endian u32 block count + count+1 absolute offsets + PNGs.
    Each block covers eight consecutive tiles and never crosses an atlas row.
    The unused tail of the final block is already transparent in the atlas.
    """
    if count <= 0 or image.size != (COLS * TILE, ((count + COLS - 1) // COLS) * TILE):
        raise ValueError("Invalid source atlas for compact blocks")
    blocks = []
    for first in range(0, count, BLOCK_TILES):
        x, y = (first % COLS) * TILE, (first // COLS) * TILE
        strip = image.crop((x, y, x + BLOCK_TILES * TILE, y + TILE))
        payload = io.BytesIO()
        strip.save(payload, format="PNG", optimize=True)
        blocks.append(payload.getvalue())
    offsets = [8 + 4 * (len(blocks) + 1)]
    for block in blocks:
        offsets.append(offsets[-1] + len(block))
    with output.open("wb") as file:
        file.write(b"RMP1" + struct.pack("<I", len(blocks)))
        file.write(struct.pack("<" + "I" * len(offsets), *offsets))
        for block in blocks:
            file.write(block)
    print(f"Compact atlas: {len(blocks)} independently compressed strips, {offsets[-1]:,} bytes")


def generate(catalog_path, fluent_root, twemoji_root, output, min_coverage=0.97):
    rows = catalog(catalog_path)
    fluent = fluent_index(fluent_root)
    twemoji = twemoji_index(twemoji_root)
    if not rows or not fluent or not twemoji:
        raise ValueError("Missing catalog or upstream art")
    height = TILE * ((len(rows) + COLS - 1) // COLS)
    if height > 2048:
        raise ValueError("Catalog exceeds 2048x2048 atlas; revise layout")
    image = Image.new("RGBA", (TILE * COLS, height))
    sources = bytearray(len(rows))
    missing = []
    for i, (glyph, name) in enumerate(rows):
        seq = normalize(tuple(map(ord, glyph)))
        for source, path in ((1, fluent.get(seq)), (2, twemoji.get(seq))):
            if path is None:
                continue
            try:
                tile = rasterize(path)
            except Exception as error:
                # A malformed artwork may fall back to another exact match;
                # the global coverage gate still prevents a broken atlas.
                print(f"Rasterization failed: {path}: {error}")
                continue
            image.paste(tile, ((i % COLS) * TILE + EDGE, (i // COLS) * TILE + EDGE))
            sources[i] = source
            break
        if not sources[i]:
            missing.append(f"{glyph}  {name}  {' '.join(f'{cp:x}' for cp in seq)}")
    count_fluent, count_twemoji = sources.count(1), sources.count(2)
    print(f"Coverage: Fluent Flat={count_fluent}, Twemoji={count_twemoji}, "
          f"monochrome fallback={len(missing)}, total={len(rows)}")
    for entry in missing:
        print(f"Missing art: {entry}")
    if (count_fluent + count_twemoji) / len(rows) < min_coverage:
        raise ValueError("Atlas coverage below required threshold")
    if count_fluent < len(rows) / 2:
        raise ValueError("Fluent Flat should be the primary artwork source")
    output.mkdir(parents=True, exist_ok=True)
    metadata = PngImagePlugin.PngInfo()
    fluent_license = (fluent_root / "LICENSE").read_text(encoding="utf-8")
    metadata.add_text("Fluent Emoji license", fluent_license)
    metadata.add_text("Twemoji attribution",
                      "Twemoji graphics (Twitter, Inc. and other contributors), "
                      "https://github.com/jdecked/twemoji, CC BY 4.0 "
                      "(https://creativecommons.org/licenses/by/4.0/). "
                      "Rasterized, resized and arranged into an atlas. "
                      "Source map identifies corresponding artwork.")
    image.save(output / "emoji-atlas.png", pnginfo=metadata, optimize=True)
    write_atlas_pages(image, len(rows), output / "emoji-atlas.pages")
    (output / "emoji-atlas.map").write_bytes(sources)
    shutil.copyfile(catalog_path, output / "emoji-atlas.catalog.tsv")
    shutil.copyfile(fluent_root / "LICENSE", output / "FLUENT-LICENSE.txt")
    shutil.copyfile(twemoji_root / "LICENSE-GRAPHICS", output / "TWEMOJI-LICENSE.txt")
    print(f"Atlas: {image.width}x{image.height}, "
          f"raw={image.width * image.height * 4:,} bytes, "
          f"PNG={(output / 'emoji-atlas.png').stat().st_size:,} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--catalog", type=Path, default=Path("data/emoji.tsv"))
    parser.add_argument("--fluent", type=Path, required=True)
    parser.add_argument("--twemoji", type=Path, required=True)
    parser.add_argument("--output", type=Path, default=Path("assets"))
    args = parser.parse_args()
    import cairosvg  # fail fast if dependency was not installed
    generate(args.catalog, args.fluent, args.twemoji, args.output)
    generate_icon(args.fluent, args.output)
