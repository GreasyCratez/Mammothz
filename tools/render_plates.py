"""Art bake (Blender), after python tools/panel_paint.py  (one page, or --all):

    blender -b -P tools/render_plates.py -- --page SIXERZ [--draft]

Writes tools/chassis/plate_<page>.png and pointer.json. The machinery is the one of our Sixerz bake; the instrument here is a brushed aluminium
front with black plates, turned-cap knobs, square keys under red lamps, and a wood rail. All geometry original.
"""
import json
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import panel_geom as G  # noqa: E402
from panel_paint_names import pname  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
DRAFT = "--draft" in ARGS
OUT = TOOLS / "chassis"
T = math.radians(G.TILT)
ST, CT = math.sin(T), math.cos(T)
Z = 0.30

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 40 if DRAFT else 256
scene.cycles.use_denoising = True
prefs = bpy.context.preferences.addons["cycles"].preferences
for backend in ("OPTIX", "CUDA", "HIP", "METAL"):
    try:
        prefs.compute_device_type = backend
        prefs.refresh_devices()
        if any(dev.type == backend for dev in prefs.devices):
            for dev in prefs.devices:
                dev.use = dev.type == backend
            scene.cycles.device = "GPU"
            break
    except (TypeError, RuntimeError):
        continue
scene.render.resolution_x, scene.render.resolution_y = G.W, G.H
scene.render.resolution_percentage = 100
scene.render.image_settings.color_mode = "RGB"
scene.world = bpy.data.worlds.new("Dim studio")
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.17, 0.18, 0.20, 1)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.55
scene.view_settings.view_transform = "Standard"
scene.view_settings.look = "None"
scene.view_settings.exposure = 0.32


def wx(px):
    return (px - G.W / 2.0) / G.PPU


def wy(py, z):
    return ((G.H / 2.0 - py) / G.PPU - z * ST) / CT


def srgb(c):
    return tuple(((v / 255.0) / 12.92) if v / 255.0 <= 0.04045 else (((v / 255.0) + 0.055) / 1.055) ** 2.4 for v in c)


def material(name, color, metal=0.0, rough=0.4, coat=0.0, spec=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.10
    if spec is not None:
        p.inputs["Specular IOR Level"].default_value = spec
    return m


def grain(m, scale, strength):
    nt = m.node_tree
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = strength
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])
    return m


