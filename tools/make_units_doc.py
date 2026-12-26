"""Writes docs/08-units.md from the unit files: run it after changing one.
It also renders each set into docs/images/units, so it needs Pillow and a built crt-me.exe.

    python tools/make_units_doc.py

What backs each figure is listed below, in K; anything not there is marked as assumed."""
import json, os, re, pathlib, subprocess, sys, tempfile
from PIL import Image
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent))
from mask_sheet import SCREENS  # common screens and their pixels to a millimetre
os.chdir(pathlib.Path(__file__).resolve().parent.parent)
U=pathlib.Path("units")
S,M,F,R,W,A="Sourced","Measured from photos","Fitted to photos","From a related model","Weak: general or second-hand","Arbitrary (assumed)"
I="Inferred from a specification"
FORUM="[libretro photo thread](https://forums.libretro.com/t/calling-all-crt-owners-photos-please/36593)"
WACK="[wackoid photos](https://wackoid.com/game/10-pictures-that-show-why-crt-tvs-are-better-for-gaming/)"
BR="[khaz's post](https://www.retrogameboards.com/t/project-help-crt-4-3-circles-photo-gallery/708)"
def link(u,t): return f"[{t}]({u})"
def db(n): return link(f"https://crtdatabase.com/crts/{n}","CRT Database")
WT=link("https://en.wikipedia.org/wiki/Trinitron","Wikipedia: Trinitron"); WG=link("https://en.wikipedia.org/wiki/Aperture_grille","Wikipedia: Aperture grille")
WEGA=link("https://en.wikipedia.org/wiki/FD_Trinitron/WEGA","Wikipedia: WEGA")
JP=link("https://www.sony.co.jp/SonyInfo/News/Press_Archive/199903/99-032/","Sony press release (read as a search summary)")
G4=link("https://www.sony.jp/cat/products/CPD-G420/spec.html","Sony specification page")
MAN=link("https://www.manualslib.com/manual/148557/Sanyo-Ds13320-Ds19310.html","manual (read as a search summary)")
UM=link("https://www.manualslib.com/manual/896391/Commodore-1702.html?page=9","1702 user manual")
AM=link("https://bigbookofamigahardware.com/bboah/Product.aspx?id=850","Big Book of Amiga Hardware")
def x(level,source="",note=""): return (level,source,note)
def diag(n): s=db(n); return x(S,s,"diagonal; millimetres computed at 4:3")
def three(n,keys): return {k:x(S,db(n)) for k in keys}
K={
 "commodore-1084s":{"videoAmp":x(I,link("https://www.manualslib.com/manual/1301572/Commodore-1084s.html?page=18","1084S manual"),"640 lines claimed over RGB"),"screen":x(S,AM,"diagonal; millimetres computed at 4:3"),"type":x(S,AM),"pitchMm":x(S,AM),"inputs":x(S,AM)},
 "commodore-1702":{"screen":diag("commodore/commodore-1702a"),**three("commodore/commodore-1702a",["inputs"]),"type":x(S,UM,"vertical stripe"),"pitchMm":x(S,UM)},
 "philips-17pt1565":{"type":x(M,FORUM),"slotPitchMm":x(M,FORUM,"ratio to the pitch; rough"),"stripeFill":x(M,FORUM,"rough")},
 "philips-21pt4457":{"type":x(M,FORUM),"slotPitchMm":x(M,FORUM,"ratio to the pitch"),"stripeFill":x(F,FORUM),"slotFill":x(F,FORUM),"slotRound":x(M,FORUM,"seen, not measured")},
 "sanyo-ds13320":{"screen":x(S,MAN,"diagonal; millimetres computed at 4:3"),"type":x(R,db("sanyo/sanyo-ds13380")),"pitchMm":x(M,WACK),"inputs":x(W,MAN)},
 "roadstar-ctv-1020":{"screen":x(W,link("https://www.ami64.com/product-page/roadstar-ctv-1020-10-crt-tv","retailer listing"),"diagonal; millimetres computed at 4:3"),"inputs":x(W,link("https://www.ami64.com/product-page/roadstar-ctv-1020-10-crt-tv","retailer listing"),"SCART and aerial; that SCART has no RGB is assumed")},
 "sony-kv-13m51":{**{k:x(F,"two photographs of the sibling KV-13M53","fitted to scanline depth") for k in ("spotDark","spotBright")},"overscan":x(M,"photographs of the sibling KV-13M53","estimated by eye; checked against screenshots, which put across about 1 point high"),"screen":x(R,db("sony/sony-kv-13m53")),"type":x(R,db("sony/sony-kv-13m53")),"pitchMm":x(M,WACK),"inputs":x(R,db("sony/sony-kv-13m53"))},
 "sony-kv-13tr28":{"screen":diag("sony/sony-kv-13tr28"),**three("sony/sony-kv-13tr28",["type","pitchMm","inputs"]),"shape":x(W,WG,"the Trinitron design in general"),"damperWires":x(W,WT,"one wire at 15 inches and below")},
 "sony-kv-1395":{"screen":x(R,db("sony/sony-kv-1367"),"the KV-1367; millimetres computed at 4:3"),"type":x(R,db("sony/sony-kv-1367"),"the KV-1367"),"inputs":x(R,db("sony/sony-kv-1367"),"implied: it says the KV-1367 lacks them"),"shape":x(W,WG,"the Trinitron design in general"),"damperWires":x(W,WT,"one wire at 15 inches and below")},
 "sony-kv-14af1":{"pitchMm":x(M,WACK),"shape":x(W,JP),"inputs":x(W,JP)},
 "sony-kv-20fs100":{"screen":diag("sony/sony-kv-20fs100"),**three("sony/sony-kv-20fs100",["type","inputs"])},
 "sony-kv-27fs100":{"type":x(W,WEGA,"the model line"),"shape":x(W,WEGA,"the model line"),"damperWires":x(W,WT,"two wires above 15 inches")},
 "sony-kv-27s42":{"screen":diag("sony/sony-kv-27s42"),**three("sony/sony-kv-27s42",["type","pitchMm","inputs"])},
 "sony-pvm-14m4u":{"screen":diag("sony/sony-pvm-14m4u"),**three("sony/sony-pvm-14m4u",["type","pitchMm","inputs"])},
 "brandt-55170rh":{"screen":x(W,BR,"21-inch tube stated; the visible millimetres are assumed"),"horizontalSpot":x(F,BR,"240p Test Suite grid; one set"),"videoAmp":x(F,BR,"cannot be told apart from the spot"),"inputs":x(W,BR,"RGB stated; composite and aerial assumed")},
 "sony-cpd-g420":{"screen":x(S,G4),"type":x(S,G4),"pitchMm":x(S,G4,"page gives 0.24-0.25 mm"),"inputs":x(S,G4),"shape":x(R,db("sony/sony-cpd-g420s"),"the G420S variant")},
}
BASE={"widthMm":270,"heightMm":203,"overscanAcrossPercent":5,"overscanDownPercent":5,"type":"slot","pitchMm":0.6,"slotPitchMm":0.7,"stripeFill":0.7,"slotFill":0.85,"slotRound":0,"damperWires":0,
 "spotDark":0.14,"spotBright":0.21,"horizontalSpot":0.35,"videoAmp":0.3,"shape":"spherical","radiusMm":600,"thicknessMm":11,"index":1.53,"transmission":0.6,"viewingDistanceMm":700,
 "red":[0.63,0.34],"green":[0.31,0.595],"blue":[0.155,0.07],"reflectance":0.35,"whiteNits":100,"persistence":[0.008,0.003,0.002]}
