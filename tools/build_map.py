"""Build the Saudi Arabia battle map from the raw geographic sources.

Usage: python -I build_map.py <raw_dir> <out_dir> [preview.png]

Outputs
  saudi.gcmap   header + elevation grid (int16 metres) + terrain class grid (uint8)
  lines.bin     roads and the national border as polylines in cell coordinates
  sites.csv     cities that can be captured, plus the protected holy cities
  oil.csv       wells on the real oil and gas fields, one row per well
  albedo.png    ground colour, normal.png  surface normals (both from the elevation data)
"""
import collections
import csv
import math
import struct
import sys
from pathlib import Path

import numpy as np
import shapefile
from PIL import Image, ImageDraw

LON0, LON1, LAT_TOP = 34.1, 56.1, 32.476
W, H = 448, 368                       # simulation cells
LAT_MID = 24.238
KM_PER_DEG = 111.32
CELL_KM = (LON1 - LON0) * KM_PER_DEG * math.cos(math.radians(LAT_MID)) / W
LAT_BOTTOM = LAT_TOP - H * CELL_KM / KM_PER_DEG
VERTS = 2                             # elevation samples per cell edge
TEX_W, TEX_H = 2048, round(2048 * H / W)
EXAGGERATION = 8.0                    # vertical exaggeration, applied by the game
ZOOM = 7

SEA, PLAIN, SAND, ROUGH, MOUNTAIN, OUTSIDE, PROTECTED = range(7)
ROAD = 0x80
PROTECTED_RADIUS = 4.0                # cells
MIN_SITE_SPACING = 9.0                # cells

# Corrections to Natural Earth. Key: Natural Earth NAME. Value: (id, English, Arabic) or None to drop.
PLACE_FIXES = {
    "An Nabk": ("qurayyat", "Al Qurayyat", "القريات"),          # the city at this position
    "Sakakah": ("sakaka", "Sakaka", "سكاكا"),
    "Yanbu al Bahr": ("yanbu", "Yanbu", "ينبع"),
    "Dawmat al Jandal": None,                                   # next to Sakaka
    "Qal at Bishah": ("bisha", "Bisha", "بيشة"),
    "At Taif": ("taif", "Taif", "الطائف"),
    "Najran": ("najran", "Najran", "نجران"),
    "Al Quwayiyah": ("quwayiyah", "Al Quwayiyah", "القويعية"),
    "Al Hillah": None,                                          # population is clearly wrong
    "Al Mubarraz": None, "Al-Qatif": None, "Az Zahran": None,   # merged into Hofuf / Dammam
    "Buraydah": ("buraydah", "Buraydah", "بريدة"),
    "Hail": ("hail", "Ha'il", "حائل"),
    "Arar": ("arar", "Arar", "عرعر"),
    "Rafha": ("rafha", "Rafha", "رفحاء"),
    "Al Kharj": ("kharj", "Al Kharj", "الخرج"),
    "Dammam": ("dammam", "Dammam", "الدمام"),
    "Hafar al Batin": ("hafar", "Hafar al-Batin", "حفر الباطن"),
    "Al Jubayl": ("jubail", "Jubail", "الجبيل"),
    "Al Qunfudhah": ("qunfudhah", "Al Qunfudhah", "القنفذة"),
    "Hofuf": ("hofuf", "Hofuf", "الهفوف"),
    "Al Wajh": ("wajh", "Al Wajh", "الوجه"),
    "Abha": ("abha", "Abha", "أبها"),
    "Jizan": ("jizan", "Jizan", "جازان"),
    "As Sulayyil": ("sulayyil", "As Sulayyil", "السليل"),
    "Medina": ("madinah", "Madinah", "المدينة المنورة"),
    "Tabuk": ("tabuk", "Tabuk", "تبوك"),
    "Jeddah": ("jeddah", "Jeddah", "جدة"),
    "Makkah": ("makkah", "Makkah", "مكة المكرمة"),
    "Riyadh": ("riyadh", "Riyadh", "الرياض"),
}
# Not in the Natural Earth populated places layer.
EXTRA_PLACES = [("baha", "Al Bahah", "الباحة", 41.465, 20.012, 7),
                ("khafji", "Ras al Khafji", "الخفجي", 48.49, 28.41, 8),  # from the ports layer
                # Real towns of the north-west, so that Tabuk has as much to win around it as Riyadh.
                # Published coordinates, sources in docs/ARCHITECTURE.md.
                ("duba", "Duba", "ضباء", 35.6962, 27.3493, 8), ("haql", "Haql", "حقل", 34.9469, 29.2863, 8),
                ("tayma", "Tayma", "تيماء", 38.5439, 27.6297, 8), ("ula", "Al-Ula", "العلا", 37.9236, 26.6086, 8),
                ("umluj", "Umluj", "أملج", 37.27, 25.02, 8)]