def projected(m, picture, x0, y0, w, h, z, top_only=None, emit=0.0):
    """Project a screen-pixel picture straight down onto a top face at height z. picture covers screen x0, y0, w, h."""
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (G.PPU / w, G.PPU * CT / h, 1)
    mp.inputs["Location"].default_value = ((G.W / 2.0 - x0) / w, 1.0 - (G.H / 2.0 - y0) / h + z * ST * G.PPU / h, 0)
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(str(OUT / picture))
    tex.extension = "EXTEND"
    tex.interpolation = "Cubic"
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], tex.inputs["Vector"])
    out = tex.outputs["Color"]
    if top_only is not None:                       # the walls stay the plain colour
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        top = nt.nodes.new("ShaderNodeMapRange")
        top.inputs["From Min"].default_value, top.inputs["From Max"].default_value = 0.55, 0.90
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.inputs["A"].default_value = (*top_only, 1)
        nt.links.new(geo.outputs["Normal"], sep.inputs["Vector"])
        nt.links.new(sep.outputs["Z"], top.inputs["Value"])
        nt.links.new(top.outputs["Result"], mix.inputs["Factor"])
        nt.links.new(out, mix.inputs["B"])
        out = mix.outputs["Result"]
    nt.links.new(out, bsdf.inputs["Base Color"])
    if emit:
        nt.links.new(out, bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = emit
    return m


def finish(o, name, mat, bevel=0.0, segments=4):
    o.name = name
    o.data.materials.append(mat)
    if bevel:
        mod = o.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, segments
        normal = o.modifiers.new("Machined normals", "WEIGHTED_NORMAL")
        normal.keep_sharp = True
    return o


def box(name, loc, dims, mat, bevel=0.03, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def slab(name, x0, y0, x1, y1, z1, h, mat, bevel=0.03, segments=4):
    """A box whose TOP face covers the screen rectangle x0 y0 x1 y1 when its top is at height z1."""
    ya, yb = wy(y0, z1), wy(y1, z1)
    return box(name, (wx((x0 + x1) / 2.0), (ya + yb) / 2.0, z1 - h / 2.0), ((x1 - x0) / G.PPU, ya - yb, h), mat, bevel, segments)


def lathe(name, x, y, z0, profile, mat, flutes=0, depth=0.0, seg=240):
    """A turned part from (z, r, flute weight) rings; flutes > 0 cuts that many grooves where the weight is 1."""
    bm = bmesh.new()
    loops = []
    for zf, rf, kw in profile:
        loop = []
        for i in range(seg):
            a = i * math.tau / seg
            g = (0.5 - 0.5 * math.cos(flutes * a)) ** 1.6 if flutes else 0.0
            r = rf * (1.0 - depth * kw * g)
            loop.append(bm.verts.new((r * math.cos(a), r * math.sin(a), zf)))
        loops.append(loop)
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    bm.faces.new(list(reversed(loops[0])))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


def area(name, loc, power, color, size, height, aim=(0, 0, 0.3)):
    bpy.ops.object.light_add(type="AREA", location=loc)
    o = bpy.context.object
    o.name = name
    o.rotation_euler = (Vector(aim) - o.location).to_track_quat("-Z", "Y").to_euler()
    o.data.energy, o.data.color = power, color
    o.data.shape = "RECTANGLE"
    o.data.size, o.data.size_y = size, height



black = material("Knob black", (0.010, 0.010, 0.011), 0.0, 0.34, 0.2)


def turned():
    """A lathe-turned metal cap: two bright fans opposite each other, the same on every knob wherever the light is."""
    m = material("Turned cap", (0.6, 0.6, 0.6), 0.25, 0.50, 0.0, 0.3)
    nt = m.node_tree
    def math_node(op, a, b=None):
        n = nt.nodes.new("ShaderNodeMath")
        n.operation = op
        for i, v in enumerate((a, b)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                nt.links.new(v, n.inputs[i])
        return n.outputs[0]
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(nt.nodes.new("ShaderNodeTexCoord").outputs["Object"], sep.inputs[0])
    ang = math_node("ARCTAN2", sep.outputs["Y"], sep.outputs["X"])
    fan = math_node("COSINE", math_node("MULTIPLY", math_node("ADD", ang, 0.95), 2.0))
    small = math_node("COSINE", math_node("MULTIPLY", math_node("ADD", ang, 0.4), 6.0))
    v = math_node("ADD", math_node("ADD", math_node("MULTIPLY", fan, 0.17), math_node("MULTIPLY", small, 0.035)), 0.46)
    mix = nt.nodes.new("ShaderNodeCombineColor")
    for i, k in enumerate((1.0, 1.005, 1.02)):
        nt.links.new(math_node("MULTIPLY", v, k), mix.inputs[i])
    nt.links.new(mix.outputs[0], nt.nodes["Principled BSDF"].inputs["Base Color"])
    return m


silver = turned()
rim = material("Window rim", (0.004, 0.004, 0.004), 0.0, 0.30, 0.3)
glass = material("Display glass", (0.012, 0.001, 0.001), 0.0, 0.42, 0.0, 0.08)
slot = material("Slot", (0.001, 0.001, 0.001), 0.0, 0.8)
grey = material("Key grey", srgb((124, 126, 130)), 0.0, 0.44, 0.08)
ivory = material("Key ivory", srgb((224, 220, 200)), 0.0, 0.40, 0.12)
lamp = material("Lamp off", srgb((92, 10, 10)), 0.0, 0.16, 0.7)

R, KH = G.KNOB_R / G.PPU, 0.40
CAPR = 0.72


def knob(px, py, z, r=R, h=KH):
    x, y = wx(px), wy(py, z)
    lathe("Skirt", x, y, z, [(0, 0.98 * r, 0), (0.04 * h, 1.0 * r, 0), (0.12 * h, 0.98 * r, 0), (0.17 * h, 0.90 * r, 0)], black)
    lathe("Grip", x, y, z, [(0.14 * h, 0.89 * r, 0), (0.22 * h, 0.89 * r, 1), (0.88 * h, 0.83 * r, 1), (0.94 * h, 0.81 * r, 0), (0.96 * h, 0.76 * r, 0)],
          black, flutes=32, depth=0.07, seg=384)
    lathe("Cap", x, y, z, [(0.92 * h, 0.76 * r, 0), (1.0 * h, 0.75 * r, 0), (1.03 * h, CAPR * r, 0), (1.031 * h, 0.985 * CAPR * r, 0),
                               (1.031 * h, 0.97 * CAPR * r, 0), (1.022 * h, 0.94 * CAPR * r, 0), (1.022 * h, 0.92 * CAPR * r, 0), (1.022 * h, 0.90 * CAPR * r, 0),
                               (1.022 * h, 0.02 * r, 0)], silver)


def window(q, z, rimw=3):
    x0, y0, x1, y1 = q
    w = rimw
    slab("Glass", x0, y0, x1, y1, z + 0.012, 0.03, glass, 0.008, 2)
    for a in ((x0 - w, y0 - w, x1 + w, y0), (x0 - w, y1, x1 + w, y1 + w), (x0 - w, y0 - w, x0, y1 + w), (x1, y0 - w, x1 + w, y1 + w)):
        slab("Rim", *a, z + 0.034, 0.05, rim, 0.010, 3)


def key(q, mat, z):
    x0, y0, x1, y1 = q
    slab("Key well", x0 - 1, y0 - 1, x1 + 1, y1 + 1, z + 0.006, 0.02, slot, 0.006, 2)
    slab("Key", x0 + 2, y0 + 2, x1 - 2, y1 - 6, z + 0.15, 0.15, mat, 0.035, 5)


def led(px, py, z, r=0.062):
    x, y = wx(px), wy(py, z)
    lathe("Lamp ring", x, y, z, [(0, 1.35 * r, 0), (0.012, 1.30 * r, 0), (0.014, 1.05 * r, 0)], rim, seg=48)
    lathe("Lamp", x, y, z, [(0.0, r, 0), (0.35 * r, 0.95 * r, 0), (0.7 * r, 0.68 * r, 0), (0.88 * r, 0.30 * r, 0), (0.9 * r, 0.003, 0)], lamp, seg=48)


def wipe():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)


def bake(page):
    wipe()
    PAGE, blocks = page[0], page[3]
    NAME = pname(page)
    ZP = Z + 0.025                                # the face of the black plates
    slab("Chassis", -120, -120, G.W + 120, G.H + 160, 0.10, 0.4, material("Chassis", (0.003, 0.002, 0.002), 0.0, 0.6), 0)
    metal = projected(material("Aluminium", (0.5, 0.5, 0.5), 0.75, 0.46), "metal.png", 0, 0, G.W, G.H, Z)
    slab("Front", G.EDGE - 2, 1, G.W - G.EDGE + 2, G.RAIL - 1, Z, 0.30, metal, 0.02, 4)
    face = grain(projected(material("Plate", (0.01, 0.01, 0.01), 0.0, 0.50, 0.0, 0.20), "print_%s.png" % NAME, 0, 0, G.W, G.H, ZP,
                           top_only=(0.004, 0.004, 0.004)), 420.0, 0.06)
    for q in G.plates(PAGE):
        slab("Plate", *q, ZP, 0.10, face, 0.018, 3)
    for x0, x1 in ((0, G.EDGE), (G.W - G.EDGE, G.W)):
        wd = projected(material("Cheek", (0.05, 0.02, 0.01), 0.0, 0.50, 0.06, 0.2), "wood.png", x0, 0, G.EDGE, G.H, Z + 0.12)
        slab("Cheek", x0, -6, x1, G.H + 6, Z + 0.12, 0.32, wd, 0.045, 5)
    ZR = Z + 0.05
    wd = projected(material("Rail", (0.05, 0.02, 0.01), 0.0, 0.48, 0.08, 0.2), "rail.png", 0, G.RAIL, G.W, G.H - G.RAIL + 8, ZR)
    slab("Rail", G.EDGE, G.RAIL, G.W - G.EDGE, G.H + 8, ZR, 0.35, wd, 0.045, 5)
    tag = projected(material("Name plate", (0.5, 0.5, 0.5), 0.55, 0.48), "print_%s.png" % NAME, 0, 0, G.W, G.H, ZR + 0.03)
    slab("Name plate", *G.PLATE, ZR + 0.03, 0.06, tag, 0.012, 3)

    if PAGE == "MAMMOTHZ":
        window(G.LED_WIN, ZP, 4)
        window(G.NAME_WIN1, ZP, 3)
        for pid, word, under, t, cap in G.keypad():
            key(cap, ivory, ZP)
        for o in range(3):
            for q in G.readouts(o):
                window(q, ZP, 2)
            for v in range(6):
                led(*G.lamp(v, o), ZP, 0.085)
    else:
        slab("Inset", *G.INSET, ZR + 0.02, 0.05, material("Inset", (0.006, 0.006, 0.006), 0.0, 0.5, 0.0, 0.2), 0.012, 3)
        window(G.NAME_WIN, ZR + 0.02, 2)
        for k in (G.PREV, G.NEXT):
            key((k[0] + 3, k[1] + 1, k[2] - 3, k[3] - 1), ivory, ZR + 0.02)

    for c, (title, controls) in enumerate(blocks):
        for r, ctl in enumerate(controls):
            q = G.cell(PAGE, c, r)
            if ctl[1] == "knob":
                p = G.parts(q)
                knob(*p["knob"], ZP)
                window(p["window"], ZP, 2)
            else:
                n = 1 if ctl[1] == "toggle" else 3 if ctl[1] == "wave" else len(ctl[3])
                for t in G.key_cells(q, n):
                    cap, at = G.cap_at(t, ctl[1] == "toggle")
                    key(cap, ivory if ctl[0] in G.IVORY else grey, ZP)
                    led(*at, ZP)

    area("Key softbox", (-8, 6, 15), 1500, (1.0, 0.97, 0.94), 9, 6)
    area("Front fill", (2, -12, 9), 520, (1.0, 0.98, 0.96), 14, 4)
    area("Right edge", (12, 2, 7), 420, (0.82, 0.90, 1.0), 4, 8)
    area("Back strip", (0, 10, 7), 300, (1.0, 0.94, 0.86), 13, 1.2)

    bpy.ops.object.camera_add(location=(0, -ST * 40, CT * 40), rotation=(T, 0, 0))
    cam = bpy.context.object
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = G.W / G.PPU
    cam.data.clip_end = 500
    scene.camera = cam
    scene.render.filepath = str(OUT / (("draft_%s.png" if DRAFT else "plate_%s.png") % NAME))
    bpy.ops.render.render(write_still=True)


(OUT / "pointer.json").write_text(json.dumps(dict(dy=round(-KH * 1.03 * ST * G.PPU, 2), rx=round(R * CAPR * G.PPU, 2),
                                                  ry=round(R * CAPR * CT * G.PPU, 2)), indent=1) + "\n")
names = ARGS[ARGS.index("--page") + 1].split(",") if "--page" in ARGS else [pname(p) for p in G.PAGES]
for page in G.PAGES:
    if pname(page) in names:
        bake(page)