m=re.search(r"kTrail\[3\]\s*=\s*\{([^}]*)\}",open("src/core/tube.h").read())
if m: BASE["persistence"]=[float(v.strip().rstrip("f")) for v in m.group(1).split(",")]
NAMES={"rgb":"RGB","svideo":"S-Video","composite":"composite","rf":"aerial","pal":"PAL","ntsc":"NTSC","c64":"C64","native":"Native"}
files=sorted(U.glob("*.json"),key=lambda f:(f.stem not in("default","generic-14-slot","generic-14-dot"),f.stem))
out=["# TV units: values and where they come from","",
"Every set CRT-me ships with, each figure it uses, and how far to trust it. The values are those of the files in [`units`](../units). Sources are those recorded in the files; most pages were not re-read when this table was made.","",
"| Confidence | Meaning |","|---|---|",
f"| {S} | a public page states it for this model |",f"| {M} | read off public photographs of this set |",f"| {F} | chosen so that the render matches photographs of this set |",f"| {I} | a figure chosen to fit what a public specification claims; the reasoning is ours |",
f"| {R} | stated for a sibling model |",f"| {W} | stated for the design in general, or read only as a search summary, or only part of the value is supported |",f"| {A} | no source: a plausible figure that may well be wrong |","",
"A value marked *default* is not in the set's file and is the program's fallback: the generic slot-mask set's, except that slot ends are square.","",
"**Units of the beam figures:** spot height is a Gaussian sigma in lines of a 240-line picture, spot width and amplifier softness in pixels of a 320-wide picture. They are shares of the screen, so the beam is the same size in millimetres whatever signal or source resolution is used. The exception is *Default*, an invented set taken to be built for the source: with *Native*, its beam figures count the source's own pixels and lines.",""]
index=[]; body=[]

