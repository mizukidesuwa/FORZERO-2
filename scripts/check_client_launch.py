"""Exercise launch decisions on both the developer and extracted Windows client."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def check_launch(exe: Path, cwd: Path, env=None):
    with TemporaryDirectory(prefix="forzero-launch-") as tmp:
        root=Path(tmp)
        def run(*args, error=None):
            result=subprocess.run([exe, "--no-audio", "--save-dir="+root.as_posix(), *args],
                                  cwd=cwd, env=env, timeout=30, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0))
            log=result.stdout.decode("utf-8",errors="replace")
            marker="[FAIL] "+error if error else "[OK] External GLB material+collision verified"
            if result.returncode!=int(bool(error)) or marker not in log:
                raise RuntimeError(f"{args}: wanted {marker}, got exit {result.returncode} {log[-500:]}")

        collision="--verify-collision"
        run(collision)
        if sys.platform=="win32":
            run("--headless",error="--headless requires")
            run("--headless","--exit-after-frames=0",error="--headless requires")
            run(collision,"--visible","--headless",error="--headless conflicts")
            run("--headless","--fullscreen",collision,error="--headless conflicts")
            run("--verify-map-dialog","--headless",error="--verify-map-dialog requires --visible")
        run(collision,collision,error="Choose one --verify- task")
        for first,second in [(collision,"--verify-storage"),("--verify-p4","--verify-eight-maps"),
                             ("--verify-phone","--verify-arcade"),("--verify-street","--verify-ride-ui")]:
            for pair in [(first,second),(second,first)]:
                run(*pair,error="Choose one --verify- task")
        for other in ["--script-inputs=absent","--endurance-seconds=1","--version"]:
            run(other,collision,error="Choose one of")
        for flag in ["--verify-route=", "--verify-workshop-reopen="]:
            run(flag,error="Missing verification source")
        for flag in ["--world=", "--mesh=", "--script-inputs="]:
            run(collision,flag,error="Missing input path")
        run(collision,"--map=",error="Missing map id")
        if list(root.iterdir()):
            raise RuntimeError("Rejected verification touched the profile directory")
        run(collision,"--map=unknown-audit-map",error="Unknown map id")
        # Both builds ship the baked scene. The development tree also
        # retains the source mesh for explicit v4 comparisons.
        content = exe.parent if (exe.parent / "assets").is_dir() else cwd
        for suffix in ("fzmb", "fzmesh"):
            run(collision,f"--mesh=assets/maps/absent/scene.{suffix}",error="Incomplete map package")
            mesh = f"assets/maps/bloomsbury/scene.{suffix}"
            if suffix == "fzmb" or (content / mesh).is_file():
                run(collision,"--mesh="+mesh,error="Map package mismatch")
        run(collision,"--world=assets/maps/bloomsbury/world.fzwq",error="Map world mismatch")
        commands = root/"controls.jsonl"
        for data, error in [
            ("", "Empty scripted input"),
            ('{"tick":1,"tMs":8.333333}', "Invalid scripted input timing at step 0"),
            ('{"tick":0,"tMs":16}', "Invalid scripted input timing at step 0"),
        ]:
            commands.write_text(data,encoding="utf-8")
            run("--script-inputs="+commands.as_posix(), "--exit-after-frames=1", error=error)
    print("[PASS] Verification conflicts, profile isolation, map identity and scripted input timing")


if __name__=="__main__":
    check_launch(Path(sys.argv[1]).resolve(),Path.cwd())