EXTRA_PORTS = [(35.6962, 27.3493)]    # Duba's port is missing from the ports layer
EXTRA_AIRPORTS = [(36.6249, 28.3711)]  # Tabuk's airport is missing from the airports layer
PROTECTED_IDS = {"makkah", "madinah"}

# Field positions are published coordinates (sources: docs/ARCHITECTURE.md). How many wells a field
# has here and how much they yield are game values. Offshore fields get their wells on the coast.
#   id, English, Arabic, kind, latitude, longitude, wells, yield, north-south stretch
OIL_FIELDS = [
    ("ghawar", "Ghawar", "الغوار", "oil", 25.213, 49.2558, 6, 1.3, 2.6),
    ("khurais", "Khurais", "خريص", "oil", 25.0694, 48.195, 4, 1.1, 1.8),
    ("abujifan", "Abu Jifan", "أبو جفان", "oil", 25.0631, 48.0304, 2, 1.0, 1.0),
    ("abqaiq", "Abqaiq", "بقيق", "oil", 26.1687, 49.7841, 3, 1.2, 1.4),
    ("harmaliyah", "Harmaliyah", "الحرملية", "oil", 24.6291, 49.4985, 2, 1.0, 1.0),
    ("hawtah", "Hawtah", "الحوطة", "oil", 22.962567, 46.829426, 3, 1.0, 1.4),
    ("nuayyim", "Nuayyim", "النعيم", "oil", 22.7878, 47.3678, 2, 1.0, 1.0),
    ("shaybah", "Shaybah", "الشيبة", "oil", 22.5104, 53.9520, 5, 1.4, 1.0),
    ("safaniya", "Safaniya", "السفانية", "oil", 28.28, 48.75, 3, 1.2, 1.0),
    ("berri", "Berri", "البري", "oil", 27.1145, 49.6389, 2, 1.1, 1.0),
    ("midyan", "Midyan", "مدين", "gas", 28.1693, 34.8673, 5, 1.4, 1.0),
    ("shaur", "Shaur", "شعور", "gas", 27.5144, 35.5100, 3, 1.4, 1.0),   # published as 26 km north-west of Duba
    ("jalamid", "Jalamid", "الجلاميد", "gas", 31.3912, 40.0981, 3, 1.1, 1.0),
]
WELL_SPACING = 6.0                    # cells: room for a refinery and traffic between pumps
NARROW = {"shaur": 4.5, "midyan": 4.5}  # little level ground between the mountains and the sea
WELL_REACH = 14.0                     # cells: a well further from the published point is dropped
WIDE = {"midyan": 18.0, "shaur": 18.0}  # the Midyan basin goes on inland; Shaur lies offshore and its wells stand along the coast


def to_cell(lon, lat):
    return ((np.asarray(lon) - LON0) / (LON1 - LON0) * W,
            (LAT_TOP - np.asarray(lat)) / (LAT_TOP - LAT_BOTTOM) * H)


