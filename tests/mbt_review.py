"""Compare the level-two tank to a clean game copy, using only rendered frames.

Run from the repository root after building the Windows client.
python tests/mbt_review.py PATH_TO_PREPARED_LODS NEW_EVIDENCE_DIRECTORY
Requires Pillow. Supply trusted local GLBs only. This does not install a model.
"""
import argparse
import hashlib
import json
import math
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

SLOT = Path("models/mbt/L2")


def inspect(path):
    raw = path.read_bytes()
    if len(raw) < 20 or struct.unpack_from("<4sII", raw) != (b"glTF", 2, len(raw)):
        raise ValueError(f"{path}: expected binary glTF 2")
    size, kind = struct.unpack_from("<I4s", raw, 12)
    if kind != b"JSON" or size > len(raw) - 20:
        raise ValueError(f"{path}: invalid JSON chunk")
    doc = json.loads(raw[20:20+size])
    if any("uri" in a for k in ("images", "buffers") for a in doc.get(k, [])):
        raise ValueError("Use self-contained files with embedded images and buffers")
    if doc.get("skins") or len(doc["meshes"]) != 2:
        raise ValueError("Two rigid meshes required, hull followed by turret")
    counts = []
    for mesh in doc["meshes"]:
        primitive, = mesh["primitives"]
        attrs = primitive["attributes"]
        if primitive.get("mode", 4) != 4 or not {"POSITION", "NORMAL", "TEXCOORD_0"} <= attrs.keys():
            raise ValueError("Expected triangles with positions, normals and UV0")
        n = doc["accessors"][primitive.get("indices", attrs["POSITION"])]["count"]
        if n <= 0 or n % 3:
            raise ValueError("Invalid triangle count")
        counts.append(n // 3)
    return {"file": path.name, "sha256": hashlib.sha256(raw).hexdigest(),
            "part_triangles": counts, "triangles": sum(counts)}


def scenario():
    # Exercise the real research, factory and production UI before isolated views.
    prefix, marker, _ = Path("tests/ui/tech.txt").read_text().partition("expect mbt == 1")
    if not marker:
        raise RuntimeError("Update review steps for the current production test")
    script = prefix.replace("OUT/", "") + marker + """
chase mbt 7
orbit 2.38 -0.35
wait 3
shot field.png
wait 1
chase mbt 53
wait 3
shot distant.png
wait 1
reveal 1
wait 10
look 245 160 4.4
"""
    for label, level, damage in [("control", 3, 0), ("undamaged", 2, 0),
                                 ("damaged", 2, 0.85), ("restored", 2, 0)]:
        script += f"""clear
exhibit unit 4 0 0 0 0 {damage} 1 {level}
orbit 2.38 -0.35
wait 3
shot {label}.png
wait 1
"""
    for i, name in enumerate(("right", "front", "left", "rear")):
        script += f"orbit {i * math.pi / 2} -0.35\nwait 2\nshot {name}.png\nwait 1\n"
    return script + "quit\n"


def capture(output, source=None):
    output.mkdir()
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        slot = root / "data" / SLOT
        shutil.copytree("data", root / "data",
                        ignore=lambda path, names: ["L2"] if Path(path) == Path("data/models/mbt") else [])
        if source:
            slot.mkdir(parents=True)
            for lod in ("near.glb", "far.glb"):
                shutil.copyfile(source / lod, slot / lod)
        exe = shutil.copy2("bin/H-Hour.exe", root)
        script = root / "review.script"
        script.write_text(scenario(), encoding="ascii")
        log = output / "client.log"
        with log.open("wb") as stream:
            result = subprocess.run([exe, "--size", "1600x900", "--script", str(script)],
                                    cwd=root, stdout=stream, stderr=subprocess.STDOUT, timeout=300)
        for frame in root.glob("*.png"):
            shutil.copyfile(frame, output / frame.name)
        text = log.read_text(errors="replace")
        if result.returncode or "SCRIPT finished, 0 failures" not in text or "Rejected vehicle" in text:
            raise RuntimeError(f"Client failed or rejected a model. See {log}")


def changed(first, second, box=(480, 200, 1120, 700)):
    with Image.open(first) as a, Image.open(second) as b:
        diff = ImageChops.difference(a.convert("RGB").crop(box), b.convert("RGB").crop(box))
        return sum(diff.convert("L").histogram()[18:])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("models", type=Path)
    parser.add_argument("evidence", type=Path)
    args = parser.parse_args()
    near, far = [inspect(args.models / name) for name in ("near.glb", "far.glb")]
    if near["triangles"] > 12000 or far["triangles"] > 3000 or far["triangles"] >= near["triangles"]:
        raise ValueError("LOD budgets or ordering violated")
    out = args.evidence.resolve()
    if out.is_relative_to(Path("data").resolve()):
        raise ValueError("Choose an evidence directory outside data/")
    out.mkdir(parents=True, exist_ok=False)
    base, test = out / "baseline", out / "candidate"
    capture(base)
    capture(test, args.models)
    counts = {k: changed(base / (k+".png"), test / (k+".png"))
              for k in ("field", "distant", "control", "undamaged", "front", "rear", "left", "right")}
    counts["damage_change"] = changed(test / "undamaged.png", test / "damaged.png")
    counts["reset_difference"] = changed(test / "undamaged.png", test / "restored.png")
    checks = {"level3_unchanged": counts["control"] < 100,
              "field_changed": counts["field"] > 150,
              "distant_changed": counts["distant"] > 5,
              "four_views_changed": min(counts[k] for k in ("front", "rear", "left", "right")) > 500,
              "damage_visible": counts["damage_change"] > 50,
              # Ambient lighting changes between frames. Require at least 95%
              # of the damage-related pixel difference to disappear after reset.
              "reset_matches": 20 * counts["reset_difference"] <= counts["damage_change"]}
    report = {"models": [near, far], "changed_pixels": counts, "checks": checks,
              "visual_approval": False, "note": "Exhibit damage is scripted. Review production and field images manually."}
    result = json.dumps(report, indent=2)
    (out / "review.json").write_text(result+"\n")
    print(result)
    if not all(checks.values()):
        raise SystemExit("Review failed. Check for fallback and inspect paired images.")


if __name__ == "__main__":
    main()
