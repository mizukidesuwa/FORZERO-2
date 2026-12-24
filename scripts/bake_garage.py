"""Prove that each standard finish is a pure RGB substitution, then save the substitutions."""
import argparse
from pathlib import Path
import json
from struct import pack, unpack_from
from tempfile import NamedTemporaryFile
from zlib import crc32
from runtime_content import ROOT, PALETTES, checked

GARAGE=ROOT/"assets/garage"


def mesh(name: str, folder: Path):
    data=checked(folder/(name+".fzms")).read_bytes()
    header,version,n=unpack_from("<4sII",data)
    meta=json.loads(checked(folder/(name+".json")).read_text("utf8"))
    crc=crc32(data[140:],crc32(data[:136]))
    if ((header,version)!=(b"FZMS",3) or n>(len(data)-140)//64 or data[56:88].rstrip(b"\0")!=b"garage"
            or data[88:120].rstrip(b"\0")!=name.encode() or unpack_from("<I",data,136)[0]!=crc or crc!=meta["crc"]):
        raise ValueError("Mismatched garage source "+name)
    return data,n,crc


def palettes(folder=GARAGE,verify=False):
    base,parts,base_crc=mesh("classic",folder)
    mesh("shared",folder)  # Different model. Keep its own geometry and part index.
    for name in PALETTES:
        data,n,crc=mesh(name,folder)
        if len(data)!=len(base) or n!=parts:
            raise ValueError("New geometry needs its own model: "+name)
        changes={}
        rebuilt=bytearray(base)
        rebuilt[88:120]=pack("<32s",name.encode())
        rebuilt[136:140]=pack("<I",crc)
        for i in range(parts):
            count,offset=unpack_from("<I8xQ",base,140+64*i+36)
            if offset+44*count>len(base): raise ValueError("Truncated part")
            for at in range(offset+24,offset+count*44,44):
                src,dst=base[at:at+12],data[at:at+12]
                if changes.setdefault(src,dst)!=dst:
                    raise ValueError("Context-dependent paint in "+name)
                if src!=dst: rebuilt[at:at+12]=dst
        if rebuilt!=data: raise ValueError("Non-paint differences in "+name)
        pairs=b"".join(a+b for a,b in sorted(changes.items()) if a!=b)
        payload=pack("<II32s",base_crc,crc,name.encode())+pairs
        result=pack("<4sII",b"FZPT",1,crc32(payload))+payload
        target=folder/(name+".fzpt")
        if verify:
            if checked(target).read_bytes()!=result: raise ValueError("Stale palette "+name)
        else:
            with NamedTemporaryFile("wb",delete=False,dir=folder) as temp:
                temp.write(result)
            Path(temp.name).replace(target)
        print(f"{name}: {n} parts, {len(pairs)//24} replacement colours, {len(data)} -> {len(result)} bytes")


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--check",action="store_true")
    palettes(verify=parser.parse_args().check)