class Elevation:
    """Mosaic of Terrarium tiles with bilinear sampling by longitude and latitude."""

    def __init__(self, folder: Path):
        tiles = {}
        for f in folder.glob(f"{ZOOM}_*.png"):
            _, x, y = f.stem.split("_")
            tiles[int(x), int(y)] = np.asarray(Image.open(f).convert("RGB"), dtype=np.float32)
        self.x0, self.y0 = min(x for x, _ in tiles), min(y for _, y in tiles)
        nx, ny = max(x for x, _ in tiles) - self.x0 + 1, max(y for _, y in tiles) - self.y0 + 1
        self.grid = np.zeros((ny * 256, nx * 256), np.float32)
        for (x, y), px in tiles.items():
            metres = px[..., 0] * 256 + px[..., 1] + px[..., 2] / 256 - 32768
            r, c = (y - self.y0) * 256, (x - self.x0) * 256
            self.grid[r:r + 256, c:c + 256] = metres

    def sample(self, lon, lat):
        n = 2**ZOOM * 256
        px = (np.asarray(lon) + 180) / 360 * n - self.x0 * 256 - 0.5
        py = (1 - np.arcsinh(np.tan(np.radians(lat))) / np.pi) / 2 * n - self.y0 * 256 - 0.5
        px = np.clip(px, 0, self.grid.shape[1] - 1.001)
        py = np.clip(py, 0, self.grid.shape[0] - 1.001)
        ix, iy = px.astype(int), py.astype(int)
        fx, fy = px - ix, py - iy
        g = self.grid
        return ((g[iy, ix] * (1 - fx) + g[iy, ix + 1] * fx) * (1 - fy)
                + (g[iy + 1, ix] * (1 - fx) + g[iy + 1, ix + 1] * fx) * fy)


def rings(shape):
    parts = list(shape.parts) + [len(shape.points)]
    return [np.array(shape.points[a:b]) for a, b in zip(parts, parts[1:])]


def raster(shapes, width, height):
    """Rasterise polygons (even-odd per shape, so holes are respected)."""
    out = np.zeros((height, width), bool)
    for shape in shapes:
        layer = np.zeros_like(out)
        for ring in rings(shape):
            x, y = to_cell(ring[:, 0], ring[:, 1])
            im = Image.new("1", (width, height))
            pts = list(zip((x * width / W).tolist(), (y * height / H).tolist()))
            ImageDraw.Draw(im).polygon(pts, fill=1)
            layer ^= np.asarray(im)
        out |= layer
    return out


