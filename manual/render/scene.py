# SPDX-FileCopyrightText: 2026 Ivo Filot <ivo@ivofilot.nl>
# SPDX-License-Identifier: GPL-3.0-or-later
"""Blender side of the manual renders: monochrome line art in the style of an
assembly manual (flat white and grey fills, black Freestyle outlines).

Run by render.py, never directly:
    blender -b --factory-startup --python scene.py -- config.json

Frame
-----
The frame of ../../enclosure/rev3/assembled.blend, in mm: +X to the right (USB),
+Y to the back (flat cable), Z -2 the underside of the case and Z 14 its top.
Blender uses this frame directly (1 unit = 1 mm).
"""
import json
import math
import os
import re
import sys

import bpy
import numpy as np
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Matrix, Vector

CFG = json.load(open(sys.argv[sys.argv.index("--") + 1], encoding="utf-8"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import props  # noqa: E402

# The assembly of ../../enclosure/rev3 is drawn at 1 unit = 1 cm.
SCALE = Matrix.Scale(10.0, 4)
REFERENCE = re.compile(r"^[A-Z]+[0-9]+$")   # KiCad reference designators: U3, D1, ...
GROUPS = ("bottom", "top", "pcb", "screws", "nuts", "drive", "laptop")

# --------------------------------------------------------------------------
# materials
# --------------------------------------------------------------------------
_materials = {}
_light_inputs = []   # the light direction of every shaded material: set per view


def material(grey, shade=True):
    """Flat emission material. With shade, faces turned away from a fixed
    light get one of two slightly darker tones (toon shading), which keeps the
    drawing flat but lets large white surfaces read as 3D."""
    key = (round(grey, 3), shade)
    if key in _materials:
        return _materials[key]
    mat = bpy.data.materials.new(f"grey_{grey:.2f}{'_s' if shade else ''}")
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    emission = nodes.new("ShaderNodeEmission")
    links.new(emission.outputs[0], out.inputs["Surface"])
    if not shade:
        emission.inputs["Color"].default_value = (grey, grey, grey, 1)
        _materials[key] = mat
        return mat
    geometry = nodes.new("ShaderNodeNewGeometry")
    dot = nodes.new("ShaderNodeVectorMath")
    dot.operation = "DOT_PRODUCT"
    _light_inputs.append(dot.inputs[1])
    links.new(geometry.outputs["Normal"], dot.inputs[0])
    ramp = nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.interpolation = "CONSTANT"
    elements = ramp.color_ramp.elements
    levels = ((0.0, 0.84), (0.65, 0.93), (0.875, 1.0))
    elements[0].position, elements[1].position = levels[0][0], levels[1][0]
    elements.new(levels[2][0])
    for element, (_, value) in zip(elements, levels):
        v = value * grey
        element.color = (v, v, v, 1)
    remap = nodes.new("ShaderNodeMapRange")
    remap.inputs["From Min"].default_value = -1.0
    links.new(dot.outputs["Value"], remap.inputs["Value"])
    links.new(remap.outputs["Result"], ramp.inputs["Fac"])
    links.new(ramp.outputs["Color"], emission.inputs["Color"])
    _materials[key] = mat
    return mat


def paint(obj, grey, shade=True):
    obj.data.materials.clear()
    obj.data.materials.append(material(grey, shade))


def glb_grey(mat):
    """Grey for a material of the KiCad GLB, from its base colour: black
    plastic and IC bodies mid grey, metal and light plastic near white."""
    if mat is None or not mat.use_nodes:
        return 1.0, True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf is None:
        return 1.0, True
    r, g, b, _ = bsdf.inputs["Base Color"].default_value
    if g > 2.5 * max(r, b) and g < 0.5:          # the board itself (green)
        return 1.0, True
    lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
    if lum < 0.05:
        return CFG["dark"], True
    if lum < 0.3:
        return 0.70, True
    return 0.93, True


# --------------------------------------------------------------------------
# scene construction
# --------------------------------------------------------------------------
COLLS, PARENTS, MEMBERS = {}, {}, {}
NOLINES = None


def new_collection(name, parent=None):
    coll = bpy.data.collections.new(name)
    (parent or bpy.context.scene.collection).children.link(coll)
    return coll


def move_to(obj, coll):
    for old in list(obj.users_collection):
        old.objects.unlink(obj)
    coll.objects.link(obj)


def group(name):
    COLLS[name] = new_collection(name)
    empty = bpy.data.objects.new(f"group_{name}", None)
    COLLS[name].objects.link(empty)
    PARENTS[name] = empty
    MEMBERS[name] = []


def group_of(obj):
    """The group of an object of the assembly, or None to leave it out."""
    if obj.type not in ("MESH", "EMPTY") or obj.name == "Plane":
        return None
    if obj.name in ("bottom", "top"):
        return obj.name
    if any(node.name in ("J1", "J2") for node in (obj, obj.parent) if node):
        return None                 # headers for extra LEDs, not fitted on the board
    if obj.name.startswith("nut"):
        return "nuts"
    return "screws" if obj.name.startswith("button") else "pcb"


def load_assembly():
    """Append the assembly, in mm, painted in greys. Returns {reference: [objects]}."""
    with bpy.data.libraries.load(CFG["assembly"]) as (source, target):
        target.objects = source.objects
    refs = {}
    for obj in [o for o in target.objects if o is not None]:
        name = group_of(obj)
        if name is None:
            continue
        COLLS[name].objects.link(obj)
        MEMBERS[name].append(obj)
        if obj.parent is None:
            holder = PARENTS[name]
            local = obj.matrix_basis.copy()
            obj.parent = holder
            obj.matrix_parent_inverse = Matrix.Identity(4)
            obj.matrix_basis = SCALE @ local
        node = obj
        while node is not None and not REFERENCE.match(node.name.split(" ")[0]):
            node = node.parent
        if obj.type != "MESH":
            continue
        if node is not None:
            refs.setdefault(node.name.split(" ")[0], []).append(obj)
        if name != "pcb":
            paint(obj, 1.0 if name in ("bottom", "top") else 0.85)
            continue
        board = node is None and obj.name.startswith("=>")
        flat = board and max(v.co.z for v in obj.data.vertices) - min(
            v.co.z for v in obj.data.vertices) < 1e-4
        for slot in obj.material_slots:
            if CFG.get("debug"):
                bsdf = slot.material.node_tree.nodes.get("Principled BSDF")
                print("DEBUG", obj.name, node and node.name, slot.material.name,
                      [round(c, 2) for c in bsdf.inputs["Base Color"].default_value] if bsdf else None)
            grey, shade = glb_grey(slot.material)
            if flat and grey == CFG["dark"]:                 # silkscreen
                grey = CFG["silk"]
            if obj.name.startswith(("Write enable", "5V select")) and grey < 0.9:
                grey = CFG["jumper"]
            shade = shade and not flat
            slot.material = material(grey, shade)
        if flat:
            move_to(obj, NOLINES)
    return refs


def build_scene():
    global NOLINES
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    NOLINES = new_collection("NoLines")   # objects drawn without outlines
    for name in GROUPS:
        group(name)
    refs = load_assembly()
    for name, build in (("drive", props.build_drive), ("laptop", props.build_laptop)):
        b = props.Builder(material, COLLS[name], NOLINES, PARENTS[name])
        build(b)
        MEMBERS[name].extend(b.objects)
    return refs


# --------------------------------------------------------------------------
# render settings
# --------------------------------------------------------------------------
def setup_render():
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    cycles = scene.cycles
    cycles.samples = CFG["samples"]
    cycles.use_denoising = False
    cycles.max_bounces = 0
    scene.render.film_transparent = True
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.display_settings.display_device = "sRGB"
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "8"
    scene.render.resolution_percentage = 100
    world = bpy.data.worlds.new("white")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (1, 1, 1, 1)
    scene.world = world

    prefs = bpy.context.preferences.addons["cycles"].preferences
    for backend in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = backend
            prefs.refresh_devices()
            gpus = [d for d in prefs.devices if d.type == backend]
            if gpus:
                for d in prefs.devices:
                    d.use = d.type == backend
                cycles.device = "GPU"
                print(f"Cycles on {backend}: {', '.join(d.name for d in gpus)}", flush=True)
                break
        except TypeError:
            continue

    scene.render.use_freestyle = True
    scene.render.line_thickness_mode = "ABSOLUTE"
    fs = bpy.context.view_layer.freestyle_settings
    fs.mode = "EDITOR"
    fs.crease_angle = math.radians(CFG.get("crease_angle", 140))
    fs.use_culling = False
    fs.use_smoothness = False
    for lineset in list(fs.linesets):
        fs.linesets.remove(lineset)

    def lineset(name, kinds):
        ls = fs.linesets.new(name)
        ls.select_by_visibility = True
        ls.visibility = "VISIBLE"
        ls.select_by_edge_types = True
        for attr in ("select_silhouette", "select_border", "select_crease", "select_ridge_valley",
                     "select_suggestive_contour", "select_material_boundary", "select_contour",
                     "select_external_contour", "select_edge_mark"):
            setattr(ls, attr, attr in kinds)
        ls.select_by_collection = True
        ls.collection = NOLINES
        ls.collection_negation = "EXCLUSIVE"
        style = ls.linestyle
        style.color = (0, 0, 0)
        style.caps = "ROUND"
        style.thickness_position = "CENTER"
        style.use_chaining = True
        style.chaining = "PLAIN"
        return ls

    outline = lineset("outline", {"select_silhouette", "select_border", "select_external_contour",
                                  "select_contour"})
    detail = lineset("detail", {"select_crease", "select_material_boundary"})
    return outline, detail


# --------------------------------------------------------------------------
# views
# --------------------------------------------------------------------------
def visible_points(objs):
    pts = []
    depsgraph = bpy.context.evaluated_depsgraph_get()
    for obj in objs:
        if obj.type not in ("MESH", "FONT"):
            continue
        ev = obj.evaluated_get(depsgraph)
        mesh = ev.to_mesh()
        n = len(mesh.vertices)
        if n:
            co = np.empty(n * 3, dtype=np.float64)
            mesh.vertices.foreach_get("co", co)
            co = co.reshape(-1, 3)
            mw = np.array(obj.matrix_world)
            pts.append(co @ mw[:3, :3].T + mw[:3, 3])
        ev.to_mesh_clear()
    return np.concatenate(pts)


def placement(spec):
    """{"scale": s, "rotate": [[axis, degrees], ...], "at": [x, y, z]}: the
    scale, the rotations in order, then the translation."""
    m = Matrix.Scale((spec or {}).get("scale", 1.0), 4)
    for axis, degrees in (spec or {}).get("rotate", []):
        m = Matrix.Rotation(math.radians(degrees), 4, axis) @ m
    return Matrix.Translation((spec or {}).get("at", (0, 0, 0))) @ m


def place_groups(view):
    """Every group stays in this frame unless view["place"] moves it."""
    for name in GROUPS:
        PARENTS[name].matrix_world = placement(view.get("place", {}).get(name))


def camera_basis(direction, up):
    z = Vector(direction).normalized()
    x = Vector(up).cross(z).normalized()
    y = z.cross(x)
    return x, y, z


def resolve_anchor(spec, refs, view):
    """3D point of a callout anchor, in Blender coordinates."""
    if "ref" in spec:
        objs = [o for o in refs.get(spec["ref"], []) if o.type == "MESH"]
        if not objs:
            raise KeyError(f"no PCB part {spec['ref']}")
        corners = np.array([o.matrix_world @ Vector(c) for o in objs for c in o.bound_box])
        lo, hi = corners.min(0), corners.max(0)
        p = (lo + hi) / 2
        if spec.get("face", True):
            z = Vector(view["direction"]).normalized()
            for axis in range(3):
                if abs(z[axis]) > 0.7:
                    p[axis] = hi[axis] if z[axis] > 0 else lo[axis]
        return Vector(p) + Vector(spec.get("nudge", (0, 0, 0)))
    return Vector(spec["world"])


def render_view(view, refs, outline, detail, out_dir):
    scene = bpy.context.scene
    place_groups(view)
    shown = set(view["groups"])
    objs = []
    for name, members in MEMBERS.items():
        for obj in members:
            obj.hide_render = name not in shown
            if not obj.hide_render:
                objs.append(obj)
    bpy.context.view_layer.update()
    pts = visible_points(objs)
    points = {name: resolve_anchor(spec, refs, view)
              for name, spec in view.get("anchors", {}).items()}
    if view.get("fit_anchors"):      # keep every anchor inside the picture
        pts = np.concatenate([pts, np.array([tuple(p) for p in points.values()])])

    x, y, z = camera_basis(view["direction"], view.get("up", (0, 0, 1)))
    u, v = pts @ np.array(x), pts @ np.array(y)
    w = pts @ np.array(z)
    margin = view.get("margin", 0.02)
    width, height = u.max() - u.min(), v.max() - v.min()
    pad = margin * max(width, height)
    width, height = width + 2 * pad, height + 2 * pad
    res_x = int(round(view["print_mm"] * CFG["px_per_mm"]))
    res_y = int(round(res_x * height / width))
    centre = x * ((u.max() + u.min()) / 2) + y * ((v.max() + v.min()) / 2) + z * (w.max() + 200)

    cam_data = bpy.data.cameras.new(view["name"])
    cam_data.type = "ORTHO"
    cam_data.sensor_fit = "HORIZONTAL"
    cam_data.ortho_scale = width
    cam_data.clip_start = 1
    cam_data.clip_end = (w.max() - w.min()) + 400
    cam = bpy.data.objects.new(view["name"], cam_data)
    scene.collection.objects.link(cam)
    cam.matrix_world = Matrix.Translation(centre) @ Matrix((x, y, z)).transposed().to_4x4()
    scene.camera = cam
    scene.render.resolution_x, scene.render.resolution_y = res_x, res_y

    light = (0.3 * x + 0.5 * y + 0.81 * z).normalized()
    for socket in _light_inputs:
        socket.default_value = light

    px = CFG["px_per_mm"]
    outline.linestyle.thickness = view.get("outline_mm", CFG["outline_mm"]) * px
    detail.linestyle.thickness = view.get("detail_mm", CFG["detail_mm"]) * px
    bpy.context.view_layer.update()

    anchors = {}
    for name, p in points.items():
        c = world_to_camera_view(scene, cam, p)
        anchors[name] = [round(c.x, 5), round(c.y, 5)]

    scene.render.filepath = f"{out_dir}/{view['name']}.png"
    print(f"Rendering {view['name']} at {res_x} x {res_y}", flush=True)
    bpy.ops.render.render(write_still=True)
    with open(f"{out_dir}/{view['name']}.json", "w", encoding="utf-8") as f:
        json.dump({"name": view["name"], "size": [res_x, res_y],
                   "print_mm": view["print_mm"], "anchors": anchors}, f, indent=1)
    bpy.data.objects.remove(cam, do_unlink=True)


def main():
    refs = build_scene()
    if CFG.get("debug"):
        place_groups({})
        bpy.context.view_layer.update()
        for name in sorted(refs):
            objs = [o for o in refs[name] if o.type == "MESH"]
            if not objs:
                continue
            corners = np.array([o.matrix_world @ Vector(c) for o in objs for c in o.bound_box])
            print("DEBUG", name, [tuple(round(float(v), 2) for v in c)
                                  for c in (corners.min(0), corners.max(0))], flush=True)
    outline, detail = setup_render()
    selected = set(CFG.get("only", []))
    for view in CFG["views"]:
        if not selected or view["name"] in selected:
            render_view(view, refs, outline, detail, CFG["out_dir"])


if __name__ == "__main__":
    main()
