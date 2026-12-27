"""Download the raw geographic sources for a map region.

Usage: python -I fetch_geodata.py <raw_dir>

Every source goes in its own folder under <raw_dir>. A manifest with the URL, size and
SHA-256 of each file is written to <raw_dir>/manifest.json so a map build can be traced
back to the exact inputs.
"""
import hashlib
import json
import math
import sys
import time
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

# Region: the whole of Saudi Arabia. Keep in step with build_map.py.
LON0, LON1, LAT0, LAT1 = 34.1, 56.1, 15.9, 32.6
ZOOM = 7  # about 1.1 km per pixel at this latitude

NE = "https://naciscdn.org/naturalearth/10m"
NATURAL_EARTH = {
    "ne_10m_admin_0_countries": f"{NE}/cultural/ne_10m_admin_0_countries.zip",
    "ne_10m_populated_places": f"{NE}/cultural/ne_10m_populated_places.zip",
    "ne_10m_roads": f"{NE}/cultural/ne_10m_roads.zip",
    "ne_10m_airports": f"{NE}/cultural/ne_10m_airports.zip",
    "ne_10m_ports": f"{NE}/cultural/ne_10m_ports.zip",
    "ne_10m_geography_regions_polys": f"{NE}/physical/ne_10m_geography_regions_polys.zip",
}
TERRAIN = "https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png"


def get(url: str) -> bytes:
    for attempt in range(4):
        try:
            with urllib.request.urlopen(url, timeout=60) as r:
                return r.read()
        except OSError:
            if attempt == 3:
                raise
            time.sleep(1.5 * (attempt + 1))
    raise AssertionError


def tile_x(lon: float) -> int:
    return int((lon + 180.0) / 360.0 * 2**ZOOM)


def tile_y(lat: float) -> int:
    return int((1.0 - math.asinh(math.tan(math.radians(lat))) / math.pi) / 2.0 * 2**ZOOM)


def main() -> None:
    raw = Path(sys.argv[1])
    manifest = {}

    def save(path: Path, url: str) -> None:
        if not path.exists():
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(get(url))
        data = path.read_bytes()
        manifest[path.relative_to(raw).as_posix()] = {
            "url": url, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}

    pool = ThreadPoolExecutor(max_workers=8)
    list(pool.map(lambda n: save(raw / n / f"{n}.zip", NATURAL_EARTH[n]), NATURAL_EARTH))
    for name in NATURAL_EARTH:
        archive = raw / name / f"{name}.zip"
        with zipfile.ZipFile(archive) as z:
            for member in z.namelist():
                # Only the flat shapefile parts are wanted; anything with a path is skipped.
                if "/" not in member and "\\" not in member and member.startswith(name):
                    (archive.parent / member).write_bytes(z.read(member))
        print(f"{name}: {archive.stat().st_size / 1e6:.1f} MB")

    tiles = [(x, y) for y in range(tile_y(LAT1), tile_y(LAT0) + 1)
             for x in range(tile_x(LON0), tile_x(LON1) + 1)]
    list(pool.map(lambda t: save(raw / "terrain" / f"{ZOOM}_{t[0]}_{t[1]}.png",
                                 TERRAIN.format(z=ZOOM, x=t[0], y=t[1])), tiles))
    size = sum(v["bytes"] for k, v in manifest.items() if k.startswith("terrain/"))
    print(f"terrain: {len(tiles)} tiles, {size / 1e6:.1f} MB")

    (raw / "manifest.json").write_text(json.dumps(dict(sorted(manifest.items())), indent=1), encoding="utf-8")


if __name__ == "__main__":
    main()
