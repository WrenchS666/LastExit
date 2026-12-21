"""
LAST EXIT - traversal gym builder (Unreal Editor Python).

    py "<ProjectDir>/Tools/build_traversal_gym.py"

Imports the Blender kit (SourceArt/Generated/Gym/SM_Gym_*.fbx, made by Tools/blender/build_gym_kit.py) into
/Game/LastExit/Environment/Gym and builds /Game/LastExit/Maps/L_TraversalGym from Tools/gym_layout.py: the buildings
(tagged Climbable), breakable glass, roof-hatch ladders, the tower's back ladder and open elevator, the button bridge
between two roofs, the street barricade, cover, player starts, nav mesh and dynamic (Lumen) lighting.
Re-running replaces only actors tagged LE_Gym. Log: Saved/LE_GymBuild.txt.
"""

import math
import os
import sys

import unreal

PROJECT = unreal.Paths.project_dir()
sys.path.insert(0, os.path.join(PROJECT, "Tools"))
import importlib  # noqa: E402
import gym_layout as L  # noqa: E402
importlib.reload(L)

MAP_PATH = "/Game/LastExit/Maps/L_TraversalGym"
GYM = "/Game/LastExit/Environment/Gym"
ENV = "/Game/LastExit/Environment"
FBX_DIR = os.path.join(PROJECT, "SourceArt", "Generated", "Gym")
TAG = "LE_Gym"

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
tools = unreal.AssetToolsHelpers.get_asset_tools()
LOG = []


def log(msg):
    LOG.append(msg)
    unreal.log("[LE Gym] " + msg)


def V(x, y, z):
    return unreal.Vector(float(x), float(y), float(z))


def R(yaw=0.0, pitch=0.0, roll=0.0):
    return unreal.Rotator(roll=float(roll), pitch=float(pitch), yaw=float(yaw))


def to_world(place, lx, ly, lz=0.0):
    _, bx, by, yaw = place
    a = math.radians(yaw)
    return V(bx + lx * math.cos(a) - ly * math.sin(a), by + lx * math.sin(a) + ly * math.cos(a), lz)


def mi(name):
    path = ENV + "/Materials/MI_LE_" + name
    return EAL.load_asset(path) if EAL.does_asset_exist(path) else None


# ------------------------------------------------------------------------------------------------ assets

def glass_material():
    path = GYM + "/M_LE_Glass"
    if EAL.does_asset_exist(path):
        return EAL.load_asset(path)
    mat = tools.create_asset("M_LE_Glass", GYM, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    try:
        mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    except Exception:
        pass
    col = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -400, 0)
    col.set_editor_property("constant", unreal.LinearColor(0.55, 0.65, 0.68, 1.0))
    op = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 150)
    op.set_editor_property("r", 0.22)
    rough = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 250)
    rough.set_editor_property("r", 0.04)
    spec = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 350)
    spec.set_editor_property("r", 0.9)
    MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    log("created " + path)
    return mat


SLOT_MATERIALS = {"Plaster": "Plaster_Beige", "Floor": "Floor", "Concrete": "Plaster_Gray", "Trim": "Plaster_Gray", "Roof": "Roof"}
FACADE_COLOURS = {"FacadeHouse": "Plaster_Beige", "StreetHouse": "Plaster_Red", "LowHouse": "Plaster_Gray",
                  "AlleyHouse": "Plaster_Beige", "Tower": "Plaster_Gray"}


