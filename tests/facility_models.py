"""Check one GC_MODELS=1 client log against every playable building level."""
import csv
from pathlib import Path
import sys


def verify(log):
    with Path("data/rules/buildings.csv").open(encoding="utf-8-sig") as rules:
        expected = {(row["id"], level) for row in csv.DictReader(rules)
                    for level in range(int(row["level"]), 8)}
    seen = {}
    for line in log.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line.startswith("facility "):
            continue
        _, name, level, near, far, rotating = line.split()
        key = name, int(level)
        close, distant, head = int(near), int(far), int(rotating)
        if key in seen or key not in expected:
            raise ValueError(f"Duplicate or unexpected model {key}")
        if not (0 < distant < close and 0 <= head < close):
            raise ValueError(f"Invalid triangle counts in {line}")
        if (head > 0) != (name in {"radar", "sam", "turret"}):
            raise ValueError(f"Unexpected rotating assembly in {line}")
        seen[key] = close, distant
    if expected - seen.keys():
        raise ValueError(f"Missing models {sorted(expected - seen.keys())}")
    return seen


if __name__ == "__main__":
    counts = verify(Path(sys.argv[1]))
    print(f"Checked {len(counts)} building models and their distant meshes")
