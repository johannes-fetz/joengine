#!/usr/bin/env python3
"""Jo Engine glTF 2.0 importer: a .glb or .gltf file (the export of Blender, File > Export > glTF 2.0) -> JOM file, through
the converter of the Jo Engine (jo_model.py, which calls it for a .glb or .gltf file):

    python3 jo_model.py MODEL.glb -o cd/MODEL.JOM [--scale S] [--embed-textures] [--key-time T]

What it reads:
    - the meshes of the scene (triangles), their materials (base color, its texture, the options of the MTL files of
      jo_model.py in the custom properties of the material: "jo_light": 1, "jo_dual": 1...), the vertex colors (COLOR_0,
      gouraud) and the texture coordinates (TEXCOORD_0: which corner of a quad shows the top left of its texture)
    - the skin: the bones (the joints) and the weights of each point (JOINTS_0, WEIGHTS_0). The engine moves a point by 2
      bones at most (jo_3d_skin_point): the 2 heaviest are kept, their weights scaled to a sum of 1
    - the animations of the bones (rotations, the translation of the root bone): sampled at their keys if all the keys are
      the same time apart, else every --key-time seconds (default KEY_TIME). An animation whose last pose is its first one
      loops (that last key is removed: the engine goes back to the first one)
    - a mesh without a skin under a bone (a sword in a hand) follows the bone. Without a skin, the animated meshes are
      rigid parts: each one is a bone (a jeep and its wheels)

What the Saturn changes:
    - the VDP1 draws quads: 2 triangles that make a flat quad (the export of a quad of Blender) become a quad again, the
      others are quads with 2 corners the same
    - the VDP1 maps the whole texture on a quad (no texture coordinates): a texture atlas is not possible, a material has
      a texture for its whole quads (like the OBJ files, see jo_model.py)
    - the bones turn around their joint (the angles of the engine: X, then Y, then Z), the root bone moves the whole
      model; the other translations and the scales of the animations are not kept (a warning gives the largest error)
    - 32 bones at most: the bones without points and without children with points are removed

The converter prints the largest distance between the points drawn by the engine (2 bones, angles of 16 bits) and the
points of the glTF file (all their bones), in the keys of the animations.
"""
import base64
import json
import math
import os
import re
import struct
import tempfile

import jo_model

GLB_MAGIC = 0x46546C67          # "glTF"
GLB_JSON = 0x4E4F534A
GLB_BIN = 0x004E4942
TRIANGLES = 4
COMPONENTS = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}
TYPES = {5120: ('b', 127.0), 5121: ('B', 255.0), 5122: ('h', 32767.0), 5123: ('H', 65535.0), 5125: ('I', 0.0),
         5126: ('f', 0.0)}
KEY_TIME = 1.0 / 30             # Seconds between 2 keys of an animation sampled (--key-time)
KEY_TIME_TOLERANCE = 1e-3       # Keys the same time apart: their spacings differ by less than this part
LOOP_ANGLE = 0.5                # Degrees: the last pose is the first one (a loop) when its bones are this near
LOOP_DISTANCE = 0.002           # ... and its root this near (x the height of the model)
QUAD_MAX_FOLD = 25.0            # Degrees between the 2 triangles of a quad rebuilt
WEIGHT_MIN = 1.0 / 512          # Weights smaller than this are not kept
DROPPED_WEIGHT_WARNING = 0.05   # A point that loses more weight than this (bones 3 and 4) is counted in a warning
POSE_ERROR_WARNING = 0.01       # A pose error over this part of the height of the model is a warning
MAX_BONES = 32
NAME_LENGTH = 15


class GltfError(jo_model.ModelError):
    pass


# ---------------------------------------------------------------- matrices (lists, row major, 4 x 4)

def identity():
    return [[1.0 if i == j else 0.0 for j in range(4)] for i in range(4)]


def mat_mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def mat_point(m, p):
    return tuple(m[i][0] * p[0] + m[i][1] * p[1] + m[i][2] * p[2] + m[i][3] for i in range(3))


def mat_inverse(m):
    import numpy as np
    return np.linalg.inv(np.array(m)).tolist()


def quat_matrix(q):
    x, y, z, w = q
    n = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    x, y, z, w = x / n, y / n, z / n, w / n
    return [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]


def trs_matrix(t, r, s):
    m = quat_matrix(r)
    out = identity()
    for i in range(3):
        for j in range(3):
            out[i][j] = m[i][j] * s[j]
        out[i][3] = t[i]
    return out


def slerp(a, b, t):
    dot = sum(x * y for x, y in zip(a, b))
    if dot < 0:
        b = [-v for v in b]
        dot = -dot
    if dot > 0.9995:
        return [x + (y - x) * t for x, y in zip(a, b)]
    theta = math.acos(min(1.0, dot))
    s = math.sin(theta)
    ka = math.sin((1 - t) * theta) / s
    kb = math.sin(t * theta) / s
    return [ka * x + kb * y for x, y in zip(a, b)]


