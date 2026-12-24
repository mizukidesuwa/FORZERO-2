"""Produce a locally signed, offline ARM64 APK using the NDK, JDK and Android build tools.
No global SDK changes or developer signing credentials. Run with --prepare to fetch build inputs.
"""
from __future__ import annotations

from release_version import ANDROID as APK_NAME, EMULATOR, VERSION, BUILD
import argparse
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED

from bake_content import build_host
from prepare_content import prepare as restore_content
from runtime_content import ROOT, checked, content, digest
from mobile_tools import ANDROID,SDL,TOOLS,obtain,run,unpack

ABI = "arm64-v8a"
PACKAGES = (
    (ANDROID, "android-ndk-r30-windows.zip", "b830098aaf18b67a42eb831c404e15e5f2990a474f054ac145b0bc957ac6d729"),
    (ANDROID, "platform-36_r02.zip", "37607369a28c5b640b3a7998868d45898ebcb777565a0e85f9acf36f29631d2e"),
    (ANDROID, "build-tools_r36_windows.zip", "aa1095cb14d83e483818a748a2c06faaeb8e601561b06a356a119a1b2ca280d3"),
    (SDL, "SDL3-devel-3.4.18-android.zip", "e09e4d6593335d089ba124375e8b8abd0fd75173dffcd2c17012b45af121d4e9"),
)


def prepare():
    for host,name,checksum in PACKAGES:
        path=obtain(host+name,TOOLS/name,checksum)
        unpack(path,TOOLS/(name.split(".")[0]+"-zip"))
    unpack(TOOLS/"SDL3-devel-3-zip/SDL3-3.4.18.aar",TOOLS/"sdl-android")


def native(build: Path, ndk: Path, sdl: Path, jobs: int):
    run("cmake", "-S", ROOT, "-B", build, "-G", "Ninja",
        "-DCMAKE_TOOLCHAIN_FILE=" + checked(ndk/"build/cmake/android.toolchain.cmake").as_posix(),
        "-DCMAKE_MAKE_PROGRAM=" + Path(shutil.which("ninja")).as_posix(),
        "-DGLSLC_EXECUTABLE=" + Path(shutil.which("glslc")).as_posix(),
        "-DFORZERO_SDL_AAR=" + sdl.as_posix(), "-DCMAKE_BUILD_TYPE=Release",
        "-DANDROID_PLATFORM=android-28", "-DANDROID_ABI="+ABI, "-DANDROID_STL=c++_static",
        "-DFORZERO_REQUIRE_GAME=ON")
    run("cmake", "--build", build, "--target", "forzero_app", "--parallel", jobs)


