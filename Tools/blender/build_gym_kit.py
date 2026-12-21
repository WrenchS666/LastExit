"""
LAST EXIT - traversal gym building kit (Blender, bpy).

    blender -b -P Tools/blender/build_gym_kit.py -- <out_dir>
    python3 Tools/blender/build_gym_kit.py <out_dir>          (with the bpy module installed)

Builds every building in Tools/gym_layout.py as one mesh made of boxes (walls with window/door openings, sills,
slabs with stair holes, two-flight stairs, partition walls, roof slab with a hatch, parapets with gaps) and exports
SM_Gym_<name>.fbx. Material slots: Plaster, Floor, Concrete, Trim, Roof (the Unreal builder maps them to materials).
UVs are box-projected at 1 UV = 2 m. Units: the layout is in cm; Blender gets metres and Y is negated so the FBX
importer's Y flip puts the building back in the layout's Unreal frame.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import gym_layout as L  # noqa: E402

import bpy  # noqa: E402

MATS = ["Plaster", "Floor", "Concrete", "Trim", "Roof"]
UV_CM = 200.0


class Builder:
    def __init__(self):
        self.verts = []
        self.faces = []
        self.mats = []
        self.uvs = []
        self.boxes = 0

    def box(self, x0, y0, z0, x1, y1, z1, mat):
        if x1 - x0 < 0.5 or y1 - y0 < 0.5 or z1 - z0 < 0.5:
            return
        self.boxes += 1
        base = len(self.verts)
        for z in (z0, z1):
            for (x, y) in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
                self.verts.append((x, y, z))
        # Faces with outward normals in the Unreal (left-handed after the Y flip) frame are fixed up by Blender's
        # normals recalculation below; the winding here only has to be consistent.
        quads = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        axes = ["z", "z", "y", "x", "y", "x"]
        mi = MATS.index(mat)
        for quad, axis in zip(quads, axes):
            idx = tuple(base + i for i in quad)
            self.faces.append(idx)
            self.mats.append(mi)
            uv = []
            for i in idx:
                x, y, z = self.verts[i]
                if axis == "z":
                    uv.append((x / UV_CM, y / UV_CM))
                elif axis == "y":
                    uv.append((x / UV_CM, z / UV_CM))
                else:
                    uv.append((y / UV_CM, z / UV_CM))
            self.uvs.append(uv)


def wall_run(B, length, openings, floor, outer_axis, at, thickness, start, mat="Plaster"):
    """One facade on one floor: piers between openings and the parts below/above each opening.
    outer_axis 'y': the wall runs along X at y in [at, at+thickness]; 'x': runs along Y at x in [at, at+thickness]."""
    z0 = floor * L.FLOOR_H
    z1 = z0 + L.FLOOR_H
    spans = []
    for o in openings:
        w = L.DOOR_W if o["kind"] == "door" else L.WINDOW_W
        bottom = 0.0 if o["kind"] == "door" else L.SILL_Z
        top = L.DOOR_TOP if o["kind"] == "door" else L.WINDOW_TOP
        spans.append((o["c"] - w / 2, o["c"] + w / 2, bottom, top))
    spans.sort()

    def put(a0, a1, h0, h1):
        a0 = max(a0, start)
        a1 = min(a1, start + length)
        if outer_axis == "y":
            B.box(a0, at, h0, a1, at + thickness, h1, mat)
        else:
            B.box(at, a0, h0, at + thickness, a1, h1, mat)

    cursor = start
    for (a0, a1, bottom, top) in spans:
        put(cursor, a0, z0, z1)
        if bottom > 0:
            put(a0, a1, z0, z0 + bottom)
        put(a0, a1, z0 + top, z1)
        cursor = a1
    put(cursor, start + length, z0, z1)


def sills(B, b, side, openings):
    """Sill boards that stick out of the facade (the ledge a climber stands on)."""
    w, d = b["w"], b["d"]
    for o in openings:
        if o["kind"] != "window":
            continue
        z = o["floor"] * L.FLOOR_H + L.SILL_Z
        half = L.WINDOW_W / 2 + 6.0
        p = L.SILL_PROJ
        if side == "front":
            B.box(o["c"] - half, -p, z - 6, o["c"] + half, 0, z, "Trim")
        elif side == "back":
            B.box(o["c"] - half, d, z - 6, o["c"] + half, d + p, z, "Trim")
        elif side == "left":
            B.box(-p, o["c"] - half, z - 6, 0, o["c"] + half, z, "Trim")
        else:
            B.box(w, o["c"] - half, z - 6, w + p, o["c"] + half, z, "Trim")


def slab_with_holes(B, x0, y0, x1, y1, z0, z1, holes, mat):
    """Rectangle minus axis-aligned holes, as strips along X between hole edges."""
    ys = sorted({y0, y1} | {h[1] for h in holes} | {h[3] for h in holes})
    ys = [y for y in ys if y0 <= y <= y1]
    for ya, yb in zip(ys, ys[1:]):
        cuts = sorted((h[0], h[2]) for h in holes if h[1] < yb and h[3] > ya)
        cursor = x0
        for (ha, hb) in cuts:
            B.box(cursor, ya, z0, max(cursor, ha), yb, z1, mat)
            cursor = max(cursor, hb)
        B.box(cursor, ya, z0, x1, yb, z1, mat)


def stairs(B, b, floor):
    """Two flights per floor. Steps and landing are slabs (STEP_T thick), not blocks down to the floor: the flights
    of the floor above sit right over these ones and must leave head room (>= 2.9 m everywhere)."""
    x0, y0 = L.stair_origin(b)
    base = floor * L.FLOOR_H
    rise = L.FLOOR_H / (2 * L.STAIR_RISERS)
    run = L.STAIR_RISERS * L.STAIR_TREAD
    step_t = 40.0
    # Flight A: up along +Y.
    for i in range(L.STAIR_RISERS):
        top = base + (i + 1) * rise
        B.box(x0, y0 + i * L.STAIR_TREAD, max(base, top - step_t), x0 + L.STAIR_W, y0 + (i + 1) * L.STAIR_TREAD, top, "Concrete")
    # Landing.
    half = base + L.FLOOR_H / 2
    B.box(x0, y0 + run, half - L.SLAB_T, x0 + 2 * L.STAIR_W, y0 + run + L.LANDING_D, half, "Concrete")
    # Flight B: back along -Y, up to the next floor.
    for i in range(L.STAIR_RISERS):
        ya = y0 + run - (i + 1) * L.STAIR_TREAD
        top = half + (i + 1) * rise
        B.box(x0 + L.STAIR_W, ya, top - step_t, x0 + 2 * L.STAIR_W, ya + L.STAIR_TREAD, top, "Concrete")
    # Stairwell walls: behind the landing and along the open side of flight A (no falling off the stairs).
    z1 = base + L.FLOOR_H - L.SLAB_T
    B.box(x0, y0 + run + L.LANDING_D, base, x0 + 2 * L.STAIR_W, y0 + run + L.LANDING_D + 15, z1, "Plaster")
    B.box(x0 - 15, y0 + 120, base, x0, y0 + run + L.LANDING_D + 15, z1, "Plaster")


def build(b):
    B = Builder()
    w, d, F = b["w"], b["d"], b["floors"]
    T = L.WALL_T
    ops = b["openings"]
    for f in range(F):
        per = {k: [o for o in v if o["floor"] == f] for k, v in ops.items()}
        wall_run(B, w, per["front"], f, "y", 0.0, T, 0.0)
        wall_run(B, w, per["back"], f, "y", d - T, T, 0.0)
        wall_run(B, d - 2 * T, per["left"], f, "x", 0.0, T, T)
        wall_run(B, d - 2 * T, per["right"], f, "x", w - T, T, T)
    for side in ("front", "back", "left", "right"):
        sills(B, b, side, ops[side])

    # Ground floor and slabs. Each upper slab has the stairwell hole; the roof has the hatch.
    B.box(0, 0, -10, w, d, 0, "Floor")
    well = L.stairwell(b)
    for f in range(1, F):
        z = f * L.FLOOR_H
        slab_with_holes(B, T, T, w - T, d - T, z - L.SLAB_T, z, [well], "Floor")
    roof_z = F * L.FLOOR_H
    slab_with_holes(B, T, T, w - T, d - T, roof_z - L.SLAB_T, roof_z, [L.roof_hatch(b)], "Roof")

    for f in range(F - 1):
        stairs(B, b, f)

    # Partition wall across the middle of each floor, up to the stairwell, with two doorways (hallway + side room).
    sx0, _ = L.stair_origin(b)
    py = d * 0.5
    for f in range(F):
        z0 = f * L.FLOOR_H
        z1 = z0 + L.FLOOR_H - (L.SLAB_T if f < F else 0)
        doors = sorted([w * 0.25, w * 0.5])
        cursor = T
        for c in doors:
            B.box(cursor, py - 7.5, z0, c - 60, py + 7.5, z1, "Plaster")
            B.box(c - 60, py - 7.5, z0 + 230, c + 60, py + 7.5, z1, "Plaster")
            cursor = c + 60
        B.box(cursor, py - 7.5, z0, sx0 - 20, py + 7.5, z1, "Plaster")

    # Parapet with gaps, capped with trim.
    P, H = L.PARAPET_T, L.PARAPET_H
    sides = {
        "front": (0.0, w, lambda a0, a1: (a0, 0, a1, P)),
        "back": (0.0, w, lambda a0, a1: (a0, d - P, a1, d)),
        "left": (P, d - P, lambda a0, a1: (0, a0, P, a1)),
        "right": (P, d - P, lambda a0, a1: (w - P, a0, w, a1)),
    }
    for side, (s0, s1, rect) in sides.items():
        gaps = sorted((g[1], g[2]) for g in b["parapet_gaps"] if g[0] == side)
        cursor = s0
        for (g0, g1) in gaps + [(s1, s1)]:
            if g0 > cursor:
                x0, y0, x1, y1 = rect(cursor, g0)
                B.box(x0, y0, roof_z, x1, y1, roof_z + H - 5, "Plaster")
                B.box(x0 - 2, y0 - 2, roof_z + H - 5, x1 + 2, y1 + 2, roof_z + H, "Trim")
            cursor = max(cursor, g1)

    # Floor band (cornice) on the front facade at every floor line: reads the floors from the street.
    for f in range(1, F):
        z = f * L.FLOOR_H
        B.box(0, -4, z - 18, w, 0, z, "Trim")
    return B


def make_object(name, B):
    mesh = bpy.data.meshes.new(name)
    verts = [(x / 100.0, -y / 100.0, z / 100.0) for (x, y, z) in B.verts]
    mesh.from_pydata(verts, [], B.faces)
    mesh.update()
    for m in MATS:
        mat = bpy.data.materials.get(m) or bpy.data.materials.new(m)
        mesh.materials.append(mat)
    for poly, mi in zip(mesh.polygons, B.mats):
        poly.material_index = mi
    uv_layer = mesh.uv_layers.new(name="UVMap")
    for poly, uv in zip(mesh.polygons, B.uvs):
        for li, (u, v) in zip(poly.loop_indices, uv):
            uv_layer.data[li].uv = (u, v)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    # Consistent outward normals.
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    return obj


def main(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    report = []
    for b in L.BUILDINGS:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        B = build(b)
        name = "SM_Gym_" + b["name"]
        obj = make_object(name, B)
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        path = os.path.join(out_dir, name + ".fbx")
        bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                                 mesh_smooth_type="FACE", add_leaf_bones=False, bake_space_transform=False)
        report.append("%s: %d boxes, %d faces -> %s" % (name, B.boxes, len(B.faces), path))
    print("\n".join(report))


if __name__ == "__main__":
    argv = sys.argv
    args = argv[argv.index("--") + 1:] if "--" in argv else argv[1:]
    main(args[0] if args else os.path.join(os.path.dirname(os.path.dirname(HERE)), "SourceArt", "Generated", "Gym"))