EXE=pathlib.Path("build/Release/crt-me.exe").resolve(); SHOTS=pathlib.Path("docs/images/units"); CARD="testcards/c64-pal.png"
def picture(f,j):
    """Renders the set showing its test card: the C64's on a Commodore monitor, else the program's
    own for the first standard the set takes. Returns what the picture shows, for the caption."""
    inputs=j.get("inputs",["rgb","svideo","composite","rf"])
    connection=next(i for i in ("rgb","svideo","composite","rf") if i in inputs)
    signals=j.get("signals",["pal","ntsc","c64","native"])
    c64=f.stem.startswith("commodore")
    standard="c64" if c64 else signals[0]
    screen={"widthMm":BASE["widthMm"],"heightMm":BASE["heightMm"],**j.get("screen",{})}
    per_mm=dict(SCREENS)["1080p"]
    with tempfile.TemporaryDirectory() as folder:
        out=pathlib.Path(folder)/"out.png"
        subprocess.run([str(EXE),"--render",CARD,str(out),str(round(screen["widthMm"]*per_mm)),str(round(screen["heightMm"]*per_mm)),"--room","0","--unit",str(f),"--caption",j["name"],"--standard",standard,"--input",connection]+([] if c64 else ["--test-card"]),check=True)
        SHOTS.mkdir(parents=True,exist_ok=True)
        full=Image.open(out).convert("RGB")
        full.resize((440,round(440*full.height/full.width)),Image.LANCZOS).save(SHOTS/f"{f.stem}.jpg",quality=90)
    return f"{'The C64 test card' if c64 else f'The {NAMES[standard]} test card'} over {NAMES[connection]}"

