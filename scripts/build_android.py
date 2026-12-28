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
import xml.etree.ElementTree as ET

from bake_content import build_host
from prepare_content import prepare as restore_content
from runtime_content import ROOT, checked, content, digest
from third_party_licenses import common_binary_license_files, common_generated_licenses
from mobile_tools import ANDROID,SDL,TOOLS,obtain,run,unpack

ABI = "arm64-v8a"
SOAK_PACKAGE = "org.forzero.ride.soakcheck"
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


def native(build: Path, ndk: Path, sdl: Path, jobs: int, *, fsr31: Path | None = None):
    # Always clear opt-in cache variables when configuring a normal Android build.
    options = ("-UFORZERO_FSR31_DIR", "-UFORZERO_ANDROID_SDL_LIBRARY")
    if fsr31:
        options = ("-DFORZERO_FSR31_DIR=" + (fsr31 / "sdk").as_posix(),
                   "-DFORZERO_ANDROID_SDL_LIBRARY=" + checked(fsr31 / "sdl/libSDL3.so").as_posix())
    run("cmake", "-S", ROOT, "-B", build, "-G", "Ninja",
        "-DCMAKE_TOOLCHAIN_FILE=" + checked(ndk/"build/cmake/android.toolchain.cmake").as_posix(),
        "-DCMAKE_MAKE_PROGRAM=" + Path(shutil.which("ninja")).as_posix(),
        "-DGLSLC_EXECUTABLE=" + Path(shutil.which("glslc")).as_posix(),
        "-DFORZERO_SDL_AAR=" + sdl.as_posix(), "-DCMAKE_BUILD_TYPE=Release",
        *options,
        "-DANDROID_PLATFORM=android-28", "-DANDROID_ABI="+ABI, "-DANDROID_STL=c++_static",
        "-DFORZERO_REQUIRE_GAME=ON")
    run("cmake", "--build", build, "--target", "forzero_app", "--parallel", jobs)


def soak_manifest(source: Path, output: Path, smoke: bool):
    android="http://schemas.android.com/apk/res/android"
    ET.register_namespace("android",android)
    def attribute(name): return "{"+android+"}"+name
    tree=ET.parse(source)
    root=tree.getroot()
    root.set("package",SOAK_PACKAGE)
    for permission in root.findall("uses-permission"):
        if permission.get(attribute("name"))=="android.permission.INTERNET":
            root.remove(permission)
    application=root.find("application")
    for provider in application.findall("provider"):
        if provider.get(attribute("name"))=="org.forzero.ride.ChallengeProvider":
            provider.set(attribute("authorities"),SOAK_PACKAGE+".challenge")
    application.set(attribute("debuggable"),"true")
    application.set(attribute("label"),"FORZERO 2 QA 61s" if smoke else "FORZERO 2 QA")
    activity=application.find("activity")
    activity.set(attribute("name"),"org.forzero.ride."+("SoakSmokeActivity" if smoke else "SoakActivity"))
    tree.write(output,encoding="utf-8",xml_declaration=True)


def pack(build: Path, ndk: Path, sdl: Path, platform: Path, bt: Path, out: Path, tmp: Path,
         tools: Path = TOOLS, *, soakcheck=False, soak_smoke=False, fsr31: Path | None = None):
    if soak_smoke and not soakcheck:
        raise ValueError("Smoke mode is only available for the isolated QA package")
    if soakcheck and ABI!=("x86_64" if soak_smoke else "arm64-v8a"):
        raise ValueError("Wrong target ABI for the isolated QA package")
    src = ROOT / "platform/android"
    classes = tmp / "classes"
    classes.mkdir()
    api = checked(platform / "android.jar")
    sdl_java = checked(sdl / "classes.jar")
    java = [src/"RideActivity.java", src/"ContentInstall.java", src/"ChallengeProvider.java"]
    manifest = src/"AndroidManifest.xml"
    if soakcheck:
        java.append(src/"SoakActivity.java")
        if soak_smoke:
            java.append(src/"SoakSmokeActivity.java")
        manifest=tmp/"AndroidManifest.xml"
        soak_manifest(src/"AndroidManifest.xml",manifest,soak_smoke)
    elif ABI == "x86_64":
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
    if not soakcheck:
        build_host("forzero_scenes", "forzero_transfers", "forzero_paints")
    files = content(build)
    if soakcheck and "assets/maps/tai-tam-tuk/scene.fztr" not in files:
        raise RuntimeError("Soak package requires the paired Tai Tam transfer cache")
    binary_licenses = common_binary_license_files(ROOT)
    generated_licenses = common_generated_licenses(ROOT)
    if fsr31:
        sdl_library = tmp / "libSDL3.so"
        run(llvm/"llvm-strip.exe", "--strip-unneeded", "-o", sdl_library,
            checked(fsr31 / "sdl/libSDL3.so"))
        binary_licenses["fsr31.txt"] = checked(fsr31 / "sdk/LICENSE.txt")
    else:
        sdl_library = checked(sdl/f"prefab/modules/SDL3-shared/libs/android.{ABI}/libSDL3.so")
    with ZipFile(apk, "a", compression=ZIP_DEFLATED, compresslevel=5) as z:
        z.write(tmp/"classes.dex", "classes.dex")
        z.write(tmp/"libmain.so", f"lib/{ABI}/libmain.so", compress_type=ZIP_STORED)
        z.write(sdl_library, f"lib/{ABI}/libSDL3.so", compress_type=ZIP_STORED)
        for name, path in binary_licenses.items():
            z.write(path, "assets/licenses/"+name)
        z.write(checked(tools/"SDL3-devel-3-zip/LICENSE.txt"), "assets/licenses/SDL3.txt")
        for name, data in generated_licenses.items():
            z.writestr("assets/licenses/"+name, data)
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
    expected_package=SOAK_PACKAGE if soakcheck else "org.forzero.ride"
    if f"name='{expected_package}'" not in package or f"versionCode='{BUILD}'" not in package or f"versionName='{VERSION}'" not in package:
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
    parser.add_argument("--tools-dir", type=Path, default=None, help="Override read-only mobile-tools directory")
    parser.add_argument("-j",type=int,default=10)
    args=parser.parse_args()
    restore_content(runtime_only=True)
    if args.prepare:
        prepare()
    if args.emulator:
        ABI="x86_64"
    tools = args.tools_dir.resolve() if args.tools_dir else TOOLS
    build=ROOT/("build-emulator" if args.emulator else "build-android")
    ndk=tools/"android-ndk-r30-windows-zip/android-ndk-r30"
    sdl=tools/"sdl-android"
    native(build,ndk,sdl,args.j)
    with TemporaryDirectory(prefix="package-",dir=build) as tmp:
        pack(build,ndk,sdl,tools/"platform-36_r02-zip/android-36",tools/"build-tools_r36_windows-zip/android-16",
             (build/EMULATOR if args.emulator else ROOT/"build/delivery"/APK_NAME),Path(tmp),tools=tools)
    if args.emulator:
        from release_retention import record_emulator
        try:
            record_emulator(build/EMULATOR)
        except (OSError, ValueError, TypeError, KeyError) as error:
            print("Skipped emulator cleanup:", error)