def import_kit():
    meshes = {}
    tasks = []
    for b in L.BUILDINGS:
        name = "SM_Gym_" + b["name"]
        path = os.path.join(FBX_DIR, name + ".fbx")
        if not os.path.exists(path):
            log("MISSING " + path)
            continue
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", path)
        task.set_editor_property("destination_path", GYM)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", False)
        opts = unreal.FbxImportUI()
        opts.set_editor_property("import_mesh", True)
        opts.set_editor_property("import_materials", False)
        opts.set_editor_property("import_textures", False)
        opts.set_editor_property("import_as_skeletal", False)
        opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
        sm = opts.get_editor_property("static_mesh_import_data")
        sm.set_editor_property("combine_meshes", True)
        sm.set_editor_property("auto_generate_collision", False)
        sm.set_editor_property("generate_lightmap_u_vs", False)
        task.set_editor_property("options", opts)
        tasks.append((name, task))
    tools.import_asset_tasks([t for _, t in tasks])
    for name, _ in tasks:
        mesh = EAL.load_asset(GYM + "/" + name)
        if not mesh:
            log("import FAILED " + name)
            continue
        # Materials by slot name.
        mats = list(mesh.get_editor_property("static_materials"))
        for i, m in enumerate(mats):
            slot = str(m.get_editor_property("material_slot_name"))
            key = next((k for k in SLOT_MATERIALS if slot.startswith(k)), None)
            if key and mi(SLOT_MATERIALS[key]):
                m.set_editor_property("material_interface", mi(SLOT_MATERIALS[key]))
                mats[i] = m
        mesh.set_editor_property("static_materials", mats)
        # Walls with openings: the render mesh is the collision (players stand in window openings).
        body = mesh.get_editor_property("body_setup")
        if body:
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        try:
            ns = mesh.get_editor_property("nanite_settings")
            # Low-poly kit (~1,500 triangles a building): no Nanite. Nanite + its fallback distance field
            # crashed the GPU in Lumen/VSM on this machine right after the kit was rebuilt.
            ns.set_editor_property("enabled", False)
            mesh.set_editor_property("nanite_settings", ns)
        except Exception as exc:
            log("nanite %s: %r" % (name, exc))
        EAL.save_loaded_asset(mesh)
        bounds = mesh.get_bounding_box()
        log("%s: slots %s, bounds min %s max %s" % (name, [str(m.get_editor_property("material_slot_name")) for m in mats],
                                                  _v(bounds.min), _v(bounds.max)))
        meshes[name] = mesh
    return meshes


def _v(v):
    return "(%.0f, %.0f, %.0f)" % (v.x, v.y, v.z)


# ------------------------------------------------------------------------------------------------ level

def open_or_create_map():
    if EAL.does_asset_exist(MAP_PATH):
        level_sub.load_level(MAP_PATH)
        removed = 0
        for a in actor_sub.get_all_level_actors():
            if TAG in [str(t) for t in a.tags]:
                actor_sub.destroy_actor(a)
                removed += 1
        log("opened %s, removed %d generated actors" % (MAP_PATH, removed))
    else:
        try:
            ok = level_sub.new_level(MAP_PATH, False)
        except TypeError:
            ok = level_sub.new_level(MAP_PATH)
        log("created %s: %s" % (MAP_PATH, ok))


def tag(actor, *extra, folder="Gym"):
    actor.set_editor_property("tags", [unreal.Name(t) for t in [TAG] + list(extra)])
    try:
        actor.set_folder_path(folder)
    except Exception:
        pass
    return actor


def spawn(cls, loc, rot=None, folder="Gym"):
    a = actor_sub.spawn_actor_from_class(cls, loc, rot or R())
    return tag(a, folder=folder)


