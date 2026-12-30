"""Compares the compiled shaders before and after a change.

    python tools/shader_ab.py before     report on the shaders as they are built now
    (change a shader and build)
    python tools/shader_ab.py compare    report again, and say what differs

The reports are what the graphics driver makes of each fragment shader, not the SPIR-V: the card's
own instructions and the registers they take. Only AMD's drivers give them. Everything goes to
testcards/local/shader_ab/, which git ignores. It says nothing about time or about the picture:
measure the one, and use tools/ab.py for the other.
"""
import argparse
import difflib
import os
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "Release" / "crt-me.exe"
OUT = ROOT / "testcards" / "local" / "shader_ab"
CARD = ROOT / "testcards" / "c64-pal.png"


def report(folder):
    """Has the program draw one picture, which builds every pipeline, each reported into folder."""
    if not EXE.exists():
        sys.exit("Build the program first.")
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    picture = OUT / "render.png"
    subprocess.run([str(EXE), "--render", str(CARD), str(picture), "640", "480"], check=True,
                   env={**os.environ, "CRTME_SHADER_REPORT": str(folder)})
    if not any(folder.glob("*.isa")):
        sys.exit("The graphics driver gave no disassembly. Only AMD's drivers do.")


def instructions(path):
    """The disassembly without encodings, with labels numbered in order: their names are addresses."""
    lines = [re.sub(r"\s*;.*", "", line).strip() for line in path.read_text(errors="replace").splitlines()]
    lines = [line for line in lines if line]
    labels = {}
    for line in lines:
        if line.endswith(":") and line.startswith("_L"):
            labels[line[:-1]] = f"L{len(labels)}"
    return [re.sub(r"_L[0-9a-f]+", lambda m: labels.get(m.group(), m.group()), line) for line in lines]


def measure(folder, name):
    code = instructions(folder / f"{name}.isa")
    vgprs, sgprs = map(int, (folder / f"{name}.registers").read_text().split())
    narrow = any("W32" in line for line in code)
    # RDNA 2's limits: 16 waves to a SIMD, whose registers are handed out in blocks.
    block, registers = (16, 1024) if narrow else (8, 512)
    waves = min(16, registers // (-(-vgprs // block) * block))
    count = sum(not line.endswith(":") for line in code)
    return code, {"instructions": count, "vgprs": vgprs, "sgprs": sgprs, "waves": waves}


def compare():
    before, after, diffs = OUT / "before", OUT / "after", OUT / "diff"
    if not any(before.glob("*.isa")):
        sys.exit("Nothing to compare with. Run: python tools/shader_ab.py before (and then change and build)")
    report(after)
    shutil.rmtree(diffs, ignore_errors=True)
    diffs.mkdir(parents=True)
    names = sorted({p.stem for p in before.glob("*.isa")} | {p.stem for p in after.glob("*.isa")})
    print(f"{'shader (and target format)':28} {'instructions':>14} {'VGPRs':>10} {'SGPRs':>10} {'waves*':>8}")
    same = 0
    for name in names:
        if not (before / f"{name}.isa").exists() or not (after / f"{name}.isa").exists():
            print(f"{name:28} only {'after' if (after / f'{name}.isa').exists() else 'before'}")
            continue
        old_code, old = measure(before, name)
        new_code, new = measure(after, name)
        if old_code == new_code and old == new:
            same += 1
            continue

        def change(key):
            return str(old[key]) if old[key] == new[key] else f"{old[key]}>{new[key]}"

        print(f"{name:28} {change('instructions'):>14} {change('vgprs'):>10} {change('sgprs'):>10} {change('waves'):>8}")
        text = "\n".join(difflib.unified_diff(old_code, new_code, "before", "after", lineterm="", n=3))
        (diffs / f"{name}.diff").write_text(text + "\n")
    print(f"{same} of {len(names)} unchanged.")
    if same < len(names):
        print(f"* wave occupancy, estimated from RDNA 2's limits. Disassembly differences: {diffs}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("step", choices=["before", "compare"])
    if parser.parse_args().step == "compare":
        return compare()
    OUT.mkdir(parents=True, exist_ok=True)
    report(OUT / "before")
    print(f"Reported on the shaders in {OUT / 'before'}. Change, build, then: python tools/shader_ab.py compare")


if __name__ == "__main__":
    main()