def rotation_of(m):
    """The rotation of the 3 x 3 part of a matrix (without its scale: the nearest rotation) and its scale"""
    import numpy as np
    a = np.array([row[:3] for row in m[:3]])
    u, s, vt = np.linalg.svd(a)
    r = u @ vt
    if np.linalg.det(r) < 0:
        u[:, 2] = -u[:, 2]
        r = u @ vt
    return r.tolist(), max(abs(v - 1.0) for v in s)


def euler_xyz(r):
    """The angles (degrees) of a rotation in the order of the engine: around X, then Y, then Z (r = Rz Ry Rx)"""
    sy = max(-1.0, min(1.0, -r[2][0]))
    ay = math.asin(sy)
    if abs(sy) < 0.999999:
        ax = math.atan2(r[2][1], r[2][2])
        az = math.atan2(r[1][0], r[0][0])
    else:
        ax = math.atan2(-r[1][2], r[1][1])
        az = 0.0
    return [math.degrees(v) for v in (ax, ay, az)]


def rot_xyz(angles):
    ax, ay, az = [math.radians(v) for v in angles]
    cx, sx, cy, sy, cz, sz = math.cos(ax), math.sin(ax), math.cos(ay), math.sin(ay), math.cos(az), math.sin(az)
    return [[cy * cz, sx * sy * cz - cx * sz, cx * sy * cz + sx * sz],
            [cy * sz, sx * sy * sz + cx * cz, cx * sy * sz - sx * cz],
            [-sy, sx * cy, cx * cy]]


