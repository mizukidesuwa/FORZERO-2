"""Check work sites and rider interactions through the production Windows client."""
from functools import partial

from verify import Report


def check_ride(path, campus, mode):
    lines = path.read_text(encoding="utf-8").splitlines()
    if not any(line.split()[:3] == ["[PASS]", "light", mode] for line in lines):
        raise ValueError(f"Missing completion marker for {mode}")
    if not any(line.startswith("[OK]") and f" map={campus} " in line
               and " present=offscreen " in line and " skippedFrames=0 " in line for line in lines):
        raise ValueError(f"Incomplete offscreen ride on {campus}")


def main():
    report = Report()
    for campus in ("whut", "gdut"):
        modes = ["free-hold", "free-brake", "free-cut"]
        if campus == "whut":
            modes.extend(("site-wait", "site-hit", "site-pass", "site-return",
                          "site-rewind", "site-section"))
        for vehicle in ("bike", "trail"):
            for mode in modes:
                report.game(f"{campus}-{vehicle}-{mode}", f"light={mode}",
                            f"--map={campus}", f"--vehicle={vehicle}", "--time=12:00",
                            size=(640, 360), validate=partial(check_ride, campus=campus, mode=mode))
    return report.result()


if __name__ == "__main__":
    raise SystemExit(main())
