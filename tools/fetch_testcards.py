"""Downloads emulator screenshots to test with: python tools/fetch_testcards.py

They come from the libretro-thumbnails project (github.com/libretro-thumbnails). They show
commercial games, so they go to testcards/local/, which git ignores: keep them out of the
repository.
"""
import pathlib
import urllib.error
import urllib.parse
import urllib.request

REPOS = {
    "nes": "Nintendo_-_Nintendo_Entertainment_System",
    "snes": "Nintendo_-_Super_Nintendo_Entertainment_System",
    "megadrive": "Sega_-_Mega_Drive_-_Genesis",
    "psx": "Sony_-_PlayStation",
}
GAMES = [
    ("nes", "Super Mario Bros. (World)"),
    ("nes", "Mega Man 2 (USA)"),
    ("nes", "Metroid (USA)"),
    ("snes", "Super Mario World (USA)"),
    ("snes", "Legend of Zelda, The - A Link to the Past (USA)"),
    ("snes", "Donkey Kong Country (USA)"),
    ("megadrive", "Sonic The Hedgehog (USA, Europe)"),
    ("megadrive", "Streets of Rage 2 (USA)"),
    ("megadrive", "Gunstar Heroes (USA)"),
    ("psx", "Tekken 3 (USA)"),
    ("psx", "Resident Evil (USA)"),
    ("psx", "Silent Hill (USA)"),
    ("psx", "Castlevania - Symphony of the Night (USA)"),
]
LIMIT = 4 << 20  # no screenshot is near this

folder = pathlib.Path(__file__).resolve().parent.parent / "testcards" / "local"
folder.mkdir(parents=True, exist_ok=True)


def fetch(repo, path):
    url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/{urllib.parse.quote(path)}"
    with urllib.request.urlopen(url, timeout=60) as response:
        data = response.read(LIMIT + 1)
    if len(data) > LIMIT:
        raise ValueError("unexpectedly large")
    return data


for system, game in GAMES:
    out = folder / f"{system} - {game}.png"
    if out.exists():
        continue
    try:
        data = fetch(REPOS[system], f"Named_Snaps/{game}.png")
        # A file that stands for another one holds only its name.
        if not data.startswith(b"\x89PNG") and len(data) < 300:
            data = fetch(REPOS[system], "Named_Snaps/" + data.decode("utf-8").strip())
        if not data.startswith(b"\x89PNG"):
            raise ValueError("not a PNG")
    except (urllib.error.URLError, ValueError, UnicodeDecodeError) as error:
        print(f"FAILED  {system}  {game}: {error}")
        continue
    out.write_bytes(data)
    width, height = int.from_bytes(data[16:20], "big"), int.from_bytes(data[20:24], "big")
    print(f"{width:4} x {height:<4} {len(data) // 1024:4} KB  {out.name}")
