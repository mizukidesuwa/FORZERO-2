"""Windows SDL picker round trip. Only address the isolated game's own dialogs."""
import argparse
import ctypes as c
from ctypes import wintypes as w
import subprocess
import time
from verify import ROOT, BUILD, evidence_dir
from capture_retention import rotate

user=c.WinDLL("user32")
callback=c.WINFUNCTYPE(w.BOOL,w.HWND,w.LPARAM)
user.GetDlgItem.restype=w.HWND
user.SendMessageW.argtypes=(w.HWND,w.UINT,w.WPARAM,w.LPCWSTR)
user.PostMessageW.argtypes=(w.HWND,w.UINT,w.WPARAM,w.LPARAM)

def window_class(handle):
    name=c.create_unicode_buffer(100)
    user.GetClassNameW(w.HWND(handle),name,len(name))
    return name.value

def choose(process,path,previous=None):
    until=time.monotonic()+28
    while time.monotonic()<until and process.poll() is None:
        dialogs=[]
        @callback
        def match(handle,_):
            pid=w.DWORD()
            user.GetWindowThreadProcessId(w.HWND(handle),c.byref(pid))
            if pid.value==process.pid and handle!=previous and window_class(handle)=="#32770":
                dialogs.append(handle)
            return True
        user.EnumWindows(match,0)
        for dialog in dialogs:
            edits=[]
            @callback
            def child(handle,_):
                if window_class(handle)=="Edit" and user.IsWindowVisible(w.HWND(handle)):
                    edits.append(handle)
                return True
            user.EnumChildWindows(w.HWND(dialog),child,0)
            if len(edits)!=1 or not user.GetDlgItem(w.HWND(dialog),1):
                continue
            time.sleep(.3)
            if not user.SendMessageW(edits[0],0x000c,0,str(path)):
                raise RuntimeError("Could not fill filename")
            user.PostMessageW(dialog,0x0111,1,user.GetDlgItem(w.HWND(dialog),1))
            print("Selected",path,flush=True)
            return dialog
        time.sleep(.15)
    raise RuntimeError("No file dialog for test process")

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--visible",action="store_true",required=True,help="Open real Windows file dialogs")
    parser.add_argument("--large",action="store_true",help="Import a bridge map larger than the old picker limit")
    args=parser.parse_args()
    folder=evidence_dir("acceptance")
    source=folder/"白石天桥.json"
    if args.large:
        subprocess.run(["node",ROOT/"tools/map-kit/scripts/verify-capacity.mjs","--room-fixture",source],
                       cwd=ROOT,check=True)
    else:
        source.write_bytes((ROOT/"tools/map-kit/scripts/fixtures/cycle-crossing-ugc.json").read_bytes())
    output=folder/"导出副本.json"
    with (folder/"picker.log").open("wb") as log:
        game=subprocess.Popen([BUILD/"FORZERO 2.exe","--verify-map-dialog","--visible","--no-audio",
            "--width=1024","--height=640","--save-dir="+str(folder/"profile"),
            "--capture-dir="+str(folder)],cwd=ROOT,stdout=log,stderr=subprocess.STDOUT)
        try:
            choose(game,output,choose(game,source))
            if game.wait(timeout=20) or source.read_bytes()!=output.read_bytes():
                raise RuntimeError("System picker round trip failed")
        finally:
            if game.poll() is None:
                game.terminate()
                game.wait(timeout=10)
    print("[PASS] Windows native JSON import and export, byte-identical")
    rotate(folder,series="map-picker")

if __name__=="__main__":
    main()
