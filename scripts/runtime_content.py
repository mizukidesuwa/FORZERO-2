"""Closed list of playable content. Never scan player data or a build tree for packaging."""
from __future__ import annotations
import hashlib
from pathlib import Path
from typing import Iterator

ROOT = Path(__file__).resolve().parents[1]
MAPS = ("tai-tam-tuk", "bloomsbury", "yuehai", "shunde", "shunde2", "gdut", "zzu", "whut")
WORKSHOP = tuple(m for m in MAPS if m not in {"tai-tam-tuk", "shunde"})
DESIGNED = ("bloomsbury", "zzu", "whut")
PAINTS = ("amethyst", "bay", "classic", "obsidian", "red", "shared", "white")
PALETTES = tuple(name for name in PAINTS if name not in ("classic", "shared"))
RIDE_AUDIO_SOURCES = tuple("assets/ride-audio/"+name for name in
                           ("road.pcm","stones.pcm","wheel.pcm","idle.pcm","cruise.pcm","pull.pcm","README.md"))


def assets() -> Iterator[str]:
    yield "baselines/hk-dam-r5/params.json"
    yield "tools/story/example.json"
    yield "tools/skin/example.json"
    yield "assets/arcade/dila.bin"
    yield "assets/external/dam-roadblock.glb"
    yield "assets/vehicles/trail.fzmesh"
    for f in ("NotoSansSC-Regular.otf", "OFL.txt", "NOTICE.txt"):
        yield "assets/fonts/" + f
    for site in MAPS:
        folder = "assets/maps/" + site + "/"
        for f in ("scene.fzmesh", "world.fzwq", "signs.fzsg", "official.json", "rivals.fzrv",
                  "props.fzpr", "rejoin.fzsp"):
            yield folder + f
        if site in WORKSHOP:
            yield folder + "workshop.json"
        if site in DESIGNED:
            yield folder + "designed.json"
        if site in ("whut", "yuehai", "bloomsbury"):
            yield "assets/city-map/" + site + ".json"
        yield "assets/traffic/" + site + ".json"
    for f in ("vehicles.fzms", "markers.json"):
        yield "assets/traffic/" + f
    for paint in PAINTS:
        for suffix in (".json", ".fzms"):
            yield "assets/garage/" + paint + suffix


def runtime_assets() -> Iterator[str]:
    """Ship only the render-ready variant. The source kit keeps assets() intact."""
    for name in assets():
        path=Path(name)
        if path.name=="signs.fzsg":
            continue  # embedded in FZMB
        if path.name=="scene.fzmesh":
            yield path.with_suffix(".fzmb").as_posix()
        elif path.parent.name=="garage" and path.suffix==".fzms" and path.stem in PALETTES:
            yield path.with_suffix(".fzpt").as_posix()
        else:
            yield name


def digest(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fp:
        for chunk in iter(lambda: fp.read(1024*1024), b""):
            h.update(chunk)
    return h.hexdigest()


def checked(path: Path) -> Path:
    if not path.is_file() or path.is_symlink() or path.stat().st_size == 0:
        raise FileNotFoundError(f"Missing or empty content: {path}")
    return path


def content(build: Path, *, metal=False) -> dict[str, Path]:
    files = {name: checked(ROOT / name) for name in runtime_assets()}
    shaders = checked(build / "forzero-shaders.txt").read_text(encoding="utf-8").splitlines()
    for filename in shaders:
        if Path(filename).name != filename or not filename.endswith(".spv"):
            raise ValueError("Unexpected shader name: " + filename)
        name = "shaders/" + (filename.removesuffix(".spv") + ".msl" if metal else filename)
        files[name] = checked(build / name)
    return files
