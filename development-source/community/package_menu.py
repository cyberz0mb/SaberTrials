from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import argparse
import os
from stage import ROOT, menu

def build(baseline,dest):
    art=ROOT/"assets/runtime-packages/community"
    extras={p.relative_to(art).as_posix():p for p in art.rglob("*") if p.is_file()}
    stage_art=Path(__file__).resolve().parent/"profile-stage-assets"
    extras.update({p.relative_to(stage_art).as_posix():p for p in stage_art.rglob("*") if p.is_file()})
    temp=dest.with_suffix(".writing")
    with ZipFile(baseline) as src,ZipFile(temp,"w",compression=ZIP_DEFLATED,compresslevel=6) as out:
        out.comment=src.comment
        for e in src.infolist():
            if e.filename in extras:continue
            data=src.read(e)
            if e.filename=="ui/jamp/main.menu":data=menu(data.decode("utf8")).encode("utf8")
            out.writestr(e,data)
        for n,p in sorted(extras.items()):out.writestr(n,p.read_bytes())
    with ZipFile(temp) as z:
        assert z.testzip() is None and "gfx/st_identity/flags.png" in z.namelist()
        assert z.read("ui/jamp/main.menu").count(b'name community rect')==2
    os.replace(temp,dest)

if __name__=="__main__":
    ap=argparse.ArgumentParser();ap.add_argument("baseline",type=Path);ap.add_argument("dest",type=Path)
    args=ap.parse_args();build(args.baseline,args.dest)