def pack(build: Path, ndk: Path, sdl: Path, platform: Path, bt: Path, out: Path, tmp: Path):
    src = ROOT / "platform/android"
    classes = tmp / "classes"
    classes.mkdir()
    api = checked(platform / "android.jar")
    sdl_java = checked(sdl / "classes.jar")
    java = [src/"RideActivity.java", src/"ContentInstall.java"]
    manifest = src/"AndroidManifest.xml"
    if ABI == "x86_64":
        java.append(src/"EmulatorActivity.java")
        debug = manifest.read_text(encoding="utf-8").replace(
            "<application ", '<application android:debuggable="true" ').replace(".RideActivity", ".EmulatorActivity")
        manifest = tmp/"AndroidManifest.xml"
        manifest.write_text(debug, encoding="utf-8")
    run("javac", "-encoding", "UTF-8", "--release", 11, "-classpath", os.pathsep.join(map(str,[api, sdl_java])),
        "-d", classes, *java)
    run("java", "-cp", bt/"lib/d8.jar", "com.android.tools.r8.D8", "--min-api", 28, "--release",
        "--lib", api, "--output", tmp, sdl_java, *classes.rglob("*.class"))
    run(bt/"aapt2.exe", "compile", "--dir", src/"res", "-o", tmp/"resources.zip")
    apk = tmp / "game.apk"
    run(bt/"aapt2.exe", "link", "-o", apk, "-I", api, "--manifest", manifest, "--version-code", BUILD, "--version-name", VERSION, tmp/"resources.zip")
    llvm = ndk / "toolchains/llvm/prebuilt/windows-x86_64/bin"
    run(llvm/"llvm-strip.exe", "--strip-unneeded", "-o", tmp/"libmain.so", build/"libmain.so")
    build_host("forzero_scenes", "forzero_paints")
    files = content(build)
    if ABI == "x86_64":
        for name in ("tools/playback/friend.ghost.json","tools/playback/workshop.ghost.json"):
            files[name]=checked(ROOT/name)
    with ZipFile(apk, "a", compression=ZIP_DEFLATED, compresslevel=5) as z:
        z.write(tmp/"classes.dex", "classes.dex")
        z.write(tmp/"libmain.so", f"lib/{ABI}/libmain.so", compress_type=ZIP_STORED)
        z.write(checked(sdl/f"prefab/modules/SDL3-shared/libs/android.{ABI}/libSDL3.so"),
                f"lib/{ABI}/libSDL3.so", compress_type=ZIP_STORED)
        z.write(checked(ROOT/"third_party/miniz/LICENSE"),"assets/licenses/miniz.txt")
        z.write(checked(ROOT/"third_party/quickjs/LICENSE"),"assets/licenses/quickjs.txt")
        z.write(checked(TOOLS/"SDL3-devel-3-zip/LICENSE.txt"), "assets/licenses/SDL3.txt")
        z.writestr("assets/licenses/stb.txt", (ROOT/"third_party/stb/stb_truetype.h").read_text().split("ALTERNATIVE A - ")[-1].split("ALTERNATIVE B - ")[0])
        manifest = []
        for name, path in files.items():
            z.write(path, "assets/content/"+name)
            manifest.append(f"{digest(path)} {path.stat().st_size} {name}\n")
        z.writestr("assets/content.txt","".join(manifest))
    aligned = tmp / "aligned.apk"
    run(bt/"zipalign.exe", "-P", 16, "-f", 4, apk, aligned)
    # This disposable key is for local test installs only, never publication.
    key = ROOT/".cache/android/preview.p12"
    key.parent.mkdir(exist_ok=True,parents=True)
    if not key.exists():
        run("keytool", "-genkeypair", "-storetype", "PKCS12", "-keystore", key,
            "-alias", "preview", "-keyalg", "RSA", "-keysize", 3072,
            "-storepass", "android", "-keypass", "android", "-validity", 3650,
            "-dname", "CN=FORZERO Local Test,O=Development,C=CN")
    signer = ["java", "-jar", bt/"lib/apksigner.jar"]
    signed = tmp/"signed.apk"
    run(*signer, "sign", "--ks", key, "--ks-key-alias", "preview", "--ks-pass", "pass:android",
        "--v4-signing-enabled", "false", "--out", signed, aligned)
    run(*signer, "verify", "--verbose", signed)
    package = subprocess.check_output([bt/"aapt2.exe","dump","badging",signed]).decode("utf-8").splitlines()[0]
    if f"versionCode='{BUILD}'" not in package or f"versionName='{VERSION}'" not in package:
        raise RuntimeError("Wrong Android version: "+package)
    print(package)
    run(bt/"zipalign.exe", "-c", "-P", 16, 4, signed)
    run("javac", "-encoding", "UTF-8", "--release", 11, "-cp", classes, "-d", classes, src/"VerifyInstall.java")
    run("java", "-cp", classes, "org.forzero.ride.VerifyInstall", signed, tmp/"simulated-files")
    out.parent.mkdir(exist_ok=True,parents=True)
    signed.replace(out)
    print(f"{out} ({out.stat().st_size:,} bytes) SHA256 {digest(out)}")


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--prepare",action="store_true",help="Download and unpack the pinned Windows toolchain locally")
    parser.add_argument("--emulator", action="store_true",help="Build a separate x86_64 test APK")
    parser.add_argument("-j",type=int,default=10)
    args=parser.parse_args()
    restore_content(runtime_only=True)
    if args.prepare:
        prepare()
    if args.emulator:
        ABI="x86_64"
    build=ROOT/("build-emulator" if args.emulator else "build-android")
    ndk=TOOLS/"android-ndk-r30-windows-zip/android-ndk-r30"
    sdl=TOOLS/"sdl-android"
    native(build,ndk,sdl,args.j)
    with TemporaryDirectory(prefix="package-",dir=build) as tmp:
        pack(build,ndk,sdl,TOOLS/"platform-36_r02-zip/android-36",TOOLS/"build-tools_r36_windows-zip/android-16",
             (build/EMULATOR if args.emulator else ROOT/"build/delivery"/APK_NAME),Path(tmp))
    if args.emulator:
        from release_retention import record_emulator
        try:
            record_emulator(build/EMULATOR)
        except (OSError, ValueError, TypeError, KeyError) as error:
            print("Skipped emulator cleanup:", error)