def mul3(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def transpose3(a):
    return [[a[j][i] for j in range(3)] for i in range(3)]


def apply3(a, v):
    return tuple(sum(a[i][k] * v[k] for k in range(3)) for i in range(3))


# ---------------------------------------------------------------- file

class Gltf:
    def __init__(self, path):
        self.path = path
        self.dir = os.path.dirname(os.path.abspath(path))
        data = open(path, 'rb').read()
        self.bin = None
        if len(data) >= 12 and struct.unpack('<I', data[:4])[0] == GLB_MAGIC:
            p = 12
            while p + 8 <= len(data):
                size, kind = struct.unpack('<II', data[p:p + 8])
                body = data[p + 8:p + 8 + size]
                if kind == GLB_JSON:
                    self.json = json.loads(body.decode('utf-8'))
                elif kind == GLB_BIN and self.bin is None:
                    self.bin = body
                p += 8 + size
        else:
            self.json = json.loads(data.decode('utf-8'))
        if not str(self.json.get('asset', {}).get('version', '')).startswith('2'):
            raise GltfError('%s: not a glTF 2.0 file' % path)
        for ext in self.json.get('extensionsRequired', []):
            raise GltfError('%s: extension %s not supported (export without compression)' % (path, ext))
        self.buffers = [self.buffer(b, k) for k, b in enumerate(self.json.get('buffers', []))]
        self.cache = {}

    def buffer(self, b, index):
        uri = b.get('uri')
        if uri is None:
            if index != 0 or self.bin is None:
                raise GltfError('buffer %d: no data' % index)
            return self.bin
        if uri.startswith('data:'):
            return base64.b64decode(uri.split(',', 1)[1])
        return open(os.path.join(self.dir, uri.replace('%20', ' ')), 'rb').read()

    def view(self, index):
        v = self.json['bufferViews'][index]
        data = self.buffers[v['buffer']]
        start = v.get('byteOffset', 0)
        return data[start:start + v['byteLength']], v.get('byteStride')

    def accessor(self, index):
        """The values of an accessor: a list of tuples (floats, or ints for the indexes and the joints)"""
        if index in self.cache:
            return self.cache[index]
        a = self.json['accessors'][index]
        n = COMPONENTS[a['type']]
        fmt, norm = TYPES[a['componentType']]
        size = struct.calcsize('<' + fmt)
        count = a['count']
        out = [[0] * n for _ in range(count)]
        if 'bufferView' in a:
            data, stride = self.view(a['bufferView'])
            offset = a.get('byteOffset', 0)
            stride = stride or n * size
            for i in range(count):
                out[i] = list(struct.unpack_from('<%d%s' % (n, fmt), data, offset + i * stride))
        sparse = a.get('sparse')
        if sparse:
            idx = sparse['indices']
            ifmt = TYPES[idx['componentType']][0]
            data, _ = self.view(idx['bufferView'])
            where = struct.unpack_from('<%d%s' % (sparse['count'], ifmt), data, idx.get('byteOffset', 0))
            val = sparse['values']
            data, _ = self.view(val['bufferView'])
            for k, i in enumerate(where):
                out[i] = list(struct.unpack_from('<%d%s' % (n, fmt), data, val.get('byteOffset', 0) + k * n * size))
        if a.get('normalized') and norm:
            out = [[max(-1.0, v / norm) for v in row] for row in out]
        self.cache[index] = [tuple(row) for row in out]
        return self.cache[index]

    def image_bytes(self, index):
        img = self.json['images'][index]
        if 'bufferView' in img:
            return self.view(img['bufferView'])[0]
        uri = img['uri']
        if uri.startswith('data:'):
            return base64.b64decode(uri.split(',', 1)[1])
        return open(os.path.join(self.dir, uri.replace('%20', ' ')), 'rb').read()


def local_trs(node):
    if 'matrix' in node:
        m = node['matrix']
        mm = [[m[c * 4 + r] for c in range(4)] for r in range(4)]
        import numpy as np
        a = np.array(mm)
        t = a[:3, 3].tolist()
        s = [float(np.linalg.norm(a[:3, k])) for k in range(3)]
        rot = a[:3, :3] / np.array(s)
        w = math.sqrt(max(0.0, 1 + rot[0, 0] + rot[1, 1] + rot[2, 2])) / 2
        x = math.copysign(math.sqrt(max(0.0, 1 + rot[0, 0] - rot[1, 1] - rot[2, 2])) / 2, rot[2, 1] - rot[1, 2])
        y = math.copysign(math.sqrt(max(0.0, 1 - rot[0, 0] + rot[1, 1] - rot[2, 2])) / 2, rot[0, 2] - rot[2, 0])
        z = math.copysign(math.sqrt(max(0.0, 1 - rot[0, 0] - rot[1, 1] + rot[2, 2])) / 2, rot[1, 0] - rot[0, 1])
        return t, [x, y, z, w], s
    return list(node.get('translation', [0, 0, 0])), list(node.get('rotation', [0, 0, 0, 1])), list(node.get('scale', [1, 1, 1]))


def safe_name(name, used, default):
    n = re.sub(r'[^A-Za-z0-9_]', '_', name or default)[:NAME_LENGTH] or default
    base, k = n, 1
    while n in used:
        suffix = '_%d' % k
        n = base[:NAME_LENGTH - len(suffix)] + suffix
        k += 1
    used.add(n)
    return n


# ---------------------------------------------------------------- scene

class Scene:
    def __init__(self, g):
        self.g = g
        nodes = g.json.get('nodes', [])
        self.nodes = nodes
        self.parent = [-1] * len(nodes)
        for k, n in enumerate(nodes):
            for c in n.get('children', []):
                self.parent[c] = k
        scenes = g.json.get('scenes', [])
        scene = scenes[g.json.get('scene', 0)] if scenes else {'nodes': [k for k in range(len(nodes)) if self.parent[k] < 0]}
        self.order = []
        stack = list(reversed(scene.get('nodes', [])))
        while stack:
            k = stack.pop()
            self.order.append(k)
            stack.extend(reversed(nodes[k].get('children', [])))
        self.rest = [local_trs(n) for n in nodes]

    def world(self, trs=None):
        """The world matrices of the nodes (trs: the local translation, rotation and scale of each node, default: rest)"""
        trs = trs or self.rest
        out = [None] * len(self.nodes)
        for k in self.order:
            m = trs_matrix(*trs[k])
            out[k] = m if self.parent[k] < 0 else mat_mul(out[self.parent[k]], m)
        for k in range(len(out)):
            if out[k] is None:
                out[k] = trs_matrix(*trs[k])
        return out

    def ancestors(self, k):
        out = []
        while self.parent[k] >= 0:
            k = self.parent[k]
            out.append(k)
        return out


def channel_value(g, sampler, t):
    times = [v[0] for v in g.accessor(sampler['input'])]
    values = g.accessor(sampler['output'])
    mode = sampler.get('interpolation', 'LINEAR')
    if mode == 'CUBICSPLINE':
        values = values[1::3]
    if t <= times[0]:
        return list(values[0]), mode
    if t >= times[-1]:
        return list(values[len(times) - 1]), mode
    k = 0
    while k + 1 < len(times) and times[k + 1] < t:
        k += 1
    t0, t1 = times[k], times[k + 1]
    a, b = list(values[k]), list(values[k + 1])
    if mode == 'STEP' or t1 <= t0:
        return a, mode
    u = (t - t0) / (t1 - t0)
    if len(a) == 4:
        return slerp(a, b, u), mode
    return [x + (y - x) * u for x, y in zip(a, b)], mode


def animation_times(g, anim, key_time):
    """The times of the keys of an animation: its own if they are all the same time apart, else every key_time"""
    inputs = {s['input'] for s in anim['samplers']}
    times = sorted({round(v[0], 6) for i in inputs for v in g.accessor(i)})
    start, end = times[0], times[-1]
    if len(times) > 2:
        steps = [b - a for a, b in zip(times, times[1:])]
        if max(steps) - min(steps) <= KEY_TIME_TOLERANCE * max(steps):
            return times, steps[0]
    if end <= start:
        return [start], key_time
    count = max(1, int(round((end - start) / key_time)))
    step = (end - start) / count
    return [start + k * step for k in range(count + 1)], step


# ---------------------------------------------------------------- triangles to quads

def triangles_to_quads(triangles, positions):
    """Pairs of triangles that share an edge and the same material, and make a flat convex quad, become a quad (A, B, C,
    D: the order of the triangles; a quad twisted is cut again by jo_model.split_twisted()). triangles: [(3 points,
    material, node)]. Returns [(corners, material, node)]"""
    def normal(c):
        p = [positions[i] for i in c]
        n = jo_model.cross(jo_model.sub(p[1], p[0]), jo_model.sub(p[2], p[0]))
        length = jo_model.length(n)
        return tuple(v / length for v in n) if length > 0 else (0.0, 0.0, 0.0)

    edges = {}
    for k, (c, m, g) in enumerate(triangles):
        for e in range(3):
            a, b = c[e], c[(e + 1) % 3]
            edges.setdefault((min(a, b), max(a, b)), []).append(k)
    normals = [normal(t[0]) for t in triangles]
    candidates = []
    for (a, b), users in edges.items():
        if len(users) != 2:
            continue
        i, j = users
        ti, tj = triangles[i], triangles[j]
        if ti[1] != tj[1] or ti[2] != tj[2]:
            continue
        ci = list(ti[0])
        while not (ci[1] in (a, b) and ci[2] in (a, b)):
            ci = ci[1:] + ci[:1]
        x, y, z = ci
        w = [v for v in tj[0] if v not in (a, b)]
        if len(w) != 1 or list(tj[0]).index(y) != (list(tj[0]).index(z) + 1) % 3:
            continue
        quad = [x, y, w[0], z]
        fold = math.degrees(math.acos(max(-1.0, min(1.0, sum(p * q for p, q in zip(normals[i], normals[j]))))))
        if fold > QUAD_MAX_FOLD:
            continue
        corners = [positions[v] for v in quad]
        n = tuple(p + q for p, q in zip(normals[i], normals[j]))
        convex = all(sum(nn * cc for nn, cc in zip(n, jo_model.cross(jo_model.sub(corners[(k + 1) % 4], corners[k]),
                                                                      jo_model.sub(corners[(k + 2) % 4],
                                                                                   corners[(k + 1) % 4])))) > 0
                     for k in range(4))
        if not convex:
            continue
        candidates.append((fold - (1.0 if abs(i - j) == 1 else 0.0), min(i, j), i, j, quad))
    candidates.sort(key=lambda c: (c[0], c[1]))
    used = set()
    merged = {}
    for _, _, i, j, quad in candidates:
        if i in used or j in used:
            continue
        used.update((i, j))
        merged[min(i, j)] = quad
    out = []
    for k, (c, m, g) in enumerate(triangles):
        if k in merged:
            out.append((merged[k], m, g))
        elif k not in used:
            out.append((list(c), m, g))
    return out


# ---------------------------------------------------------------- import

class Imported:
    """What the importer reads: the points (rest pose, model space), their colors and texture coordinates, the polygons, the
    materials, the bones, their weights and the animations"""
    pass


def read_scene(path, key_time, warnings):
    g = Gltf(path)
    sc = Scene(g)
    rest_world = sc.world()
    meshes = [k for k in sc.order if 'mesh' in sc.nodes[k]]
    if not meshes:
        raise GltfError('%s: no mesh' % path)
    skins = g.json.get('skins', [])
    skinned = [k for k in meshes if 'skin' in sc.nodes[k]]
    if len({sc.nodes[k]['skin'] for k in skinned}) > 1:
        warnings.append('several skins: their bones are put together')
    animations = g.json.get('animations', [])
    joints = []
    for k in skinned:
        for j in skins[sc.nodes[k]['skin']]['joints']:
            if j not in joints:
                joints.append(j)
    if not skinned and animations:
        animated = {c['target'].get('node') for a in animations for c in a['channels']}
        for k in meshes:
            chain = [k] + sc.ancestors(k)
            owner = next((n for n in chain if n in animated), None)
            if owner is not None and owner not in joints:
                joints.append(owner)
    joint_set = set(joints)

    def joint_of(node):
        for n in [node] + sc.ancestors(node):
            if n in joint_set:
                return n
        return None

    im = Imported()
    im.points, im.colors, im.uvs, im.weights, im.triangles = [], [], [], [], []
    im.materials = g.json.get('materials', [])
    has_colors = False
    dropped = 0
    for k in meshes:
        node = sc.nodes[k]
        mesh = g.json['meshes'][node['mesh']]
        skin = skins[node['skin']] if 'skin' in node else None
        if skin is not None:
            ibm = g.accessor(skin['inverseBindMatrices']) if 'inverseBindMatrices' in skin else None
            # (a point in the rest pose: the sum of where its bones put it, see the glTF specification)
            bind = []
            for i, j in enumerate(skin['joints']):
                m = identity() if ibm is None else [[ibm[i][c * 4 + r] for c in range(4)] for r in range(4)]
                bind.append(mat_mul(rest_world[j], m))
        rigid = joint_of(k)
        for prim in mesh.get('primitives', []):
            if prim.get('mode', TRIANGLES) != TRIANGLES:
                warnings.append('mesh %s: a primitive that is not triangles is ignored' % mesh.get('name', node['mesh']))
                continue
            at = prim['attributes']
            pos = g.accessor(at['POSITION'])
            first = len(im.points)
            colors = g.accessor(at['COLOR_0']) if 'COLOR_0' in at else None
            has_colors = has_colors or colors is not None
            uvs = g.accessor(at['TEXCOORD_0']) if 'TEXCOORD_0' in at else None
            js = g.accessor(at['JOINTS_0']) if skin is not None and 'JOINTS_0' in at else None
            ws = g.accessor(at['WEIGHTS_0']) if js is not None and 'WEIGHTS_0' in at else None
            if skin is not None and 'JOINTS_1' in at:
                warnings.append('mesh %s: the bones 5 to 8 of the points (JOINTS_1) are ignored' % mesh.get('name', ''))
            for i, p in enumerate(pos):
                if ws is not None:
                    pairs = sorted(((w, skin['joints'][j]) for j, w in zip(js[i], ws[i]) if w > 0), reverse=True)
                    total = sum(w for w, _ in pairs) or 1.0
                    pairs = [(w / total, j) for w, j in pairs]
                    q = [0.0, 0.0, 0.0]
                    for w, j in pairs:
                        jp = mat_point(bind[skin['joints'].index(j)], p)
                        q = [a + w * b for a, b in zip(q, jp)]
                    if sum(w for w, _ in pairs[2:]) > DROPPED_WEIGHT_WARNING:
                        dropped += 1
                    im.points.append(tuple(q))
                    im.weights.append([(j, w) for w, j in pairs])
                else:
                    im.points.append(mat_point(rest_world[k], p))
                    im.weights.append([(rigid, 1.0)] if rigid is not None else [])
                c = colors[i] if colors is not None else None
                im.colors.append(tuple(c[:3]) if c is not None else None)
                u = uvs[i] if uvs is not None else None
                im.uvs.append((u[0], 1.0 - u[1]) if u is not None else None)
            if 'indices' in prim:
                idx = [v[0] for v in g.accessor(prim['indices'])]
            else:
                idx = list(range(len(pos)))
            for t in range(0, len(idx) - 2, 3):
                c = [first + idx[t], first + idx[t + 1], first + idx[t + 2]]
                if len(set(c)) == 3:
                    im.triangles.append((c, prim.get('material'), k))
    if dropped:
        warnings.append('%d points lose more than %d %% of their weight (the engine keeps 2 bones per point)'
                        % (dropped, int(DROPPED_WEIGHT_WARNING * 100)))
    if not has_colors:
        im.colors = [None] * len(im.points)
    else:
        im.colors = [c if c is not None else (1.0, 1.0, 1.0) for c in im.colors]
    # Bones: the joints with points, and their ancestors among the joints (the others are removed)
    weighted = {j for ws in im.weights for j, w in ws if w >= WEIGHT_MIN}
    kept = set()
    for j in joints:
        if j in weighted:
            kept.add(j)
            kept.update(a for a in sc.ancestors(j) if a in joint_set)
    im.bones = [k for k in sc.order if k in kept]
    if len(im.bones) > MAX_BONES:
        raise GltfError('%d bones with points (the engine: %d at most)' % (len(im.bones), MAX_BONES))
    used = set()
    im.bone_names = [safe_name(sc.nodes[k].get('name'), used, 'bone%d' % i) for i, k in enumerate(im.bones)]
    im.bone_parent = []
    for k in im.bones:
        p = next((a for a in sc.ancestors(k) if a in kept), None)
        im.bone_parent.append(None if p is None else im.bones.index(p))
    im.pivots = [mat_point(rest_world[k], (0, 0, 0)) for k in im.bones]
    loose = [i for i, ws in enumerate(im.weights) if not ws]
    if im.bones and loose:
        warnings.append('%d points out of the skeleton follow the bone %s' % (len(loose), im.bone_names[0]))
        for i in loose:
            im.weights[i] = [(im.bones[0], 1.0)]
    im.animations = []
    if im.bones:
        rest_inverse = {k: mat_inverse(rest_world[k]) for k in im.bones}
        ys = [p[1] for p in im.points]
        height = (max(ys) - min(ys)) or 1.0
        for a in animations:
            im.animations.append(sample_animation(g, sc, a, im, rest_inverse, key_time, height, warnings))
    im.scene = sc
    im.gltf = g
    return im


def sample_animation(g, sc, a, im, rest_inverse, key_time, height, warnings):
    """An animation of the skeleton: the keys of jo_model.py (root offset, angles of each bone around its parent)"""
    times, step = animation_times(g, a, key_time)
    targets = {}
    for c in a['channels']:
        node = c['target'].get('node')
        if node is None or c['target']['path'] not in ('translation', 'rotation', 'scale'):
            continue
        targets.setdefault(node, {})[c['target']['path']] = a['samplers'][c['sampler']]
    keys = []
    worst_scale = 0.0
    worst_move = 0.0
    for t in times:
        trs = [list(map(list, v)) for v in sc.rest]
        for node, paths in targets.items():
            for path, sampler in paths.items():
                value, _ = channel_value(g, sampler, t)
                trs[node][{'translation': 0, 'rotation': 1, 'scale': 2}[path]] = value
        world = sc.world(trs)
        rotations = []
        moved = []
        for b, k in enumerate(im.bones):
            d = mat_mul(world[k], rest_inverse[k])
            r, scale = rotation_of(d)
            worst_scale = max(worst_scale, scale)
            rotations.append(r)
            moved.append(mat_point(d, im.pivots[b]))
        key = {}
        for b in range(len(im.bones)):
            p = im.bone_parent[b]
            local = rotations[b] if p is None else mul3(transpose3(rotations[p]), rotations[b])
            key[im.bone_names[b]] = euler_xyz(local)
        root = 0
        key['root'] = [m - q for m, q in zip(moved[root], im.pivots[root])]
        # (where the engine puts each joint: rotations around the joints of the parents, against the glTF)
        place = [None] * len(im.bones)
        for b in range(len(im.bones)):
            p = im.bone_parent[b]
            if p is None:
                place[b] = moved[b] if b == root else tuple(v + r for v, r in zip(im.pivots[b], key['root']))
            else:
                place[b] = tuple(v + w for v, w in zip(place[p], apply3(rotations[p], jo_model.sub(im.pivots[b], im.pivots[p]))))
            worst_move = max(worst_move, jo_model.length(jo_model.sub(place[b], moved[b])))
        keys.append(key)
    for b, name in enumerate(im.bone_names):
        for k in range(1, len(keys)):
            keys[k][name] = [v + round((u - v) / 360.0) * 360.0 for u, v in zip(keys[k - 1][name], keys[k][name])]
    loop = len(keys) > 1 and all(abs(u - v) < LOOP_ANGLE for n in im.bone_names for u, v in zip(keys[0][n], keys[-1][n])) and \
        jo_model.length(jo_model.sub(keys[0]['root'], keys[-1]['root'])) < LOOP_DISTANCE * height
    if loop:
        keys = keys[:-1]
    name = a.get('name') or 'anim%d' % len(im.animations)
    if worst_scale > 0.01:
        warnings.append('animation %s: the scales of the bones are not kept (up to %.0f %%)' % (name, worst_scale * 100))
    if worst_move > POSE_ERROR_WARNING * height:
        warnings.append('animation %s: the bones move away from their parent (up to %.3f): only the root moves the model'
                        % (name, worst_move))
    return {'name': name[:NAME_LENGTH], 'key_time': step, 'loop': loop, 'keys': keys}


# ---------------------------------------------------------------- files for jo_model.py

def material_lines(g, mat, k, tmp, used_images):
    """The MTL lines of a material (its texture written as a PNG in tmp)"""
    lines = []
    pbr = mat.get('pbrMetallicRoughness', {})
    color = pbr.get('baseColorFactor', [1, 1, 1, 1])
    lines.append('Kd %g %g %g' % tuple(color[:3]))
    if color[3] < 1 or mat.get('alphaMode') == 'BLEND':
        lines.append('d 0.5')
    if mat.get('doubleSided'):
        lines.append('jo_dual 1')
    tex = pbr.get('baseColorTexture')
    if tex is not None:
        image = g.json['textures'][tex['index']].get('source')
        if image is not None:
            if image not in used_images:
                img = g.json['images'][image]
                name = re.sub(r'[^A-Za-z0-9_]', '_', img.get('name') or os.path.splitext(os.path.basename(img.get('uri', '')))[0]
                              or 'image%d' % image)
                path = os.path.join(tmp, name + '.png')
                with open(path, 'wb') as f:
                    f.write(g.image_bytes(image))
                used_images[image] = path
            lines.append('map_Kd %s' % os.path.basename(used_images[image]))
    for key, value in (mat.get('extras') or {}).items():
        if key.startswith('jo_'):
            lines.append('%s %s' % (key, ' '.join(map(str, value)) if isinstance(value, list) else value))
    return lines


def write_obj(im, tmp):
    """The model as an OBJ file, its MTL file and its textures, and the skeleton for jo_model.py (see its documentation)"""
    g = im.gltf
    # (the values of the OBJ file: the points of the JOM file are found by their place, see skin_chunk())
    im.points = [tuple(float('%.6f' % v) for v in p) for p in im.points]
    used_images = {}
    mat_names = []
    names = set()
    with open(os.path.join(tmp, 'model.mtl'), 'w') as f:
        for k, m in enumerate(im.materials):
            n = safe_name(m.get('name'), names, 'material%d' % k)
            mat_names.append(n)
            f.write('newmtl %s\n%s\n' % (n, '\n'.join(material_lines(g, m, k, tmp, used_images))))
    quads = []
    for corners, m, node in triangles_to_quads(im.triangles, im.points):
        votes = {}
        for i in corners:
            for j, w in im.weights[i][:1]:
                votes[j] = votes.get(j, 0) + 1
        quads.append((corners, m, max(votes, key=lambda j: (votes[j], -im.bones.index(j))) if votes else None))
    group_of_bone = {k: im.bone_names[b] for b, k in enumerate(im.bones)}
    # The points split by the texture coordinates (the glTF file has a point per corner of a texture) are one point again:
    # the same place, weights and color
    same = {}
    unique = []
    merged = []
    for i, p in enumerate(im.points):
        key = (p, tuple((j, round(w, 4)) for j, w in im.weights[i]), im.colors[i])
        if key not in same:
            same[key] = len(unique)
            unique.append(i)
        merged.append(same[key])
    # (the points of each bone together after its "g" line, then the polygons of each bone together)
    order = sorted(range(len(unique)), key=lambda u: im.bones.index(im.weights[unique[u]][0][0])
                   if im.weights[unique[u]] and im.weights[unique[u]][0][0] in group_of_bone else -1)
    new = {u: n for n, u in enumerate(order)}
    uv_index = {}
    uv_list = []
    for corners, m, owner in quads:
        for i in corners:
            u = im.uvs[i] or (0.0, 0.0)
            if u not in uv_index:
                uv_index[u] = len(uv_list)
                uv_list.append(u)
    with open(os.path.join(tmp, 'model.obj'), 'w') as f:
        f.write('mtllib model.mtl\n')
        current = None
        for u in order:
            i = unique[u]
            owner = im.weights[i][0][0] if im.weights[i] and im.weights[i][0][0] in group_of_bone else None
            if im.bones and owner != current:
                f.write('g %s\n' % group_of_bone.get(owner, 'static'))
                current = owner
            c = im.colors[i]
            f.write('v %.6f %.6f %.6f%s\n' % (im.points[i] + ((' %.5f %.5f %.5f' % c) if c is not None else '',)))
        for u in uv_list:
            f.write('vt %.6f %.6f\n' % u)
        quads.sort(key=lambda q: (im.bones.index(q[2]) if q[2] in group_of_bone else -1))
        current = None
        material = None
        for corners, m, owner in quads:
            if im.bones and owner != current:
                f.write('g %s\n' % group_of_bone.get(owner, 'static'))
                current = owner
            if m != material:
                f.write('usemtl %s\n' % (mat_names[m] if m is not None else 'default'))
                material = m
            f.write('f %s\n' % ' '.join('%d/%d' % (new[merged[i]] + 1, uv_index[im.uvs[i] or (0.0, 0.0)] + 1)
                                        for i in corners))
    skeleton = None
    if im.bones:
        skeleton = os.path.join(tmp, 'skeleton.json')
        bones = []
        owners = {w[0][0] for w in im.weights if w}
        for b, k in enumerate(im.bones):
            p = im.bone_parent[b]
            bones.append({'name': im.bone_names[b], 'parent': None if p is None else im.bone_names[p],
                          'pivot': list(im.pivots[b]), 'group': im.bone_names[b] if k in owners else None})
        json.dump({'bones': bones, 'animations': im.animations, 'skin': False}, open(skeleton, 'w'))
    return os.path.join(tmp, 'model.obj'), skeleton


def skin_chunk(im, jom, scale, s_yz):
    """The "SKIN" chunk of the JOM file written: the points of the file (merged by jo_model.py) found by their place and
    their bone, the weight of their second bone"""
    m = jo_model.read_jom(jom)
    c = m['chunks']['BONE']
    groups = [struct.unpack('>H', c[4 + k * 32 + 16:4 + k * 32 + 18])[0] for k in range(struct.unpack('>I', c[:4])[0])]
    owner = {}
    for b, g in enumerate(groups):
        if g != 0xFFFF:
            _, first, count, _, _ = m['groups'][g]
            for i in range(first, first + count):
                owner[i] = b
    bone_index = {k: b for b, k in enumerate(im.bones)}
    found = {}
    for i, p in enumerate(im.points):
        ws = im.weights[i]
        if len(ws) < 2 or ws[0][0] not in bone_index:
            continue
        w1, (j2, w2) = ws[0][1], ws[1]
        weight = w2 / (w1 + w2)
        if weight < WEIGHT_MIN or j2 not in bone_index:
            continue
        key = (jo_model.fixed(p[0] * scale), jo_model.fixed(p[1] * scale * s_yz), jo_model.fixed(p[2] * scale * s_yz),
               bone_index[ws[0][0]])
        found.setdefault(key, []).append((bone_index[j2], weight))
    data = bytearray()
    count = 0
    for i, p in enumerate(m['points']):
        if i not in owner:
            continue
        hits = found.get(tuple(p) + (owner[i],))
        if not hits:
            continue
        other = max({o for o, _ in hits}, key=lambda o: sum(w for oo, w in hits if oo == o))
        weight = sum(w for o, w in hits if o == other) / len(hits)
        data += struct.pack('>HBBHH', i, owner[i], other, int(round(weight * jo_model.SKIN_ONE)), 0)
        count += 1
    return (jo_model.chunk('SKIN', struct.pack('>I', count) + data) if count else None), count


def replace_chunk(path, tag, new):
    """Rewrite a JOM file with a chunk before its end (a former one with the same tag removed)"""
    data = open(path, 'rb').read()
    out = bytearray(data[:24])
    p = 24
    while p + 8 <= len(data):
        t = data[p:p + 4]
        size = struct.unpack('>I', data[p + 4:p + 8])[0]
        if t == b'END ':
            break
        if t != tag.encode('ascii'):
            out += data[p:p + 8 + size]
        p += 8 + size
    if new:
        out += new
    out += jo_model.chunk('END ', b'')
    with open(path, 'wb') as f:
        f.write(out)
    return len(out)


def pose_error(im, jom):
    """The largest distance (units of the glTF file) between the points of the engine (2 bones, angles of 16 bits) and the
    points of the glTF file (all their bones), at the keys of the animations"""
    m = jo_model.read_jom(jom)
    worst = 0.0
    if not im.animations:
        return worst
    rest = im.scene.world()
    rest_inverse = {k: mat_inverse(rest[k]) for k in im.bones}
    bone_index = {k: b for b, k in enumerate(im.bones)}
    angle_step = 360.0 / 65536
    for a, ga in zip(im.animations, im.gltf.json.get('animations', [])):
        times, _ = animation_times(im.gltf, ga, a['key_time'])
        for key, t in zip(a['keys'], times):
            rots = []
            places = []
            for b in range(len(im.bones)):
                local = rot_xyz([round(v / angle_step) * angle_step for v in key[im.bone_names[b]]])
                p = im.bone_parent[b]
                rots.append(local if p is None else mul3(rots[p], local))
                if p is None:
                    places.append(tuple(v + r for v, r in zip(im.pivots[b], key['root'])))
                else:
                    places.append(tuple(v + w for v, w in zip(places[p], apply3(rots[p], jo_model.sub(im.pivots[b], im.pivots[p])))))
            trs = [list(map(list, v)) for v in im.scene.rest]
            targets = {}
            for c in ga['channels']:
                node = c['target'].get('node')
                if node is not None and c['target']['path'] in ('translation', 'rotation', 'scale'):
                    targets.setdefault(node, {})[c['target']['path']] = ga['samplers'][c['sampler']]
            for node, paths in targets.items():
                for path, sampler in paths.items():
                    trs[node][{'translation': 0, 'rotation': 1, 'scale': 2}[path]] = channel_value(im.gltf, sampler, t)[0]
            world = im.scene.world(trs)
            deform = {k: mat_mul(world[k], rest_inverse[k]) for k in im.bones}
            for i, p in enumerate(im.points):
                ws = im.weights[i]
                if not ws or ws[0][0] not in bone_index:
                    continue
                exact = [0.0, 0.0, 0.0]
                for j, w in ws:
                    if j in deform:
                        q = mat_point(deform[j], p)
                        exact = [x + w * y for x, y in zip(exact, q)]
                two = ws[:2]
                total = sum(w for _, w in two)
                engine = [0.0, 0.0, 0.0]
                for j, w in two:
                    b = bone_index.get(j)
                    if b is None:
                        continue
                    q = tuple(v + r for v, r in zip(places[b], apply3(rots[b], jo_model.sub(p, im.pivots[b]))))
                    engine = [x + w / total * y for x, y in zip(engine, q)]
                worst = max(worst, jo_model.length(jo_model.sub(engine, exact)))
    return worst


def convert(path, out_path=None, scale=1.0, key_time=KEY_TIME, quiet=False, prepare=None, **options):
    """Convert a glTF file to a JOM file (options: the ones of jo_model.convert()). prepare: a function called with the OBJ file
    of the model and whether it has a skeleton, returns the OBJ file to convert (see jo_prepare.py). Returns its statistics"""
    warnings = []
    if options.pop('skeleton', None) or options.pop('morph', None):
        raise GltfError('%s: the skeleton and the animations are in the glTF file (no --skeleton, no --morph)' % path)
    im = read_scene(path, key_time, warnings)
    if out_path is None:
        out_path = os.path.splitext(path)[0] + '.JOM'
    if options.get('texture_dir') is None:
        options['texture_dir'] = os.path.dirname(os.path.abspath(out_path))
    with tempfile.TemporaryDirectory() as tmp:
        obj, skeleton = write_obj(im, tmp)
        if prepare is not None:
            obj = prepare(obj, bool(im.bones))
        stats = jo_model.convert(obj, out_path, scale=scale, skeleton=skeleton, quiet=True, **options)
        stats['warnings'] = [w.replace(os.path.join(tmp, ''), '') for w in stats['warnings']]
    s_yz = -1.0
    skin, count = skin_chunk(im, out_path, scale, s_yz) if im.bones else (None, 0)
    size = replace_chunk(out_path, 'SKIN', skin) if skin else stats['bytes']
    error = pose_error(im, out_path) if im.bones else 0.0
    ys = [p[1] for p in im.points]
    if error > POSE_ERROR_WARNING * ((max(ys) - min(ys)) or 1.0):
        warnings.append('the points of the engine are up to %.3f away from the ones of the glTF file' % error)
    stats.update({'skin': count, 'bytes': size, 'pose_error': error * scale, 'triangles_in': len(im.triangles)})
    stats['warnings'] = warnings + stats['warnings']
    if not quiet:
        print('%s: %d points, %d polygons (%d triangles of the glTF file), %d materials, %d textures, %d bones, %d animations '
              '(%s), %d points follow 2 bones, %d bytes' % (os.path.basename(out_path), stats['points'], stats['polygons'],
                                                         len(im.triangles), stats['materials'], len(stats['textures']),
                                                         len(im.bones), len(im.animations),
                                                         ', '.join('%s: %d keys%s' % (a['name'], len(a['keys']),
                                                                                      ' loop' if a['loop'] else '')
                                                                   for a in im.animations) or 'none',
                                                         count, size))
        if im.animations:
            print('  the points of the engine against the glTF file in the keys: %.2f units at most' % stats['pose_error'])
        for w in stats['warnings']:
            print('  warning: ' + w)
    return stats
