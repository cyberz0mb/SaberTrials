"""Bake Flikd Design's animated GLBs into transparent overhead indicators with Blender 5.2.

Run Blender in background mode with this script, then -- input.glb output_folder jedi|sith.
The original rigs and materials are used only in a fresh scene.
"""
import math
from pathlib import Path
import sys

import bpy
from mathutils import Vector


def aim(obj, point):
    obj.rotation_euler = (point - obj.location).to_track_quat('-Z', 'Y').to_euler()


def light(name, position, size, power, tint, center, scale):
    data = bpy.data.lights.new(name, 'AREA')
    data.energy = power * scale ** 2
    data.color = tint
    data.shape = 'DISK'
    data.size = size * scale
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    obj.location = center + Vector(position) * scale
    aim(obj, center)


if bpy.app.version[:2] != (5, 2):
    raise RuntimeError("Use Blender 5.2")
source, output, kind, *frame_range = sys.argv[sys.argv.index('--') + 1:]
first, stop = (map(int, frame_range) if frame_range else (0, 32))
if kind not in ('jedi', 'sith'):
    raise ValueError(kind)
folder = Path(output) / kind
folder.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=source)
scene = bpy.context.scene
meshes = [obj for obj in scene.objects if obj.type == 'MESH']


def pose(seconds):
    frame = seconds * scene.render.fps / scene.render.fps_base
    scene.frame_set(math.floor(frame), subframe=frame % 1)


def bounds():
    graph = bpy.context.evaluated_depsgraph_get()
    points = []
    for obj in meshes:
        evaluated = obj.evaluated_get(graph)
        mesh = evaluated.to_mesh()
        points.extend(evaluated.matrix_world @ v.co for v in mesh.vertices)
        evaluated.to_mesh_clear()
    return [Vector([op(p[i] for p in points) for i in range(3)]) for op in (min, max)]


pose(0)
low, high = bounds()
center = (low + high) * 0.5
size = max(high - low)
scene.render.engine = 'CYCLES'
scene.cycles.device = 'CPU'
scene.cycles.samples = 6
scene.cycles.use_denoising = True
scene.render.film_transparent = True
scene.render.resolution_x = scene.render.resolution_y = 192
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = 'PNG'
scene.render.image_settings.color_mode = 'RGBA'
scene.render.threads_mode = 'FIXED'
scene.render.threads = 5
scene.view_settings.view_transform = 'AgX'
world = bpy.data.worlds.new('Soft fill')
scene.world = world
world.use_nodes = True
world.node_tree.nodes.get('Background').inputs[0].default_value = (.33, .39, .53, 1)
world.node_tree.nodes.get('Background').inputs[1].default_value = .7
light('Warm key', (-2, -3, 4), 3, 640, (1, .88, .68), center, size)
light('Cool rim', (2, 1, 2), 2, 520, (.45, .73, 1), center, size)
light('Front fill', (1, -3, 1), 2, 220, (1, .84, .66), center, size)
camera = bpy.data.objects.new('Overhead indicator camera', bpy.data.cameras.new('Orthographic portrait'))
scene.collection.objects.link(camera)
scene.camera = camera
camera.data.type = 'ORTHO'
camera.data.clip_start = size * .005
camera.data.clip_end = size * 20

# Sample the authored opening movement, hold it while orbiting, and return to the exact closed pose.
count = 32
samples = []
for i in range(count):
    seconds = (3.0 if kind == 'jedi' else 2.8) * i / count
    if kind == 'sith':
        opening = min(1, max(0, (seconds - 1.2) / .4), max(0, (2.8 - seconds) / .4))
        source_time = 1.7 + .83 * opening
    else:
        opening = min(1, max(0, (seconds - .55) / .65), max(0, (2.9 - seconds) / .7))
        # The first 50 source frames open the upper four corners. The
        # lower four use frames 50-100. Hold at full extension before
        # the next part of the original animation starts rotating.
        source_time = (100.0 / 30.0) * opening
    turn = math.tau * i / count
    angle = math.radians(30) + (.22 if kind == 'jedi' else .17) * math.sin(turn)
    direction = Vector((math.sin(angle), -math.cos(angle), .55 if kind == 'jedi' else .24))
    camera.location = center + direction * size * 4
    aim(camera, center)
    pose(source_time)
    lo, hi = bounds()
    samples.append((source_time, camera.location.copy(), camera.rotation_euler.copy(), lo, hi))

# Fixed framing keeps the model steady while the gold corners open and close.
camera.data.ortho_scale = size * (2.55 if kind == 'jedi' else 1.65)
base_scale = camera.data.ortho_scale
extents = []
for idx in (0, 14, 21):
    seconds, loc, rotation, _, _ = samples[idx]
    pose(seconds)
    camera.location, camera.rotation_euler = loc, rotation
    probe = folder / 'framing.png'
    scene.render.filepath = str(probe)
    bpy.ops.render.render(write_still=True)
    image = bpy.data.images.load(str(probe), check_existing=False)
    width, height = image.size
    alpha = image.pixels[:][3::4]
    solid = [(i % width, i // width) for i, a in enumerate(alpha) if a > .12]
    bpy.data.images.remove(image)
    if not solid:
        raise RuntimeError('Holocron has no visible silhouette')
    extents.extend(solid)
probe.unlink()
xs, ys = zip(*extents)
offset_x = (min(xs) + max(xs) + 1 - width) * .5 * base_scale / width
offset_y = (min(ys) + max(ys) + 1 - height) * .5 * base_scale / height
camera.data.ortho_scale *= 1.35 * max((max(xs) - min(xs) + 1) / width,
                                      (max(ys) - min(ys) + 1) / height)
for i, (source_time, loc, angles, _, _) in enumerate(samples):
    if not first <= i < stop:
        continue
    pose(source_time)
    camera.location = loc + angles.to_matrix() @ Vector((offset_x, offset_y, 0))
    camera.rotation_euler = angles
    scene.render.filepath = str(folder / f'{i:02d}.png')
    bpy.ops.render.render(write_still=True)
print('Baked', kind, stop-first, 'frames in Blender', bpy.app.version_string, flush=True)
