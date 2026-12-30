"""Optional comparison plates for a locally built, covered reference body."""
import math
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector
import numpy as np

VIEWS = {"front": 0, "angle": 38, "side": 90, "back": 180}
SCALE = 50


def aim(scene, data, xyz, height):
    obj = bpy.data.objects.new(data.name, data)
    scene.collection.objects.link(obj)
    obj.location = Vector(xyz) / SCALE
    direction = Vector((0, 0, height / SCALE)) - obj.location
    obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    return obj


def studio():
    """One camera and light rig for all projects, weights and states."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 18
    scene.cycles.max_bounces = 2
    scene.cycles.diffuse_bounces = 1
    scene.cycles.use_denoising = True
    scene.cycles.use_adaptive_sampling = False
    scene.cycles.seed = 486
    scene.render.use_persistent_data = True
    devices = bpy.context.preferences.addons["cycles"].preferences
    if any(k[0] == "OPTIX" for k in devices.get_device_types(bpy.context)):
        devices.compute_device_type = "OPTIX"
        devices.refresh_devices()
        if any(d.type == "OPTIX" for d in devices.devices):
            for device in devices.devices:
                device.use = device.type == "OPTIX"
            scene.cycles.device = "GPU"
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.view_settings.exposure = -.6
    scene.render.resolution_percentage = 100
    scene.render.resolution_x, scene.render.resolution_y = 760, 1280
    scene.render.film_transparent = True
    fmt = scene.render.image_settings
    fmt.file_format, fmt.color_mode, fmt.quality = "WEBP", "RGBA", 95
    scene.world = bpy.data.worlds.new("Studio")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (.30, .365, .44, 1)
    bg.inputs[1].default_value = .28
    camera = bpy.data.cameras.new("Parallel camera")
    camera.type, camera.ortho_scale = "ORTHO", 111 / SCALE
    scene.camera = aim(scene, camera, (0, 290, 63), 63)
    for name, xyz, size, power, colour in (
        ("Key", (82, 75, 178), 64, 145, (1., .935, .85)),
        ("Fill", (-94, 51, 95), 94, 32, (.68, .82, 1)),
        ("Rim", (-55, -49, 142), 65, 115, (.7, .85, 1.)),
        ("Floor", (18, 89, -18), 80, 9, (.86, .92, 1.)),
    ):
        light = bpy.data.lights.new(name, type="AREA")
        aim(scene, light, xyz, 81)
        light.energy, light.shape, light.size, light.color = power, "DISK", size / SCALE, colour
    return scene


def material(name, colour, roughness):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    node = mat.node_tree.nodes["Principled BSDF"]
    node.inputs["Base Color"].default_value = (*colour, 1.)
    node.inputs["Roughness"].default_value = roughness
    node.inputs["Specular IOR Level"].default_value = .28
    return mat


def part(scene, points, triangles, mat):
    mesh = bpy.data.meshes.new(mat.name)
    mesh.from_pydata((points / SCALE).tolist(), [], triangles.tolist())
    mesh.update()
    # Weld coincident UV seam duplicates on the render copy only.
    welded = bmesh.new()
    welded.from_mesh(mesh)
    bmesh.ops.remove_doubles(welded, verts=list(welded.verts), dist=.000002)
    welded.to_mesh(mesh)
    welded.free()
    mesh.polygons.foreach_set("use_smooth", np.ones(len(mesh.polygons), dtype=np.bool_))
    mesh.materials.append(mat)
    obj = bpy.data.objects.new(mat.name, mesh)
    scene.collection.objects.link(obj)
    return obj


def capture(scene, objects, folder, key):
    for view, degrees in VIEWS.items():
        for obj in objects:
            obj.rotation_euler[2] = math.radians(degrees)
        file = folder / f"{key}-{view}.webp"
        scene.render.filepath = str(file)
        bpy.ops.render.render(write_still=True)
        if not file.is_file() or file.stat().st_size == 0:
            raise RuntimeError(f"Failed to render {file}")
    for obj in objects:
        mesh = obj.data
        bpy.data.objects.remove(obj, do_unlink=True)
        bpy.data.meshes.remove(mesh)


def render(folder, options):
    output = Path(options["views"])
    output.mkdir(exist_ok=False)
    scene = studio()
    clay = material("Stone", (.485, .465, .43), .54)
    cloth = material("Fabric", (.053, .138, .165), .76)
    count = 0
    for family in options["families"]:
        pieces = 2 if family == "himbo" else 3
        for weight in (0, 1):
            for variant in ("original", "variant"):
                model = f"{family}-{weight}-{variant}"
                with np.load(folder / f"{model}.npz") as data:
                    for state in dict.fromkeys(options["render"]):
                        if state == "rest" and variant != "original":
                            continue  # Identical neutral coordinates, verified by endpoints.py.
                        objects = [part(scene, data[f"{state}{i}"], data[f"tri{i}"], cloth if i else clay)
                                   for i in range(pieces)]
                        capture(scene, objects, output, f"{model}-{state}")
                        count += len(VIEWS)
    return count
