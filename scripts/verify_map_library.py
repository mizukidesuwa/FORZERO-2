"""Local maps in the native client. All writes stay in a new evidence directory."""
import json
from zipfile import ZipFile
from verify import ROOT, BUILD, Report, rotate

def fixtures(dest):
    dest.mkdir()
    version=json.loads((ROOT/"version.json").read_text())["version"]
    with ZipFile(BUILD/"map-kit"/f"FORZERO-2-map-kit-{version}.zip") as kit:
        for name in kit.namelist():
            if name.startswith("examples/") or name=="tai-tam-tuk.json":
                data=kit.read(name)
                if name=="tai-tam-tuk.json":
                    data=json.dumps(dict(json.loads(data),id="hong-kong-example"),separators=(",",":"),ensure_ascii=False).encode()
                (dest/name.split("/")[-1]).write_bytes(data)
    deck=json.loads((dest/"deck.json").read_bytes())
    def save(name,/,size=0,**patch):
        data=json.dumps(dict(deck,**patch),ensure_ascii=False,separators=(",",":")).encode()
        (dest/f"{name}.json").write_bytes(data.ljust(size))
    save("next",mapRevision="A..b")
    save("long",id="m"*48,mapRevision="R"*64)
    save("reserved",id="whut")
    save("retired",id="szu")
    save("conflict",name="Different")
    save("oversize",(16 << 20)+1)
    save("at-limit",16 << 20,mapRevision="wide")
    save("invalid",assetVersion=999)
    (dest/"utf8.json").write_bytes(b'{"id":"bad","name":"\xff"}')
    for i in range(16):
        save(str(i),mapRevision=f"r{i}")
        if i<7: save(f"large{i}",240001,mapRevision=f"r{i}")
    with ZipFile(BUILD/"map-kit"/f"FORZERO-2-map-kit-{version}.zip") as kit:
        story=kit.read("stories/deck-story.json").decode("utf8")
    (dest/"story.json").write_text(story,encoding="utf8")
    (dest/"absent.json").write_text(story.replace("fixture-deck","missing"),encoding="utf8")

def main():
    report=Report()
    kit=ROOT/"tools/map-kit/scripts"
    checker=BUILD/"forzero_map_package_check.exe"
    dest=report.folder/"fixtures"
    fixtures(dest)
    report.run("bundle","node",kit/"native/build-importer.mjs","--check")
    report.run("library",checker,"--library",dest)
    quarry=dest/"quarry.json"
    report.run("large-fixture","node",kit/"verify-capacity.mjs","--fixture",quarry)
    report.run("rooms",BUILD/"forzero_friends_check.exe","--room-maps",dest,quarry)
    if report.game("large-install","library="+quarry.as_posix()):
        large=next((report.folder/"large-install/profiles").glob("verify-*"))
        if (large/"exchange/FORZERO-map.json").read_bytes()!=quarry.read_bytes():
            raise ValueError("Large map export changed the original file")
        report.game("large-restart","library="+large.as_posix())
    for name in ["cycle-crossing","deck","straight","harbor","riverworks","tai-tam-tuk"]:
        report.run(name,checker,"--compile",dest/(name+".json"),report.folder/name)
    if report.game("install","library="+(dest/"cycle-crossing.json").as_posix()):
        profile=next((report.folder/"install/profiles").glob("verify-*"))
        exchange=profile/"exchange"
        if (exchange/"original.json").read_bytes()!=(exchange/"FORZERO-map.json").read_bytes():
            raise ValueError("Export changed the original file")
        report.game("restart","library="+profile.as_posix(),size=(720,960))
        edited=report.folder/"edited.json"
        if report.run("editor","node",kit/"verify-map-author-editor.mjs",exchange/"FORZERO-map-editor.html",edited):
            report.run("edited",checker,"--compile",edited,report.folder/"edited")
    code=report.result()
    if code==0: rotate(report.folder,series="map-library")
    return code

if __name__=="__main__":
    raise SystemExit(main())
