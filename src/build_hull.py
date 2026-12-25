"""Generate CitadelRun's battleship mesh from cross-sections and panel positions."""

from math import sqrt
from pathlib import Path

vertices = []
faces = []
panels = []
parts = []


def section(points):
    start = len(vertices)
    vertices.extend(points)
    return tuple(range(start, len(vertices)))


def face(indices, color, label, part="PART_HULL"):
    faces.append((tuple(indices), color, label))
    panels.append([])
    parts.append(part)
    return len(faces) - 1


def panel(parent, uv, color, lift=1.5):
    """Map a flat detail to its host quad and lift it above the armor."""
    ids, _, _ = faces[parent]
    a, b, c, d = (vertices[i] for i in ids)
    ab = tuple(y - x for x, y in zip(a, b))
    ac = tuple(y - x for x, y in zip(a, c))
    n = tuple(ab[(i + 1) % 3] * ac[(i + 2) % 3] -
              ab[(i + 2) % 3] * ac[(i + 1) % 3] for i in range(3))
    scale = lift / sqrt(sum(x * x for x in n))
    quad = tuple(tuple(round((1-u)*(1-v)*a[i] + u*(1-v)*b[i] +
                             u*v*c[i] + (1-u)*v*d[i] + n[i]*scale)
                       for i in range(3)) for u, v in uv)
    panels[parent].append((quad, color))


def strip(parent, left, right, start, end, color, lift=1.5):
    panel(parent, [(left, start), (right, start), (right, end), (left, end)],
          color, lift)


def ring(z, width, mid, down, up):
    lower, upper = width - 2*down, width - up
    return section([(-lower, mid-down, z), (lower, mid-down, z),
                    (width, mid, z), (upper, mid+up, z),
                    (-upper, mid+up, z), (-width, mid, z)])


nose = ring(-207, 29, -1, 8, 11)
shoulder = ring(-92, 94, 2, 19, 31)
waist = ring(99, 104, -1, 22, 38)
stern = ring(173, 80, -2, 16, 29)
face((nose[5], nose[2], nose[1], nose[0]), 8, "Keel at bow")
face((nose[4], nose[3], nose[2], nose[5]), 6, "Armored prow")

hull_bays = []
for name, front, rear, colors in [
    ("Raked forebody", nose, shoulder, (8, 3, 6, 14, 7, 3)),
    ("Main armor", shoulder, waist, (8, 3, 7, 14, 7, 3)),
    ("Aft taper", waist, stern, (8, 3, 6, 7, 6, 3)),
]:
    hull_bays.append([
        face((front[i], front[(i+1)%6], rear[(i+1)%6], rear[i]),
             color, f"{name}, facet {i + 1}") for i, color in enumerate(colors)
    ])

face((stern[0], stern[1], stern[2], stern[5]), 8, "Aft bulkhead, lower")
face((stern[5], stern[2], stern[3], stern[4]), 6, "Aft bulkhead, upper")

# Deck inlays run fore-to-aft. The darker strip marks the separation
# between the upper plating and the inset keel.
for i, bay in enumerate(hull_bays):
    top = bay[3]
    panel(top, [(0.30, 0.10), (0.70, 0.10), (0.75, 0.88), (0.25, 0.88)], 6)
    if i < 2:
        strip(top, 0.45, 0.55, 0.22, 0.76, 13, 3)
    for flank in (bay[2], bay[4]):
        t = 0.20 if flank == bay[2] else 0.80
        strip(flank, t-0.04, t+0.04, 0.08, 0.90, 4)
        if i < 2:
            strip(flank, t+0.09, t+0.15, 0.25, 0.72, 13)

# A sloping command tower with an inset, divided observation window.
lower = section([(-45, 35, 29), (45, 35, 29), (43, 30, 144), (-43, 30, 144)])
upper = section([(-31, 80, 59), (31, 80, 59), (24, 80, 133), (-24, 80, 133)])
bridge = [face((lower[i], upper[i], upper[(i+1)%4], lower[(i+1)%4]), color,
               f"Command tower, side {i + 1}", "PART_BRIDGE")
          for i, color in enumerate((7, 6, 3, 7))]
face(upper[::-1], 14, "Command tower roof", "PART_BRIDGE")
strip(bridge[0], 0.62, 0.86, 0.10, 0.90, 8)
strip(bridge[0], 0.66, 0.76, 0.16, 0.46, 13, 3)
strip(bridge[0], 0.66, 0.76, 0.54, 0.84, 13, 3)
for side in (bridge[1], bridge[3]):
    strip(side, 0.71, 0.83, 0.17, 0.80, 12)

# Two rear engines with beveled nacelles and an inset luminous exhaust.
chip_vertices = []
for side in (-1, 1):
    x = side*48
    part = "PART_PORT_ENGINE" if side < 0 else "PART_STARBOARD_ENGINE"
    collar = section([(x-23, -34, 109), (x+23, -34, 109),
                      (x+23, 15, 109), (x-23, 15, 109)])
    outer = 3 if side < 0 else 2
    chip_vertices.append((collar[outer], collar[0 if side < 0 else 1]))
    nozzle = section([(x-24, -35, 192), (x+24, -35, 192),
                      (x+21, 13, 192), (x-21, 13, 192)])
    for i, color in enumerate((8, 6, 7, 3)):
        j = (i+1)%4
        face((collar[i], collar[j], nozzle[j], nozzle[i]), color, "Engine casing", part)
    exhaust = face(nozzle, 4, "Engine nozzle rim", part)
    strip(exhaust, 0.15, 0.85, 0.14, 0.86, 8)
    strip(exhaust, 0.25, 0.75, 0.35, 0.65, 13, 3)