def cube(loc, size, mat, rot=None, folder="Gym/Blockout", extra=()):
    mesh = EAL.load_asset("/Engine/BasicShapes/Cube.Cube")
    a = actor_sub.spawn_actor_from_object(mesh, loc, rot or R())
    a.set_actor_scale3d(V(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    comp = a.static_mesh_component
    if mat:
        comp.set_material(0, mat)
    tag(a, *extra, folder=folder)
    return a


def place_buildings(meshes):
    out = {}
    for place in L.PLACEMENTS:
        name, x, y, yaw = place
        mesh = meshes.get("SM_Gym_" + name)
        if not mesh:
            continue
        a = actor_sub.spawn_actor_from_object(mesh, V(x, y, 0), R(yaw))
        a.set_actor_label("Gym_" + name)
        tag(a, "Climbable", folder="Gym/Buildings")
        comp = a.static_mesh_component
        slots = [str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("static_materials")]
        for i, s in enumerate(slots):
            if s.startswith("Plaster") and mi(FACADE_COLOURS[name]):
                comp.set_material(i, mi(FACADE_COLOURS[name]))
        out[name] = (a, place)
    log("buildings: %s" % sorted(out))
    return out


def place_glass(glass_mat):
    count = 0
    for place in L.PLACEMENTS:
        b = L.building(place[0])
        w, d, T = b["w"], b["d"], L.WALL_T
        for side, ops in b["openings"].items():
            for o in ops:
                if o["kind"] != "window" or not o.get("glass"):
                    continue
                z = o["floor"] * L.FLOOR_H + (L.SILL_Z + L.WINDOW_TOP) * 0.5
                if side in ("front", "back"):
                    ly = T * 0.5 if side == "front" else d - T * 0.5
                    loc = to_world(place, o["c"], ly, z)
                    scale = V(L.WINDOW_W / 100.0, 0.02, (L.WINDOW_TOP - L.SILL_Z) / 100.0)
                else:
                    lx = T * 0.5 if side == "left" else w - T * 0.5
                    loc = to_world(place, lx, o["c"], z)
                    scale = V(0.02, L.WINDOW_W / 100.0, (L.WINDOW_TOP - L.SILL_Z) / 100.0)
                g = spawn(unreal.LEBreakableGlass, loc, R(place[3]), folder="Gym/Glass")
                g.set_actor_scale3d(scale)
                g.get_editor_property("pane").set_material(0, glass_mat)
                count += 1
    log("glass panes: %d" % count)


def ladder(loc, yaw, height, label):
    a = spawn(unreal.LELadder, loc, R(yaw), folder="Gym/Ladders")
    a.set_editor_property("height", float(height))
    a.set_actor_label(label)
    for comp in ("rail_left", "rail_right", "rungs"):
        try:
            a.get_editor_property(comp).set_material(0, mi("Rust"))
        except Exception:
            pass
    return a


def place_ladders():
    n = 0
    for place in L.PLACEMENTS:
        b = L.building(place[0])
        x0, y0, x1, y1 = L.roof_hatch(b)
        top_floor = (b["floors"] - 1) * L.FLOOR_H
        # In the hatch, against its far edge, climbing towards +Y (local).
        ladder(to_world(place, (x0 + x1) * 0.5, y1, top_floor), place[3] + 90.0, L.FLOOR_H, "Ladder_Hatch_" + b["name"])
        n += 1
    tower = [p for p in L.PLACEMENTS if p[0] == "Tower"][0]
    tb = L.building("Tower")
    ladder(to_world(tower, 150.0, tb["d"] + 5.0, 0.0), tower[3] - 90.0, tb["height"], "Ladder_TowerBack")
    log("ladders: %d hatches + tower back ladder (%.0f cm)" % (n, tb["height"]))


def mechanism(loc, rot, body_scale, body_offset, end_offset, end_rot, travel, start_at_end, mat, label):
    m = spawn(unreal.LEMechanism, loc, rot, folder="Gym/Mechanisms")
    body = m.get_editor_property("body")
    body.set_relative_scale3d(body_scale)
    body.set_relative_location(body_offset, False, False)
    if mat:
        body.set_material(0, mat)
    m.set_editor_property("end_offset", end_offset)
    m.set_editor_property("end_rotation", end_rot)
    m.set_editor_property("travel_time", float(travel))
    m.set_editor_property("start_at_end", bool(start_at_end))
    m.set_actor_label(label)
    return m


def button(loc, targets, action, label, yaw=0.0):
    bt = spawn(unreal.LEButton, loc + V(0, 0, 55), R(yaw), folder="Gym/Mechanisms")
    bt.set_editor_property("targets", targets)
    bt.set_editor_property("action", action)
    bt.get_editor_property("post").set_material(0, mi("Rust"))
    knob = mi("Plaster_Red")
    if knob:
        bt.get_editor_property("knob").set_material(0, knob)
    bt.set_actor_label(label)
    return bt


def place_mechanisms():
    E = L.ELEVATOR
    cx, cy = (E["x0"] + E["x1"]) * 0.5, (E["y0"] + E["y1"]) * 0.5
    sx, sy = E["x1"] - E["x0"], E["y1"] - E["y0"]
    elev = mechanism(V(cx, cy, 0), R(), V(sx / 100.0, sy / 100.0, 0.2), V(0, 0, 0), V(0, 0, E["top"]), R(), 6.0, False,
                     mi("Plates"), "Elevator_Tower")
    # Open shaft: four posts.
    for (px, py) in ((E["x0"] - 15, E["y0"] - 15), (E["x0"] - 15, E["y1"] + 15)):
        cube(V(px, py, (E["top"] + 250) * 0.5), (20, 20, E["top"] + 250), mi("Rust"), folder="Gym/Mechanisms")
    cube(V(E["x0"] - 15, cy, E["top"] + 240), (20, sy + 50, 20), mi("Rust"), folder="Gym/Mechanisms")
    button(V(E["x0"] - 40, E["y0"] - 40, 0), [elev], unreal.LEButtonAction.TOGGLE, "Button_Elevator_Bottom")
    button(V(E["x1"] + 60, E["y0"] - 20, E["top"]), [elev], unreal.LEButtonAction.TOGGLE, "Button_Elevator_Top")

    Bq = L.BRIDGE
    bridge = mechanism(V(Bq["hinge_x"], Bq["y"], Bq["z"]), R(), V(Bq["length"] / 100.0, Bq["width"] / 100.0, 0.2),
                       V(Bq["length"] * 0.5, 0, -10), V(0, 0, 0), R(pitch=80.0), 4.0, True, mi("Wood"), "Bridge_Roofs")
    button(V(Bq["hinge_x"] - 120, Bq["y"] - 180, Bq["z"]), [bridge], unreal.LEButtonAction.TOGGLE, "Button_Bridge_West")
    button(V(Bq["hinge_x"] + Bq["length"] + 120, Bq["y"] + 180, Bq["z"]), [bridge], unreal.LEButtonAction.TOGGLE, "Button_Bridge_East")

    Bc = L.BARRICADE
    barr = mechanism(V(Bc["x"], Bc["y"], 0), R(), V(0.3, Bc["width"] / 100.0, Bc["height"] / 100.0), V(0, 0, -Bc["height"] * 0.5 - 2),
                     V(0, 0, Bc["height"]), R(), 2.5, False, mi("Plates"), "Barricade_Street")
    button(V(Bc["x"] - 200, Bc["width"] * 0.5 + 60, 0), [barr], unreal.LEButtonAction.TOGGLE, "Button_Barricade_West")
    button(V(Bc["x"] + 200, -Bc["width"] * 0.5 - 60, 0), [barr], unreal.LEButtonAction.TOGGLE, "Button_Barricade_East")
    log("mechanisms: elevator (%.0f cm, 6 s), roof bridge (%.0f m, starts raised), street barricade" % (E["top"], Bq["length"] / 100))


def place_ground_and_cover():
    street = mi("Street")
    cube(V(500, 300, -10), (8000, 6000, 20), street, folder="Gym/Ground")
    # Kerbs along the street (15 cm step, readable edge).
    for y in (-575, 575):
        cube(V(500, y, 7.5), (8000, 50, 15), mi("Plaster_Gray"), folder="Gym/Ground")
    # Street cover: concrete barriers (vault, 72 cm) and a container (mantle 260 -> roof route of the low house).
    for (x, y, yaw) in ((300, -150, 0), (700, 180, 15), (1500, -100, 90), (2200, 150, 0)):
        cube(V(x, y, 36), (200, 60, 72), mi("Plaster_Gray"), R(yaw), folder="Gym/Cover", extra=("Vault",))
    cube(V(2650, -400, 130), (600, 240, 260), mi("Rust"), R(0), folder="Gym/Cover", extra=("Climbable",))


def place_play_support():
    for i, x in enumerate((200, 450, 650, 850)):
        spawn(unreal.PlayerStart, V(x, -300, 100), R(90), folder="Gym/Spawns")
    nav = spawn(unreal.NavMeshBoundsVolume, V(500, 300, 900), folder="Gym")
    nav.set_actor_scale3d(V(45.0, 35.0, 12.0))
    # Dynamic light only (Lumen GI + reflections): the world will change.
    sun = spawn(unreal.DirectionalLight, V(0, 0, 3000), R(yaw=-35.0, pitch=-38.0), folder="Gym/Lighting")
    lc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    for prop, val in (("atmosphere_sun_light", True), ("intensity", 8.0)):
        try:
            lc.set_editor_property(prop, val)
        except Exception as exc:
            log("sun %s: %r" % (prop, exc))
    sky = spawn(unreal.SkyLight, V(0, 0, 2500), folder="Gym/Lighting")
    skc = sky.get_component_by_class(unreal.SkyLightComponent)
    skc.set_mobility(unreal.ComponentMobility.MOVABLE)
    try:
        skc.set_editor_property("real_time_capture", True)
    except Exception as exc:
        log("skylight: %r" % (exc,))
    spawn(unreal.SkyAtmosphere, V(0, 0, 0), folder="Gym/Lighting")
    fog = spawn(unreal.ExponentialHeightFog, V(0, 0, 200), folder="Gym/Lighting")
    try:
        fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        fc.set_editor_property("fog_density", 0.008)
        fc.set_editor_property("volumetric_fog", True)
    except Exception as exc:
        log("fog: %r" % (exc,))
    try:
        spawn(unreal.VolumetricCloud, V(0, 0, 0), folder="Gym/Lighting")
    except Exception:
        pass
    pp = spawn(unreal.PostProcessVolume, V(0, 0, 0), folder="Gym/Lighting")
    pp.set_editor_property("unbound", True)
    log("player starts, nav mesh bounds, sun + sky + atmosphere + fog + clouds + post process")


def main():
    try:
        if not EAL.does_directory_exist(GYM):
            EAL.make_directory(GYM)
        glass = glass_material()
        meshes = import_kit()
        open_or_create_map()
        place_buildings(meshes)
        place_glass(glass)
        place_ladders()
        place_mechanisms()
        place_ground_and_cover()
        place_play_support()
        level_sub.save_current_level()
        log("saved " + MAP_PATH)
    except Exception as exc:
        import traceback
        log("ERROR %r\n%s" % (exc, traceback.format_exc()))
    with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_GymBuild.txt"), "w") as f:
        f.write("\n".join(LOG) + "\n")


main()
