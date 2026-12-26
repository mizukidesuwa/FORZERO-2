"""Capture the shipped travel and graphics views at their native pixel size."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

from runtime_content import ROOT, checked

WIDTH, HEIGHT = 512, 288
# Order matches hud_travel.cpp. Each comparison changes one graphics switch.
VIEWS = (
    ("tai-tam-tuk", "15:15", "dam", "--sky-lighting --surface-response --place-dressing"),
    ("bloomsbury", "09:35", "quad", "--sky-lighting --surface-response --place-dressing"),
    ("yuehai", "14:50", "wenshan", "--sky-lighting --surface-response --place-dressing"),
    ("shunde", "10:30", "shenbu-climb", "--sky-lighting --surface-response --camera=side"),
    ("shunde2", "17:00", "shunde2-lake", "--sky-lighting --surface-response --place-dressing"),
    ("gdut", "11:30", "gongyi", "--sky-lighting --surface-response --place-dressing"),
    ("zzu", "09:50", "meihu", "--sky-lighting --surface-response --place-dressing"),
    ("whut", "19:15", "campus-link", "--sky-lighting --place-dressing --surface-response"),
    ("tai-tam-tuk", "15:30", "dam", "--sky=cloudy"),
    ("tai-tam-tuk", "15:30", "dam", "--sky=cloudy --sky-lighting"),
    ("bloomsbury", "12:45", "quad", "--sky=rain"),
    ("bloomsbury", "12:45", "quad", "--sky=rain --surface-response"),
    ("whut", "10:00", "morning", "--camera=first --script-start=-470.73,184.183,1.69091"),
    ("whut", "10:00", "morning", "--camera=first --script-start=-470.73,184.183,1.69091 --place-dressing"),
    ("whut", "16:10", "morning", "--sky-lighting"),
    ("whut", "16:10", "morning", "--sky-lighting --transfer-lighting"),
)


def capture(exe, folder, view):
    site, time, preset, options = view
    folder.mkdir()
    args = [str(exe), "--map="+site, "--preset="+preset, "--time="+time,
            "--quality=clear", "--no-audio", "--present-mode=immediate",
            f"--width={WIDTH}", f"--height={HEIGHT}",
            "--script-inputs=baselines/hk-dam-r5/drive_inputs.jsonl",
            "--capture-ticks=84", "--exit-after-ticks=84",
            "--capture-dir="+str(folder), "--save-dir="+str(folder / "profile"), *options.split()]
    result = subprocess.run(args, cwd=ROOT, timeout=90, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    if result.returncode or b"[OK]" not in result.stdout:
        raise RuntimeError(f"{site} {options}\n"+result.stdout.decode("utf-8", errors="replace"))
    return checked(folder / "frame-01-tick84.bmp")


def rows(path):
    frame = path.read_bytes()
    offset, _, width, height, planes, depth = struct.unpack_from("<IIiiHH", frame, 10)
    if (frame[:2], width, abs(height), planes) != (b"BM", WIDTH, HEIGHT, 1) or depth not in (24, 32):
        raise ValueError(f"Unexpected capture {path}")
    step = depth // 8
    for y in range(HEIGHT):
        start = offset + (y if height < 0 else HEIGHT-1-y) * WIDTH * step
        scan = frame[start:start + WIDTH*step]
        line = bytearray(WIDTH*3)
        for channel in range(3):
            line[channel::3] = scan[2-channel::step]
        yield line


def pack(files):
    """Pack unmodified RGB pixels as a single PNG. No tool is needed at runtime."""
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name+data))
    if len(files) != 16:
        raise ValueError("Incomplete view set")
    raw = bytearray()
    for i in range(0, len(files), 4):
        for strip in zip(*(rows(p) for p in files[i:i+4]), strict=True):
            raw += b"\0" + b"".join(strip)
    header = struct.pack(">IIBBBBB", WIDTH * 4, HEIGHT * 4, 8, 2, 0, 0, 0)
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    dest = ROOT / "assets/ui/views.png"
    dest.parent.mkdir(exist_ok=True)
    dest.write_bytes(data)
    print(f"{dest} {len(data)} bytes from {len(files)} in-game views")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    exe = checked(ROOT / args.build / "FORZERO 2.exe")
    with tempfile.TemporaryDirectory(prefix="forzero-views-") as folder:
        pack([capture(exe, Path(folder) / str(i), view) for i, view in enumerate(VIEWS)])