for f in files:
    j=json.loads(f.read_text()); stem=f.stem
    flat=dict(BASE); given=set()
    for sec in ("screen","mask","beam","glass","phosphor"):
        for k,v in j.get(sec,{}).items(): flat[k]=v; given.add(k)
    mask=flat["type"]
    rows=[("Picture size","screen",f"{flat['widthMm']} × {flat['heightMm']} mm","widthMm" in given),("Mask type","type",{"slot":"slot","grille":"aperture grille","dot":"dot"}[mask],"type" in given),("Mask pitch","pitchMm",f"{flat['pitchMm']} mm","pitchMm" in given)]
    rows.insert(1,("Overscan (across, down)","overscan",f"{flat['overscanAcrossPercent']}%, {flat['overscanDownPercent']}% at each edge","overscanAcrossPercent" in given))
    if mask=="slot": rows.append(("Slot pitch","slotPitchMm",f"{flat['slotPitchMm']} mm","slotPitchMm" in given))
    rows.append(("Dot size" if mask=="dot" else "Stripe fill","stripeFill",str(flat["stripeFill"]),"stripeFill" in given))
    if mask=="slot": rows+=[("Slot fill","slotFill",str(flat["slotFill"]),"slotFill" in given),("Slot end rounding","slotRound",str(flat["slotRound"]),"slotRound" in given)]
    if mask=="grille": rows.append(("Damper wires","damperWires",str(flat["damperWires"]),"damperWires" in given))
    for label,k in (("Spot height, dim","spotDark"),("Spot height, bright","spotBright"),("Spot width","horizontalSpot"),("Amplifier softness","videoAmp")): rows.append((label,k,str(flat[k]),k in given))
    rows.append(("Face shape","shape",flat["shape"],"shape" in given))
    if flat["shape"]!="flat": rows.append(("Face radius","radiusMm",f"{flat['radiusMm']} mm","radiusMm" in given))
    for label,k,unit in (("Glass thickness","thicknessMm"," mm"),("Refractive index","index",""),("Glass transmission","transmission",""),("Viewing distance","viewingDistanceMm"," mm")): rows.append((label,k,f"{flat[k]}{unit}",k in given))
    ph="; ".join(f"{c} {flat[c][0]}, {flat[c][1]}" for c in ("red","green","blue"))
    rows+=[("Phosphor colours (CIE x, y)","phosphor",ph,"red" in given),("Screen reflectance","reflectance",str(flat["reflectance"]),"reflectance" in given),("White brightness, whole screen","whiteNits",f"{flat['whiteNits']} cd/m²","whiteNits" in given),("Phosphor trail (R, G, B)","persistence",", ".join(str(v) for v in flat["persistence"]),"persistence" in given)]
    rows.append(("Inputs","inputs",", ".join(NAMES[i] for i in j.get("inputs",["rgb","svideo","composite","rf"])),"inputs" in j))
    rows.append(("Signals","signals",", ".join(NAMES[i] for i in j.get("signals",["pal","ntsc","c64","native"])),"signals" in j))
    anchor=re.sub(r"[^a-z0-9 -]","",j["name"].lower()).replace(" ","-")
    index.append(f"- [{j['name']}](#{anchor})")
    shown=picture(f,j)
    body+=["",f"## {j['name']}","",f"[`{f.name}`](../units/{f.name}). {j.get('notes','')}","",
        f"![{shown} on the {j['name']}](images/units/{f.stem}.jpg)","",f"*{shown}, as simulated: not a photograph of the set.*","",
        "| Measurement | Value | Confidence | Public source |","|---|---|---|---|"]
    for label,k,value,isgiven in rows:
        level,source,note=K.get(stem,{}).get(k,x(A))
        if k=="overscan" and level==A: note="nothing hidden: a computer monitor, or a made-up set" if not flat["overscanAcrossPercent"] else "a usual figure for a set of the time, not measured on this one"
        src="; ".join(t for t in (source,note) if t) or "none"
        body.append(f"| {label} | {value}{'' if isgiven else ' *(default)*'} | {level} | {src} |")
out+=["## What is measured","",
    "The names are the settings in a unit file. The drawings are not to scale.","",
    "![Where the screen size, face shape, radius, thickness and viewing distance are measured](images/units-glass.svg)","",
    "![Where the mask pitch, slot sizes and beam spot are measured](images/units-mask.svg)","","## Units",""]
pathlib.Path("docs/08-units.md").write_text("\n".join(out+index+body)+"\n",encoding="utf-8")