for side, part in [(-1,"PART_PORT_FIN"),(1,"PART_STARBOARD_FIN")]:
    fin = section([(side*95, 2, 95), (side*150, 6, 152),
                   (side*137, 7, 181), (side*78, 3, 168)])
    chip_vertices.append((fin[1], fin[2]))
    face(fin, 7, "Aft steering fin", part)


def vector(v):
    return "{" + ",".join(map(str, v)) + "}"


def damaged_mesh(bite):
    mesh = vertices.copy()
    for part, (first, last) in enumerate(chip_vertices):
        side = 1 if part & 1 else -1
        x, y, z = mesh[first]
        lx, ly, lz = mesh[last]
        if part < 2:
            mesh[first] = (x - side*bite, y - bite//2, z)
            mesh[last] = (lx - side*(bite//2), ly, lz)
        else:
            mesh[first] = (x - side*bite, y, z + 5)
            mesh[last] = (lx - side*(bite + 6), ly, lz - 7)
    return mesh


starts = [0]
for details in panels:
    starts.append(starts[-1] + len(details))
assert len(faces) + starts[-1] <= 63, "Geo3D vertex slots exceed 8-bit indices"

points = vertices + [v for details in panels for quad, _ in details for v in quad]
bounds = list(zip(*points))
depth_bound = sum(max(map(abs, axis)) for axis in bounds)
lines = ["/* Generated by build_hull.py. */",
         f"#define HULL_DEPTH_BOUND {depth_bound}",
         f"#define BRIDGE_WINDOW_LEFT {starts[bridge[0]]+1}",
         f"#define BRIDGE_WINDOW_RIGHT {starts[bridge[0]]+2}",
         f"#define BRIDGE_DECK_LIGHT {starts[hull_bays[1][3]]+1}",
         f"#define BRIDGE_REAR_FACE {bridge[2]}",
         f"#define HULL_VERTEX_COUNT {len(vertices)}",
         f"#define FACE_COUNT {len(faces)}",
         f"#define HULL_TRIM_COUNT {starts[-1]}",
         "typedef struct { Vec vertex[4]; u8 color; } HullTrim;",
         "", "#ifdef CITADEL_ASSET_DATA",
         "const Vec romHull[] = {"]
lines.extend(f"    {vector(v)}," for v in vertices)
lines += ["};", "", "const Face romFaces[] = {"]
lines.extend(f"    {{{vector(v)},{color}}}, /* {name} */" for v, color, name in faces)
lines += ["};", "", "const HullTrim romHullTrim[] = {"]
for i, details in enumerate(panels):
    if details:
        lines.append(f"    /* {faces[i][2]} */")
    lines.extend(f"    {{{{{','.join(map(vector, quad))}}},{color}}},"
                 for quad, color in details)
chip_part_names = ("PART_PORT_ENGINE", "PART_STARBOARD_ENGINE",
                   "PART_PORT_FIN", "PART_STARBOARD_FIN")
chip_face_starts = [parts.index(name) for name in chip_part_names] + [len(faces)]
for i, name in enumerate(chip_part_names):
    assert all(p == name for p in parts[chip_face_starts[i]:chip_face_starts[i+1]])
damage_meshes = [damaged_mesh(bite) for bite in (13, 25)]
lines += ["};", "", "static const u8 chipFaceStart[]={"+",".join(map(str, chip_face_starts))+"};",
          "static const Vec chippedVertices[2][4][2]={"]
for mesh in damage_meshes:
    lines.append("    {" + ",".join(f"{{{vector(mesh[a])},{vector(mesh[b])}}}"
                                   for a, b in chip_vertices) + "},")
lines += ["};", "#else",
          "extern const Vec romHull[HULL_VERTEX_COUNT];",
          "extern const Face romFaces[FACE_COUNT];",
          "extern const HullTrim romHullTrim[HULL_TRIM_COUNT];",
          "Vec hull[HULL_VERTEX_COUNT];",
          "Face faces[FACE_COUNT];",
          "HullTrim hullTrim[HULL_TRIM_COUNT];",
          f"static const Vec hullLow={vector([min(axis) for axis in bounds])};",
          f"static const Vec hullHigh={vector([max(axis) for axis in bounds])};",
          "#endif", f"static const u8 trimStart[]={vector(starts)};",
          "static const u8 facePart[]={" + ",".join(parts) + "};",
          "#ifdef CITADEL_ASSET_DATA",
          "static const u8 chipVertices[4][2]={" + ",".join(map(vector, chip_vertices)) + "};",
          "#endif", ""]
Path(__file__).with_name("battleship.h").write_text("\n".join(lines), encoding="ascii")
