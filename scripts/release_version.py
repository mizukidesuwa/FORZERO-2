"""Package identity shared with CMake. Build is monotonic across all channels."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT/"version.json"
_data = json.loads(MANIFEST.read_text(encoding="utf-8"))
VERSION, BUILD = _data["version"], _data["build"]
if not re.fullmatch(r"(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}(?:-(?:alpha|beta|rc)\.[1-9][0-9]*)?", VERSION):
    raise ValueError("Expected MAJOR.MINOR.PATCH or MAJOR.MINOR.PATCH-beta.N")
if type(BUILD) is not int or not 1 <= BUILD <= 65535:
    raise ValueError("Build number must fit the Windows revision field")
# The 2 in FORZERO 2 identifies the game, independent of its release number.
PREFIX = f"FORZERO-2-v{VERSION}"
WINDOWS = f"{PREFIX}-Windows-x64"
ANDROID = f"{PREFIX}-arm64.apk"
EMULATOR = f"{PREFIX}-x86_64.apk"
APPLE = f"{PREFIX}-iOS-source.zip"
SOURCE = f"{PREFIX}-source"
CHECKSUMS = f"{PREFIX}-SHA256SUMS.txt"
COMPARISON = f"{PREFIX}-comparison"

def next_beta(version, build):
    base, channel, serial = version.partition("-beta.")
    if not channel or not serial.isdigit() or build>=65535:
        raise ValueError("Expected a beta release and an available build number")
    return {"version": f"{base}-beta.{int(serial)+1}", "build": build+1}


if __name__=="__main__":
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--next-beta",action="store_true",help="Increment both beta serial and build")
    parser.add_argument("--dry-run",action="store_true",help="Only show the proposed identity")
    args=parser.parse_args()
    release=next_beta(VERSION,BUILD) if args.next_beta else _data
    if args.next_beta and not args.dry_run:
        temp=MANIFEST.with_suffix(".json.tmp")
        with temp.open("x",encoding="utf-8",newline="\n") as output:
            json.dump(release,output,indent=2)
            output.write("\n")
        temp.replace(MANIFEST)
    print(release["version"],"build",release["build"])
