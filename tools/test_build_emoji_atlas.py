import importlib.util
import io
import struct
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image
from build_emoji_atlas import generate, fluent_index, normalize, rasterize, generate_icon, ICON_SIZES, write_atlas_pages, BLOCK_TILES, COLS, TILE


SVG = '<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32"><circle cx="16" cy="16" r="15" fill="#ffcc00"/></svg>'


class AtlasTests(unittest.TestCase):
    def test_exact_tone_and_fallback_packing(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            fl = root / "fluent"
            tw = root / "twemoji"
            hand = fl / "assets" / "Thumbs up"
            hand.mkdir(parents=True)
            (hand / "metadata.json").write_text(json.dumps({
                "unicode": "1f44d",
                "unicodeSkintones": ["1f44d", "1f44d 1f3fb", "1f44d 1f3fc",
                                     "1f44d 1f3fb 200d 1f44d 1f3fc"]
            }))
            for folder in ["Default", "Light"]:
                flat = hand / folder / "Flat"
                flat.mkdir(parents=True)
                (flat / "thumb.svg").write_text(SVG)
            (fl / "LICENSE").write_text("Fixture MIT")
            tw_svg = tw / "assets" / "svg"
            tw_svg.mkdir(parents=True)
            (tw / "LICENSE-GRAPHICS").write_text("Fixture CC BY")
            for name in ["1f44d-1f3fc", "2764", "1f44d-1f3fb-200d-1f44d-1f3fc"]:
                (tw_svg / (name + ".svg")).write_text(SVG)
            index = fluent_index(fl)
            self.assertEqual(index[(0x1f44d,)].parent.parent.name, "Default")
            self.assertEqual(index[(0x1f44d, 0x1f3fb)].parent.parent.name, "Light")
            self.assertNotIn((0x1f44d, 0x1f3fc), index)
            self.assertNotIn((0x1f44d, 0x1f3fb, 0x200d, 0x1f44d, 0x1f3fc), index)
            self.assertEqual(normalize((0x2764, 0xfe0f)), (0x2764,))
            # Use distinct source colors to detect a wrong tile index.
            def test_tile(path):
                return Image.new("RGBA", (30, 30),
                                 (255, 0, 0, 255) if fl in path.parents else (0, 255, 0, 255))
            catalog = root / "emoji.tsv"
            glyphs = ["👍", "👍🏻", "👍🏼", "❤️", "👍🏻‍👍🏼", "🫠"] + ["👍"] * 59
            catalog.write_text("".join(f"E\tTest\t{g}\tfixture\n" for g in glyphs), encoding="utf-8")
            output = root / "out"
            with patch("build_emoji_atlas.rasterize", side_effect=test_tile):
                generate(catalog, fl, tw, output)
            mapping = (output / "emoji-atlas.map").read_bytes()
            self.assertEqual(mapping[:6], bytes([1, 1, 2, 2, 2, 0]))
            self.assertEqual(len(mapping), 65)
            self.assertTrue((output / "emoji-atlas.pages").is_file())
            self.assertEqual((output / "emoji-atlas.catalog.tsv").read_bytes(), catalog.read_bytes())
            with Image.open(output / "emoji-atlas.png") as atlas:
                self.assertEqual(atlas.size, (2048, 64))
                self.assertEqual(atlas.getpixel((1, 1)), (255, 0, 0, 255))
                self.assertEqual(atlas.getpixel((65, 1)), (0, 255, 0, 255))
                self.assertEqual(atlas.getpixel((160, 1)), (0, 0, 0, 0))
                self.assertEqual(atlas.getpixel((63, 1)), (0, 0, 0, 0))
                self.assertEqual(atlas.getpixel((1, 33)), (255, 0, 0, 255))
                self.assertIn("Fixture MIT", atlas.info["Fluent Emoji license"])

    def test_compact_pages_lossless_and_ordered(self):
        # Distinct RGBA bytes, including translucent edges and a partial last
        # row, catch wrong block mapping and any unintended color quantization.
        count = COLS * 2 + 11
        height = ((count + COLS - 1) // COLS) * TILE
        atlas = Image.new("RGBA", (COLS * TILE, height))
        for index in range(count):
            tile = Image.new("RGBA", (TILE - 2, TILE - 2),
                             (index % 256, (index * 7) % 256, (index * 17) % 256, (index * 11) % 256))
            atlas.paste(tile, ((index % COLS) * TILE + 1, (index // COLS) * TILE + 1))
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / "atlas.pages"
            write_atlas_pages(atlas, count, path)
            pack = path.read_bytes()
        self.assertEqual(pack[:4], b"RMP1")
        blocks, = struct.unpack_from("<I", pack, 4)
        self.assertEqual(blocks, (count + BLOCK_TILES - 1) // BLOCK_TILES)
        offsets = struct.unpack_from("<" + "I" * (blocks + 1), pack, 8)
        self.assertEqual(offsets[0], 8 + 4 * (blocks + 1))
        self.assertEqual(offsets[-1], len(pack))
        restored = Image.new("RGBA", atlas.size)
        for block, (start, end) in enumerate(zip(offsets, offsets[1:])):
            self.assertLess(start, end)
            first = block * BLOCK_TILES
            x, y = (first % COLS) * TILE, (first // COLS) * TILE
            with Image.open(io.BytesIO(pack[start:end])) as source:
                self.assertEqual(source.size, (BLOCK_TILES * TILE, TILE))
                restored.paste(source.convert("RGBA"), (x, y))
        self.assertEqual(restored.tobytes(), atlas.tobytes())

    def test_icon_multiresolution(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            folder = root / "assets" / "Smirking face"
            flat = folder / "Flat"
            flat.mkdir(parents=True)
            (folder / "metadata.json").write_text(json.dumps({"unicode": "1f60f"}))
            (flat / "smirking_face_flat.svg").write_text(SVG)
            def test_raster(path, side):
                self.assertEqual(path, flat / "smirking_face_flat.svg")
                image = Image.new("RGBA", (side, side))
                image.paste((255, 204, 0, 255), (1, 1, side-1, side-1))
                return image
            with patch("build_emoji_atlas.rasterize_svg", side_effect=test_raster):
                generate_icon(root, root / "out")
            with Image.open(root / "out" / "remoji.ico") as ico:
                self.assertEqual(ico.ico.sizes(), {(s,s) for s in ICON_SIZES})
                for s in ICON_SIZES:
                    self.assertEqual(ico.ico.getimage((s,s)).convert("RGBA").getpixel((s//2,s//2)),
                                     (255,204,0,255))

    @unittest.skipUnless(importlib.util.find_spec("cairosvg"), "CairoSVG unavailable")
    def test_real_svg_raster(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / "fixture.svg"
            path.write_text(SVG)
            image = rasterize(path)
            self.assertEqual(image.size, (30, 30))
            self.assertEqual(image.getpixel((15, 15)), (255, 204, 0, 255))
            self.assertEqual(image.getpixel((0, 0))[3], 0)


if __name__ == "__main__":
    unittest.main()
