"""Generate offline RGI emoji catalog from Unicode emoji-test.txt.
Usage: python data/generate.py path/to/emoji-test.txt
Only fully-qualified sequences and standalone components are included.
"""
import re
import sys
from pathlib import Path

src = Path(sys.argv[1])
out = Path(__file__).with_name("emoji.tsv")
# Local bilingual keyword aliases; the canonical name remains the Unicode name.
aliases = {
    "face": "cara rostro", "smiling": "sonrisa sonreir feliz", "smile": "sonrisa feliz",
    "grinning": "sonrisa reir risa", "laughing": "risa reir jaja", "laugh": "risa jaja",
    "tears": "lagrimas llorar", "crying": "llorar triste lagrimas", "joy": "risa alegria jaja",
    "heart": "corazon amor", "hearts": "corazones amor", "love": "amor",
    "hand": "mano", "hands": "manos", "thumbs": "pulgar", "up": "arriba",
    "down": "abajo", "right": "derecha", "left": "izquierda",
    "winking": "guino", "wink": "guino", "kiss": "beso", "kissing": "beso",
    "angry": "enfadado enfado", "sad": "triste tristeza", "thinking": "pensar duda",
    "sleeping": "dormir sueno", "skull": "calavera muerte", "fire": "fuego llama",
    "party": "fiesta", "birthday": "cumpleanos", "cake": "tarta pastel", "dog": "perro",
    "cat": "gato", "flag": "bandera", "Spain": "espana", "star": "estrella",
    "moon": "luna", "sun": "sol", "food": "comida", "drink": "bebida",
    "car": "coche auto", "truck": "camion", "airplane": "avion", "train": "tren",
    "check": "marca correcto hecho", "cross": "cruz", "warning": "aviso alerta",
    "clock": "reloj hora", "music": "musica", "note": "nota",
    "money": "dinero", "book": "libro", "computer": "ordenador computadora pc",
    "phone": "telefono movil", "camera": "camara", "eyes": "ojos", "eye": "ojo",
    "ear": "oreja", "nose": "nariz", "mouth": "boca", "water": "agua",
    "rain": "lluvia", "snow": "nieve", "tree": "arbol", "flower": "flor",
    "red": "rojo", "blue": "azul", "green": "verde", "yellow": "amarillo",
    "black": "negro", "white": "blanco", "purple": "morado", "orange": "naranja",
    "woman": "mujer", "man": "hombre", "person": "persona", "baby": "bebe",
    "skin": "piel", "tone": "tono", "ok": "vale bien correcto", "clapping": "aplaudir aplauso",
    "shrugging": "encogerse hombros", "facepalm": "cara palma", "soccer": "futbol",
}
aliases = {k.lower(): v for k, v in aliases.items()}
group = ""
rows = []
for line in src.read_text(encoding="utf-8").splitlines():
    if line.startswith("# group: "):
        group = line[9:].strip()
    if not line or line.startswith("#"):
        continue
    body, _, comment = line.partition("#")
    codes, _, status = body.partition(";")
    if status.strip() not in ("fully-qualified", "component"):
        continue
    emoji = "".join(chr(int(cp, 16)) for cp in codes.split())
    m = re.search(r"\bE\d+(?:\.\d+)?\s+(.+)$", comment.strip())
    if not m:
        raise ValueError(line)
    name = m.group(1).strip()
    words = re.findall(r"[a-z]+", name.lower())
    tags = " ".join(dict.fromkeys(aliases[word] for word in words if word in aliases))
    rows.append("\t".join(("E", group, emoji, name, tags)).rstrip("\t"))
out.write_text("\n".join(rows) + "\n", encoding="utf-8")
print(f"{len(rows)} emoji entries: {out}")
