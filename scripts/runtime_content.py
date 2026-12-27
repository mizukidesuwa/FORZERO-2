"""Closed list of playable content. Never scan player data or a build tree for packaging."""
from __future__ import annotations
import hashlib
import struct
import zlib
from pathlib import Path
from typing import Iterator

ROOT = Path(__file__).resolve().parents[1]
MAPS = ("tai-tam-tuk", "bloomsbury", "yuehai", "shunde", "shunde2", "gdut", "zzu", "whut")
WORKSHOP = tuple(m for m in MAPS if m not in {"tai-tam-tuk", "shunde"})
DESIGNED = ("bloomsbury", "zzu", "whut")
TRAFFIC_STATIONS = ("gdut", "zzu", "whut")
PAINTS = ("amethyst", "bay", "classic", "obsidian", "red", "shared", "white")
PALETTES = tuple(name for name in PAINTS if name not in ("classic", "shared"))
MUSIC_TRACKS = tuple("assets/music/"+track+".mp3" for track in ("firstlight","coastline","slipstream","reservoir","ripples"))
RIDE_AUDIO_SOURCES = tuple("assets/ride-audio/"+name for name in
                           ("road.pcm","stones.pcm","chain.pcm","pawls.pcm",
                            "airflow.pcm","scrub.pcm","splash.pcm","contact.pcm",
                            "idle.pcm","cruise.pcm","pull.pcm","bell.pcm","shift.pcm","pads.pcm",
                            "leaves.pcm","nightfield.pcm","streetair.pcm","waterside.pcm","rainbed.pcm","README.md"))


def assets() -> Iterator[str]:
    yield "assets/physics/ride.json"
    yield "tools/story/example.json"
    yield "tools/skin/example.json"
    yield "assets/arcade/dila.bin"
    yield from MUSIC_TRACKS
    yield "assets/ui/views.png"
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
        if site in TRAFFIC_STATIONS:
            yield "assets/traffic/stations/" + site + ".json"
    for f in ("vehicles.fzms", "markers.json"):
        yield "assets/traffic/" + f
    for paint in PAINTS:
        for suffix in (".json", ".fzms"):
            yield "assets/garage/" + paint + suffix


def paired_transfer(scene: Path) -> bool:
    """Only include optional transfer data paired to the baked source."""
    cache=scene.with_suffix(".fztr")
    if (not cache.is_file() or cache.is_symlink() or not scene.is_file() or
            not 88 <= cache.stat().st_size <= 88+8192*(8+4*536)):
        return False
    with scene.open("rb") as fp:
        header=fp.read(92)
    data=cache.read_bytes()
    if len(data)<88:
        return False
    magic,version,crc=struct.unpack_from("<4sII",data)
    pages,words=struct.unpack_from("<II",data,80)
    return (magic==b"FZTR" and version==1 and 0<pages<=8192 and 24*pages<words<=536*pages
            and len(data)==88+pages*8+words*4 and zlib.crc32(memoryview(data)[12:])==crc
            and header[:4]==b"FZMB" and header[12:16]==data[12:16] and header[28:92]==data[16:80])


def runtime_assets() -> Iterator[str]:
    """Ship only the render-ready variant. The source kit keeps assets() intact."""
    for name in assets():
        path=Path(name)
        if path.name=="signs.fzsg":
            continue  # embedded in FZMB
        if path.name=="scene.fzmesh":
            scene=path.with_suffix(".fzmb")
            yield scene.as_posix()
            if paired_transfer(ROOT/scene):
                yield scene.with_suffix(".fztr").as_posix()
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