def main() -> None:
    sys.stdout.reconfigure(encoding="utf-8")
    raw, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)

    def layer(name):
        return shapefile.Reader(str(raw / name / f"{name}.shp"), encoding="utf-8")

    elev = Elevation(raw / "terrain")

    # --- country masks -------------------------------------------------------------------------
    land_shapes, saudi = [], None
    for sr in layer("ne_10m_admin_0_countries").iterShapeRecords():
        b = sr.shape.bbox
        if b[2] < LON0 or b[0] > LON1 or b[3] < LAT_BOTTOM or b[1] > LAT_TOP:
            continue
        land_shapes.append(sr.shape)
        if sr.record["ADM0_A3"] == "SAU":
            saudi = sr.shape
    S = 4                                   # supersampling for area-weighted cell masks
    fine_land = raster(land_shapes, W * S, H * S)
    fine_saudi = raster([saudi], W * S, H * S)

    def coverage(mask):
        return mask.reshape(H, S, W, S).mean(axis=(1, 3))

    land_cell, saudi_cell = coverage(fine_land) >= 0.5, coverage(fine_saudi) >= 0.5

    # --- elevation grid ------------------------------------------------------------------------
    vw, vh = W * VERTS + 1, H * VERTS + 1
    lon = LON0 + np.linspace(0, 1, vw) * (LON1 - LON0)
    lat = LAT_TOP + np.linspace(0, 1, vh) * (LAT_BOTTOM - LAT_TOP)
    metres = elev.sample(*np.meshgrid(lon, lat))
    vx = np.clip(np.arange(vw) * S // VERTS, 0, W * S - 1)
    vy = np.clip(np.arange(vh) * S // VERTS, 0, H * S - 1)
    vert_land = fine_land[np.ix_(vy, vx)]
    # Coastal flats and salt pans sit at or below 0 m; keep land above the water plane.
    metres = np.where(vert_land, np.maximum(metres, 12), np.minimum(metres, -25))

    # --- terrain classes -----------------------------------------------------------------------
    k = 5
    lon_f = LON0 + (np.arange(W * k) + 0.5) / (W * k) * (LON1 - LON0)
    lat_f = LAT_TOP + (np.arange(H * k) + 0.5) / (H * k) * (LAT_BOTTOM - LAT_TOP)
    blocks = elev.sample(*np.meshgrid(lon_f, lat_f)).reshape(H, k, W, k)
    relief = blocks.max(axis=(1, 3)) - blocks.min(axis=(1, 3))
    terrain = np.full((H, W), PLAIN, np.uint8)
    deserts = [sr.shape for sr in layer("ne_10m_geography_regions_polys").iterShapeRecords()
               if any(s in str(sr.record.as_dict()) for s in ("KHALI", "An Nafud"))]
    terrain[coverage(raster(deserts, W * S, H * S)) >= 0.5] = SAND
    terrain[relief > 170] = ROUGH
    terrain[relief > 420] = MOUNTAIN
    terrain[~saudi_cell] = OUTSIDE
    terrain[~land_cell] = SEA

    # --- roads ---------------------------------------------------------------------------------
    road_im = Image.new("1", (W, H))
    draw = ImageDraw.Draw(road_im)
    polylines = []
    for sr in layer("ne_10m_roads").iterShapeRecords():
        b = sr.shape.bbox
        if b[2] < LON0 or b[0] > LON1 or b[3] < LAT_BOTTOM or b[1] > LAT_TOP:
            continue
        major = "Major" in str(sr.record["type"])
        for line in rings(sr.shape):
            x, y = to_cell(line[:, 0], line[:, 1])
            inside = [0 <= a < W and 0 <= c < H and saudi_cell[int(c), int(a)] for a, c in zip(x, y)]
            run = []
            for a, c, ok in list(zip(x, y, inside)) + [(0, 0, False)]:
                if ok:
                    run.append((float(a), float(c)))
                    continue
                if len(run) > 1:
                    draw.line(run, fill=1, width=2)
                    polylines.append((1 if major else 2, run))
                run = []
    road = np.asarray(road_im) & saudi_cell & land_cell

    # --- sites ---------------------------------------------------------------------------------
    places = []
    for sr in layer("ne_10m_populated_places").iterShapeRecords():
        if sr.record["ADM0_A3"] != "SAU":
            continue
        fix = PLACE_FIXES[sr.record["NAME"]]
        if fix:
            places.append((*fix, *sr.shape.points[0], sr.record["SCALERANK"]))
    places += EXTRA_PLACES
    places.sort(key=lambda p: (p[0] not in PROTECTED_IDS, p[5], p[0]))

    def at_home(x, y):                                            # on Saudi ground or at most two cells off its coast
        i, j = int(x), int(y)
        return 0 <= i < W and 0 <= j < H and saudi_cell[max(0, j - 2):j + 3, max(0, i - 2):i + 3].any()

    def points(name):
        return [p for p in (to_cell(*sr.shape.points[0]) for sr in layer(name).iterShapeRecords()) if at_home(*p)]

    airports, ports = points("ne_10m_airports") + [to_cell(*p) for p in EXTRA_AIRPORTS], points("ne_10m_ports") + [to_cell(*p) for p in EXTRA_PORTS]
    near = lambda pts, x, y, r: any(math.hypot(x - a, y - b) < r for a, b in pts)

    sites = []
    for pid, en, ar, plon, plat, rank in places:
        x, y = map(float, to_cell(plon, plat))
        if any(math.hypot(x - s["x"], y - s["y"]) < MIN_SITE_SPACING for s in sites):
            print("dropped, too close to a larger city:", en)
            continue
        cy, cx = np.mgrid[0:H, 0:W]
        ground = saudi_cell & land_cell & (terrain != MOUNTAIN)
        d = np.hypot(cx + 0.5 - x, cy + 0.5 - y) + np.where(ground, 0, 1e6)
        iy, ix = np.unravel_index(np.argmin(d), d.shape)          # snap coastal cities to land
        assert d[iy, ix] < 5, en
        sites.append(dict(id=pid, name_en=en, name_ar=ar, x=ix + 0.5, y=iy + 0.5,
                          tier=1 if rank <= 2 else 2 if rank <= 7 else 3,
                          port=int(near(ports, x, y, 6)), airport=int(near(airports, x, y, 9)),
                          protected=int(pid in PROTECTED_IDS)))
    for s in sites:
        r = np.hypot(cx + 0.5 - s["x"], cy + 0.5 - s["y"])
        if s["protected"]:
            terrain[(r <= PROTECTED_RADIUS) & land_cell] = PROTECTED
        else:
            flat = (r <= 3.2) & saudi_cell & land_cell & (terrain == MOUNTAIN)
            terrain[flat] = ROUGH                                 # cities must be reachable
    road &= terrain != PROTECTED
    cells = terrain | np.where(road, ROAD, 0).astype(np.uint8)

    # --- every site must be reachable by wheeled vehicles from the capital ----------------------
    passable = road | np.isin(terrain, (PLAIN, SAND, ROUGH))
    start = next(s for s in sites if s["id"] == "riyadh")
    seen = np.zeros_like(passable)
    queue = collections.deque([(int(start["y"]), int(start["x"]))])
    seen[queue[0]] = True
    while queue:
        y, x = queue.popleft()
        for ny, nx in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
            if 0 <= ny < H and 0 <= nx < W and passable[ny, nx] and not seen[ny, nx]:
                seen[ny, nx] = True
                queue.append((ny, nx))
    for s in sites:
        if not s["protected"]:
            assert seen[int(s["y"]), int(s["x"])], f"{s['name_en']} is cut off"

    # --- oil wells: 2x2 cells of level, open, connected ground, nearest to the field first ---------
    level = np.maximum(metres, 0) * EXAGGERATION / (CELL_KM * 1000)
    clear = seen & ~road & np.isin(terrain, (PLAIN, SAND, ROUGH))
    wells = []
    for fid, en, ar, kind, flat_, flon, count, rate, stretch in OIL_FIELDS:
        x, y = map(float, to_cell(flon, flat_))
        spots = []
        for j in range(max(2, int(y) - 40), min(H - 4, int(y) + 40)):
            for i in range(max(2, int(x) - 40), min(W - 4, int(x) + 40)):
                if not clear[j:j + 2, i:i + 2].all() or not seen[j - 1:j + 3, i - 1:i + 3].all():
                    continue
                if math.hypot(i + 1 - x, j + 1 - y) <= WIDE.get(fid, WELL_REACH):
                    spots.append((math.hypot((i + 1 - x) * stretch, j + 1 - y), i, j))
        placed = 0
        for d, i, j in sorted(spots):
            v = level[j * VERTS:(j + 2) * VERTS + 1, i * VERTS:(i + 2) * VERTS + 1]
            if v.max() - v.min() > 0.55:
                continue
            if any(math.hypot(i + 1 - s["x"], j + 1 - s["y"]) < (4.1 if fid in NARROW else 5) for s in sites):
                continue
            if any(math.hypot(i - a["x"], j - a["y"]) < NARROW.get(fid, WELL_SPACING) for a in wells):
                continue
            wells.append({"field": fid, "name_en": en, "name_ar": ar, "kind": kind, "x": i, "y": j, "yield": rate})
            placed += 1
            print(f"  {en}: well {placed} is {math.hypot(i + 1 - x, j + 1 - y) * CELL_KM:.0f} km from the published point")
            if placed == count:
                break
        assert placed >= 2, en
        print(f"  {en}: {placed} of {count} wells fit, {len(spots)} open spots")

    # --- textures ------------------------------------------------------------------------------
    tlon = LON0 + (np.arange(TEX_W) + 0.5) / TEX_W * (LON1 - LON0)
    tlat = LAT_TOP + (np.arange(TEX_H) + 0.5) / TEX_H * (LAT_BOTTOM - LAT_TOP)
    tm = elev.sample(*np.meshgrid(tlon, tlat))
    tland, tsaudi = raster(land_shapes, TEX_W, TEX_H), raster([saudi], TEX_W, TEX_H)
    tsand = np.asarray(Image.fromarray(
        (raster(deserts, TEX_W, TEX_H) * 255).astype(np.uint8)).resize((TEX_W // 24, TEX_H // 24),
        Image.Resampling.BOX).resize((TEX_W, TEX_H), Image.Resampling.BICUBIC)) / 255.0

    def ramp(v, stops):
        xs = [s[0] for s in stops]
        return np.stack([np.interp(v, xs, [s[1][i] for s in stops]) for i in range(3)], -1)

    ground = ramp(tm, [(0, (196, 178, 142)), (250, (201, 176, 132)), (600, (188, 158, 115)),
                       (1000, (166, 136, 100)), (1600, (138, 112, 86)), (2200, (112, 104, 78)),
                       (3000, (92, 98, 72))])
    dunes = ramp(tm, [(0, (222, 188, 128)), (400, (216, 166, 102)), (1000, (200, 138, 82))])
    colour = ground * (1 - tsand[..., None]) + dunes * tsand[..., None]
    sea = ramp(tm, [(-2500, (10, 28, 52)), (-600, (14, 46, 78)), (-60, (28, 84, 110)),
                    (0, (64, 132, 142))])
    colour = np.where(tland[..., None], colour, sea)
    foreign = tland & ~tsaudi
    grey = colour.mean(-1, keepdims=True)
    colour = np.where(foreign[..., None], (grey * 0.75 + colour * 0.25) * 0.5, colour)
    Image.fromarray(np.clip(colour, 0, 255).astype(np.uint8)).save(out / "albedo.png", compress_level=6)

    px_m = CELL_KM * 1000 * W / TEX_W
    hm = np.where(tland, np.maximum(tm, 0), 0)
    gy, gx = np.gradient(hm * EXAGGERATION / px_m)
    n = np.stack([-gx, -gy, np.ones_like(gx)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    Image.fromarray(((n * 0.5 + 0.5) * 255).round().astype(np.uint8)).save(out / "normal.png", compress_level=6)

    # --- files ---------------------------------------------------------------------------------
    with open(out / "saudi.gcmap", "wb") as f:
        f.write(struct.pack("<4sIIIIff4d", b"GCMP", 1, W, H, VERTS, CELL_KM * 1000, EXAGGERATION,
                            LON0, LON1, LAT_TOP, LAT_BOTTOM))
        f.write(np.round(metres).astype("<i2").tobytes())
        f.write(cells.astype(np.uint8).tobytes())
    border = [(0, list(zip(*(v.tolist() for v in to_cell(r[:, 0], r[:, 1]))))) for r in rings(saudi)]
    with open(out / "lines.bin", "wb") as f:
        lines = border + polylines
        f.write(struct.pack("<4sI", b"GCLN", len(lines)))
        for kind, pts in lines:
            f.write(struct.pack("<II", kind, len(pts)))
            f.write(np.asarray(pts, "<f4").tobytes())
    with open(out / "sites.csv", "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(sites[0]))
        w.writeheader()
        w.writerows(sites)
    with open(out / "oil.csv", "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(wells[0]))
        w.writeheader()
        w.writerows(wells)

    inside = saudi_cell & land_cell
    names = ["sea", "plain", "sand", "rough", "mountain", "outside", "protected"]
    print(f"cell {CELL_KM:.3f} km, lat {LAT_BOTTOM:.3f}..{LAT_TOP}, area check "
          f"{inside.sum() * CELL_KM**2 / 1e6:.3f} million km2, elevation {metres.min():.0f}..{metres.max():.0f} m")
    print({names[i]: f"{(terrain[inside] == i).mean():.1%}" for i in range(1, 7) if i != 5},
          f"roads {road.sum() / inside.sum():.1%}", f"{len(polylines)} road lines, {len(sites)} sites")

    if len(sys.argv) > 3:
        shade = np.array([[20, 50, 90], [200, 180, 140], [230, 180, 100], [150, 120, 90], [80, 60, 50],
                          [60, 60, 60], [40, 140, 80]], np.uint8)[terrain]
        shade[road] = (30, 30, 30)
        im = Image.fromarray(shade).resize((W * 3, H * 3), Image.Resampling.NEAREST)
        d = ImageDraw.Draw(im)
        for s in sites:
            d.ellipse([s["x"] * 3 - 5, s["y"] * 3 - 5, s["x"] * 3 + 5, s["y"] * 3 + 5], fill=(255, 40, 40))
            d.text((s["x"] * 3 + 7, s["y"] * 3 - 6), s["name_en"], fill=(255, 255, 255))
        im.save(sys.argv[3])


if __name__ == "__main__":
    main()
