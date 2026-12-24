#!/usr/bin/env python3
"""Prepare any 3D model for the Saturn: a model of the Internet, a scan, an export not made for it.

    python3 jo_prepare.py MODEL.OBJ FOLDER [--polygons N]

writes FOLDER/model.obj, model.mtl and its textures, for jo_model.py (--keep-triangles --embed-textures). jo_tools.py does it by
itself.

The VDP1 draws the whole texture of a polygon on it, without texture coordinates: a model with one big picture unfolded on it
cannot be drawn as it is. Here each polygon gets its own small texture, cut from the picture:
- too many polygons: the model is simplified (the edges that change its shape the least are removed first)
- the triangles go by pairs into quads; the texture of a triangle left alone is drawn squashed, so that it is right on the screen
- a polygon of one color has no texture; the same textures are written once; 16 colors each
- the textures get the size they have on the screen, and all together they stay under TEXTURE_BYTES
- a light from above is written in the colors of the points: a model without texture has a shape on the screen
"""
import heapq
import math
import os
import sys

import numpy as np

import jo_gltf
import jo_model

# The most polygons and bytes of textures: a model like this leaves room for a game around it
POLYGONS = 700
# A model with a skeleton is not simplified: over this it is too slow and has too many points
ANIMATED_POLYGONS = 1400
TEXTURE_BYTES = 160 * 1024
# A pair of triangles makes about this many polygons less than its triangles
TRIANGLES_PER_POLYGON = 1.7
# More triangles than this: the points close to each other are merged first (fast), then the edges are removed one at a time
SIMPLIFY_MOST = 12000
# Sizes of a texture. A palette of 16 colors: 32 bytes
WIDTH_STEP, SIDE_LEAST, SIDE_MOST, PALETTE_BYTES = 8, 4, 64, 32
# Pixels of the screen for the radius of the model, seen whole, and a little more for when it comes closer
RADIUS_PIXELS, CLOSER = 100, 1.5
# A polygon whose colors are this close to each other (0 to 255) has one color
FLAT_COLORS = 5
# The light: its direction, what it gives, what is left in the shadow. (1: the color of the texture)
LIGHT, LIT, SHADOW = (.35, .8, .48), .65, .35
# The color of a point that does not change the texture (16 of 31, the gouraud of the VDP1)
UNCHANGED = 16 / 31
# 2 faces with more than this angle between them (its cosine) have an edge: not the same light
CREASE = .5
# The weight of the edges of the holes when a model is simplified: they stay where they are
BORDER_WEIGHT = 50.
# A model is ready when the corners of its faces are the corners of their textures, this close
CORNER = .02
# Its textures: the widest one the VDP1 draws, and all their pixels together
READY_WIDTH_MOST, READY_PIXELS_MOST = 504, 128 * 1024


class TooDetailed(jo_model.ModelError):
    """A model with a skeleton that has too many polygons"""


def find_texture(mtl_folder, words):
    """The picture of a map_Kd line, looked for where it often is: its path is the one of the computer of its author"""
    text = ' '.join(words)
    names = [text, words[-1]] if words else []
    for name in names:
        name = name.replace('\\', '/')
        for path in (name, os.path.join(mtl_folder, name)):
            if os.path.isfile(path):
                return path
    wanted = os.path.basename((names or [''])[-1].replace('\\', '/')).lower()
    full = os.path.basename((names or [''])[0].replace('\\', '/')).lower()
    for folder in (mtl_folder, os.path.join(mtl_folder, '..')):
        for where, folders, files in os.walk(folder):
            if os.path.relpath(where, folder).count(os.sep) > 1:
                folders[:] = []
            for name in files:
                if name.lower() in (wanted, full):
                    return os.path.join(where, name)
        if folder == mtl_folder and not wanted:
            break
    return None


def read(path):
    """An OBJ file: (points, colors, faces, materials, groups of the points, notes). materials: {name: (color, texture or None)}.
    ready: written for the engine (its MTL has jo_ options)"""
    warnings, notes, materials, own = [], [], {}, False
    points, colors, _, faces, _, point_groups = jo_model.read_obj(path, warnings)
    if not points or not faces:
        raise jo_model.ModelError('%s: no points or no faces' % path)
    folder = os.path.dirname(os.path.abspath(path))
    with open(path, encoding='utf-8', errors='replace') as f:
        libraries = [l.split(None, 1)[1].strip() for l in f if l.lower().startswith('mtllib ') and len(l.split()) > 1]
    beside = os.path.splitext(os.path.abspath(path))[0] + '.mtl'
    for library in libraries or [beside]:
        name = library.replace('\\', '/')
        found = next((p for p in (os.path.join(folder, name), os.path.join(folder, os.path.basename(name)), beside) if os.path.isfile(p)), None)
        if found is None:
            if libraries:
                notes.append('%s is missing: it has the colors and the names of the textures. Put it next to the model' % os.path.basename(name))
            continue
        current = None
        with open(found, encoding='utf-8', errors='replace') as f:
            for line in f:
                words = line.split('#', 1)[0].split()
                if not words:
                    continue
                key = words[0].lower()
                own = own or key.startswith('jo_')
                if key == 'newmtl':
                    current = ' '.join(words[1:])
                    materials[current] = [(1., 1., 1.), None]
                elif current is not None and key == 'kd':
                    try:
                        materials[current][0] = tuple(min(max(float(v), 0.), 1.) for v in words[1:4])
                    except ValueError:
                        pass
                elif current is not None and key == 'map_kd':
                    texture = find_texture(os.path.dirname(found), words[1:])
                    if texture is None:
                        notes.append('The texture %s is missing: put it next to the model' % os.path.basename(' '.join(words[1:]).replace('\\', '/')))
                    materials[current][1] = texture
    return points, colors, faces, materials, point_groups, sorted(set(notes)), own


def picture_size(path):
    from PIL import Image
    with Image.open(path) as image:
        return image.size


def is_ready(faces, materials):
    """Each face shows its whole texture, and the textures are small: the model can be converted as it is"""
    for _, _, material, _, uv in faces:
        texture = materials.get(material, (None, None))[1]
        if texture is None:
            continue
        if uv is None or len(uv) != 4 or any(abs(v - round(v)) > CORNER for c in uv for v in c):
            return False
        if len({(round(a), round(b)) for a, b in uv}) != 4:
            return False
    sizes = [picture_size(p) for p in {m[1] for m in materials.values() if m[1]}]
    return bool(sizes) and all(w <= READY_WIDTH_MOST for w, h in sizes) and sum(w * h for w, h in sizes) <= READY_PIXELS_MOST


# ---- A model with less polygons -------------------------------------------------------------------------------------

def merged(points, triangles):
    """The points at the same place are one point"""
    size = max(float(np.ptp(points, 0).max()), 1e-9)
    _, first, index = np.unique(np.round(points / size * 1e5).astype(np.int64), axis=0, return_index=True, return_inverse=True)
    triangles = index.reshape(-1)[triangles]
    keep = (triangles[:, 0] != triangles[:, 1]) & (triangles[:, 1] != triangles[:, 2]) & (triangles[:, 2] != triangles[:, 0])
    return points[first], triangles[keep], keep


def clustered(points, triangles, most):
    """The points of each cell of a grid merged, the grid fine enough to keep about most triangles"""
    low, size = points.min(0), max(float(np.ptp(points, 0).max()), 1e-9)
    out = points, triangles
    for cells in (400, 300, 220, 160, 120, 90, 70, 50, 35, 25):
        cell = np.floor((points - low) / size * cells).astype(np.int64)
        _, index, count = np.unique(cell, axis=0, return_inverse=True, return_counts=True)
        index = index.reshape(-1)
        center = np.stack([np.bincount(index, points[:, k]) for k in range(3)], 1) / count[:, None]
        t = index[triangles]
        t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 2] != t[:, 0])]
        _, first = np.unique(np.sort(t, 1), axis=0, return_index=True)
        out = center, t[np.sort(first)]
        if len(out[1]) <= most:
            break
    return out


def simplified(points, triangles, most):
    """At most most triangles: the edge whose removal moves the surface the least (the sum of the squares of the distances to
    the planes of the triangles) is removed, again and again"""
    if len(triangles) > SIMPLIFY_MOST:
        points, triangles = clustered(points, triangles, SIMPLIFY_MOST)
    P = [tuple(map(float, p)) for p in points]
    T = [list(map(int, t)) for t in triangles]
    p = np.array(P)
    n = np.cross(p[triangles[:, 1]] - p[triangles[:, 0]], p[triangles[:, 2]] - p[triangles[:, 0]])
    area = np.linalg.norm(n, axis=1, keepdims=True)
    n = n / np.maximum(area, 1e-30)
    plane = np.concatenate((n, -(n * p[triangles[:, 0]]).sum(1, keepdims=True)), 1)
    q = plane[:, :, None] * plane[:, None, :] * area[:, None]
    Q = np.zeros((len(P), 4, 4))
    for k in range(3):
        np.add.at(Q, triangles[:, k], q)
    edges = {}
    for i, t in enumerate(T):
        for k in range(3):
            edges.setdefault((min(t[k], t[k - 1]), max(t[k], t[k - 1])), []).append(i)
    for (a, b), users in edges.items():
        if len(users) == 1:
            side = np.cross(p[b] - p[a], n[users[0]])
            side = side / max(np.linalg.norm(side), 1e-30)
            wall = np.append(side, -side @ p[a])
            w = np.outer(wall, wall) * BORDER_WEIGHT * float(((p[b] - p[a]) ** 2).sum())
            Q[a] += w
            Q[b] += w
    around = [set() for _ in P]
    for i, t in enumerate(T):
        for v in t:
            around[v].add(i)
    version = [0] * len(P)

    def best(a, b):
        m = Q[a] + Q[b]
        A, B = P[a], P[b]
        places = [A, B, tuple((u + v) / 2 for u, v in zip(A, B))]
        try:
            x = np.linalg.solve(m[:3, :3] + np.eye(3) * 1e-9 * np.trace(m[:3, :3]), -m[:3, 3])
            if math.dist(x, places[2]) < 2 * math.dist(A, B):
                places.append(tuple(map(float, x)))
        except np.linalg.LinAlgError:
            pass
        h = np.ones((len(places), 4))
        h[:, :3] = places
        cost = np.einsum('ij,jk,ik->i', h, m, h)
        k = int(cost.argmin())
        return float(cost[k]) + 1e-12 * math.dist(A, B), places[k]

    def normal(a, b, c):
        return jo_model.cross(jo_model.sub(b, a), jo_model.sub(c, a))

    heap = [(*best(a, b), a, b, 0, 0) for a, b in edges]
    heapq.heapify(heap)
    alive = len(T)
    while alive > most and heap:
        _, place, a, b, va, vb = heapq.heappop(heap)
        if version[a] != va or version[b] != vb:
            continue
        shared = around[a] & around[b]
        flips = False
        for v, i in [(a, i) for i in around[a] - shared] + [(b, i) for i in around[b] - shared]:
            old = normal(*(P[k] for k in T[i]))
            new = normal(*(place if k == v else P[k] for k in T[i]))
            if sum(x * y for x, y in zip(old, new)) < .2 * jo_model.length(old) * jo_model.length(new) or jo_model.length(new) == 0:
                flips = True
                break
        if flips:
            continue
        for i in shared:
            for v in T[i]:
                if v not in (a, b):
                    around[v].discard(i)
        alive -= len(shared)
        around[a] -= shared
        around[b] -= shared
        for i in around[b]:
            T[i] = [a if v == b else v for v in T[i]]
        around[a] |= around[b]
        around[b] = set()
        P[a] = place
        Q[a] += Q[b]
        version[a] += 1
        version[b] = -1
        for v in {v for i in around[a] for v in T[i]} - {a}:
            x, y = (a, v) if a < v else (v, a)
            heapq.heappush(heap, (*best(x, y), x, y, version[x], version[y]))
    keep = sorted(set().union(*around))
    return np.array(P), np.array([T[i] for i in keep])


# ---- The textures ---------------------------------------------------------------------------------------------------

class Picture:
    """A picture and its copies 2, 4, 8... times smaller (colors of 0 to 255, the last one is the alpha)"""

    def __init__(self, path):
        from PIL import Image
        with Image.open(path) as image:
            image = image.convert('RGBA')
        self.size = image.size
        self.levels = [np.asarray(image, np.float32)]
        while min(image.size) > 4:
            image = image.resize((max(image.width // 2, 1), max(image.height // 2, 1)), Image.BOX)
            self.levels.append(np.asarray(image, np.float32))

    def colors(self, uv, step):
        """The colors at uv (the picture repeats), step: how many pixels of the picture there are between 2 of them"""
        a = self.levels[min(max(int(math.log2(max(step, 1.))), 0), len(self.levels) - 1)]
        h, w = a.shape[:2]
        x, y = uv[:, 0] * w - .5, (1 - uv[:, 1]) * h - .5
        ix, iy = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
        fx, fy = (x - ix)[:, None], (y - iy)[:, None]
        at = lambda dx, dy: a[(iy + dy) % h, (ix + dx) % w]
        return (at(0, 0) * (1 - fx) + at(1, 0) * fx) * (1 - fy) + (at(0, 1) * (1 - fx) + at(1, 1) * fx) * fy


def nearest(points, corners, normals, normal):
    """The triangle nearest to each point, and its weights there. A triangle turned the other way is far"""
    a = corners[None, :, 0]
    u, v, d = corners[None, :, 1] - a, corners[None, :, 2] - a, points[:, None] - a
    uu, uv, vv = (u * u).sum(-1), (u * v).sum(-1), (v * v).sum(-1)
    du, dv = (d * u).sum(-1), (d * v).sum(-1)
    det = np.maximum(uu * vv - uv * uv, 1e-30)
    b, c = (vv * du - uv * dv) / det, (uu * dv - uv * du) / det
    w = np.maximum(np.stack((1 - b - c, b, c), -1), 0)
    w /= w.sum(-1, keepdims=True)
    away = ((w[..., None] * corners[None]).sum(2) - points[:, None])
    away = (away * away).sum(-1)
    away += (normals @ normal < 0)[None] * (away.max() + 1)
    k = away.argmin(1)
    return k, w[np.arange(len(points)), k]


def grid(quad, w, h):
    """The places of the texels of a texture on its polygon: A B C D, its corners from the top left, clockwise"""
    s, t = np.meshgrid((np.arange(w) + .5) / w, (np.arange(h) + .5) / h)
    s, t = s.reshape(-1, 1), t.reshape(-1, 1)
    a, b, c, d = quad
    return a * (1 - s) * (1 - t) + b * s * (1 - t) + c * s * t + d * (1 - s) * t


def lights(points, faces, colors, shared):
    """The light of the corners of each face, from the faces around the point. shared: one light for a point"""
    p = points
    n = np.array([np.cross(p[f[2]] - p[f[0]], p[f[-1]] - p[f[1]]) if len(f) == 4 else np.cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]) for f in faces])
    unit = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-30)
    around = {}
    for i, f in enumerate(faces):
        for v in f:
            around.setdefault(v, []).append(i)
    # (the colors of the points of a model made for the engine: its light is already in them)
    given = [max(c) for c in colors if c is not None]
    lit = bool(given) and max(given) <= UNCHANGED + .02
    direction = np.array(LIGHT) / np.linalg.norm(LIGHT)
    out = []
    for i, f in enumerate(faces):
        corner = []
        for v in f:
            near = [k for k in around[v] if shared or unit[k] @ unit[i] > CREASE] or [i]
            m = n[near].sum(0)
            level = UNCHANGED * (SHADOW + LIT * (.5 + .5 * float(m @ direction) / max(float(np.linalg.norm(m)), 1e-30)))
            corner.append(tuple(colors[v] or (UNCHANGED,) * 3) if lit else tuple(level * c for c in (colors[v] or (1., 1., 1.))))
        out.append(corner)
    return out


# ---- All together ---------------------------------------------------------------------------------------------------

def prepare(path, folder, polygons=POLYGONS, keep_shape=False):
    """Write the model of an OBJ file for jo_model.py in a folder. Returns (its path, how many textures, notes), its path is None
    when the model is ready as it is. keep_shape: its points stay (a model with a skeleton)"""
    from PIL import Image
    points, colors, faces, materials, point_groups, notes, own = read(path)
    if own or len(faces) <= polygons and is_ready(faces, materials):
        return None, 0, notes
    # The surface of the model: its triangles, their place in the pictures, their materials
    triangles, uvs, owners, groups = [], [], [], []
    for corners, _, material, group, uv in faces:
        for k in range(1, len(corners) - 1):
            triangles.append((corners[0], corners[k], corners[k + 1]))
            uvs.append((uv[0], uv[k], uv[k + 1]) if uv is not None else ((0., 0.),) * 3)
            owners.append(material)
            groups.append(group)
    points, triangles, uvs = np.array(points, float), np.array(triangles), np.array(uvs)
    count = len(triangles)
    if keep_shape:
        shape, kept = points, np.ones(count, bool)
    else:
        first = {tuple(p): c for p, c in zip(points.tolist(), colors)}
        shape, triangles, kept = merged(points, triangles)
        colors = [first.get(tuple(p)) for p in shape.tolist()]
    uvs, owners, groups = uvs[kept], [o for o, k in zip(owners, kept) if k], [g for g, k in zip(groups, kept) if k]
    if not len(triangles):
        raise jo_model.ModelError('%s: its faces have no surface' % path)
    surface = shape[triangles]
    surface_normals = np.cross(surface[:, 1] - surface[:, 0], surface[:, 2] - surface[:, 0])
    pairs = paired(shape, triangles, owners, groups)
    simple = len(pairs) > polygons and not keep_shape
    if simple:
        most = int(polygons * TRIANGLES_PER_POLYGON)
        for _ in range(4):
            less, small = simplified(shape, triangles, most)
            pairs = paired(less, small, [None] * len(small), [None] * len(small))
            if len(pairs) <= polygons:
                break
            most = int(most * polygons / len(pairs) * .97)
        shape, colors = less, [None] * len(less)
        notes.append('The model had %d triangles: simplified to %d polygons (jo_prepare.py --polygons)' % (count, len(pairs)))
    elif len(pairs) > polygons:
        if len(pairs) > ANIMATED_POLYGONS:
            raise TooDetailed('%d polygons with a skeleton, %d at most' % (len(pairs), ANIMATED_POLYGONS))
        notes.append('The model has %d polygons: that is a lot for the Saturn' % len(pairs))
    pictures = {m: Picture(v[1]) if v[1] else None for m, v in materials.items() if m in set(owners)}
    center = (shape.min(0) + shape.max(0)) / 2
    radius = max(float(np.linalg.norm(shape - center, axis=1).max()), 1e-9)
    middle = surface.mean(1)
    reach = np.linalg.norm(surface - middle[:, None], axis=2).max(1)
    names = sorted({str(o) for o in owners})
    owner = np.array([names.index(str(o)) for o in owners])
    by_name = {names.index(str(o)): (materials.get(o, ((1., 1., 1.), None))[0], pictures.get(o)) for o in owners}
    # For each polygon: its corners (A B C D), the triangles its colors come from, the size of its texture on the screen
    jobs = []
    for corners, own_triangles, _ in pairs:
        quad = shape[corners if len(corners) == 4 else corners + [corners[2]]]
        normal = np.cross(quad[2] - quad[0], quad[3] - quad[1]) if len(corners) == 4 else np.cross(quad[1] - quad[0], quad[2] - quad[0])
        # (counterclockwise in the file: A D C B)
        quad = quad[[0, 3, 2, 1]] if len(corners) == 4 else quad[[1, 0, 2, 2]]
        if simple:
            c = quad.mean(0)
            r = np.linalg.norm(quad - c, axis=1).max()
            away = np.linalg.norm(middle - c, axis=1) - reach
            own_triangles = np.flatnonzero(away <= max(r * 1.2, float(np.sort(away)[min(8, len(away) - 1)])))
        a, b, c, d = quad
        pixels = RADIUS_PIXELS * CLOSER / radius
        jobs.append((quad, np.asarray(own_triangles), normal, max(np.linalg.norm(b - a), np.linalg.norm(c - d)) * pixels,
                     max(np.linalg.norm(d - a), np.linalg.norm(c - b)) * pixels))
    has_picture = lambda t: any(by_name[o][1] is not None for o in np.unique(owner[t]))
    side = lambda v, k, step: int(min(max(math.ceil(v * k / step) * step, max(step, SIDE_LEAST)), SIDE_MOST))
    k = 1.
    while sum(side(w, k, WIDTH_STEP) * side(h, k, 1) // 2 + PALETTE_BYTES for _, t, _, w, h in jobs if has_picture(t)) > TEXTURE_BYTES and k > .05:
        k *= .93
    written, lines, material_of = {}, [], []
    for quad, own_triangles, normal, w, h in jobs:
        textured = has_picture(own_triangles)
        w, h = (side(w, k, WIDTH_STEP), side(h, k, 1)) if textured or len(np.unique(owner[own_triangles])) > 1 else (WIDTH_STEP, SIDE_LEAST)
        places = grid(quad, w, h)
        near, weights = nearest(places, surface[own_triangles], surface_normals[own_triangles], normal)
        near = own_triangles[near]
        texels = np.zeros((w * h, 4), np.float32)
        for o in np.unique(owner[near]):
            here = owner[near] == o
            color, picture = by_name[o]
            if picture is None:
                texels[here] = [v * 255 for v in color] + [255]
                continue
            uv = (weights[here][..., None] * uvs[near[here]]).sum(1)
            t = np.unique(near[here])
            a, b = uvs[t, 1] - uvs[t, 0], uvs[t, 2] - uvs[t, 0]
            in_picture = np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum() * picture.size[0] * picture.size[1]
            on_model = np.linalg.norm(surface_normals[t], axis=1).sum()
            of_quad = max(float(np.linalg.norm(np.cross(quad[1] - quad[0], quad[3] - quad[0])) + np.linalg.norm(np.cross(quad[1] - quad[2], quad[3] - quad[2]))), 1e-30)
            texels[here] = picture.colors(uv, math.sqrt(in_picture / max(on_model, 1e-30) * of_quad / (w * h)))
        solid = texels[:, 3] >= 128
        if solid.all() and np.ptp(texels[:, :3], 0).max() <= FLAT_COLORS:
            key = tuple(int(round(v / 8)) for v in texels[:, :3].mean(0))
            text = 'Kd %.4f %.4f %.4f\n' % tuple(min(v * 8 / 255, 1.) for v in key)
        else:
            image = np.clip(np.round(texels), 0, 255).astype(np.uint8)
            image[:, 3] = np.where(solid, 255, 0)
            key = (w, h, image.tobytes())
            if key not in written:
                Image.fromarray(image.reshape(h, w, 4), 'RGBA').save(os.path.join(folder, 't%d.png' % len(written)))
            text = 'Kd 1 1 1\nmap_Kd t%d.png\njo_lut 1\n' % len(written)
        if key not in written:
            written[key] = 'm%d' % len(written)
            lines.append('newmtl %s\n%s' % (written[key], text))
        material_of.append(written[key])
    with open(os.path.join(folder, 'model.mtl'), 'w') as f:
        f.write(''.join(lines))
    level = lights(shape, [c for c, _, _ in pairs], colors, keep_shape)
    write(os.path.join(folder, 'model.obj'), shape, pairs, material_of, level, point_groups if keep_shape else None)
    return os.path.join(folder, 'model.obj'), sum(len(key) == 3 and isinstance(key[2], bytes) for key in written), notes


def paired(points, triangles, owners, groups):
    """The polygons of a model: [(corners, their triangles, group)], quads as often as possible, never twisted"""
    places = [tuple(p) for p in points.tolist()]
    listed = [(tuple(map(int, t)), o, g) for t, o, g in zip(triangles, owners, groups)]
    index = {}
    for i, (t, _, _) in enumerate(listed):
        index.setdefault(frozenset(t), i)
    out = []
    for corners, _, group in jo_gltf.triangles_to_quads(listed, places):
        if len(corners) == 4:
            x, y, w, z = corners
            halves = [[x, y, z], [y, w, z]]
            if jo_model.quad_twist([places[v] for v in corners]) <= jo_model.MAX_TWIST * .9:
                out.append((corners, [index[frozenset(h)] for h in halves], group))
                continue
        else:
            halves = [corners]
        for half in halves:
            # (the shortest edge first: the texture is squashed on the point opposite to it)
            sides = [math.dist(places[half[k]], places[half[(k + 1) % 3]]) for k in range(3)]
            k = sides.index(min(sides))
            out.append((half[k:] + half[:k], [index[frozenset(half)]], group))
    return out


def write(path, points, pairs, materials, level, point_groups):
    """The OBJ file. The corners of a texture: see grid()"""
    corner_uv = {4: (1, 2, 3, 4), 3: (4, 1, 3)}
    with open(path, 'w') as f:
        f.write('mtllib model.mtl\nvt 0 1\nvt 0 0\nvt 1 0\nvt 1 1\n')
        number = {}
        if point_groups is not None:
            # (the points of each group stay together, in their order: one light for a point)
            light = {v: c for (corners, _, _), l in zip(pairs, level) for v, c in zip(corners, l)}
            current = None
            for v, (p, g) in enumerate(zip(points, point_groups)):
                if g != current:
                    f.write('g %s\n' % g)
                    current = g
                f.write('v %.6f %.6f %.6f %.4f %.4f %.4f\n' % (*p, *light.get(v, (1, 1, 1))))
        else:
            for (corners, _, _), l in zip(pairs, level):
                for v, c in zip(corners, l):
                    key = (v, tuple(round(x, 3) for x in c))
                    if key not in number:
                        number[key] = len(number) + 1
                        f.write('v %.6f %.6f %.6f %.4f %.4f %.4f\n' % (*points[v], *c))
        current = None
        for (corners, _, group), material, l in zip(pairs, materials, level):
            if point_groups is not None and group != current:
                f.write('g %s\n' % group)
                current = group
            index = [v + 1 for v in corners] if point_groups is not None else [number[v, tuple(round(x, 3) for x in c)] for v, c in zip(corners, l)]
            if len(index) == 3:
                # (turned by jo_model.py: the first and the second one become B and A)
                index = index[2:] + index[:2]
            f.write('usemtl %s\nf %s\n' % (material, ' '.join('%d/%d' % (i, t) for i, t in zip(index, corner_uv[len(corners)]))))


def main(argv):
    polygons = POLYGONS
    if '--polygons' in argv:
        i = argv.index('--polygons')
        polygons = int(argv[i + 1])
        argv = argv[:i] + argv[i + 2:]
    if len(argv) != 2:
        print(__doc__)
        return 1
    os.makedirs(argv[1], exist_ok=True)
    out, textures, notes = prepare(argv[0], argv[1], polygons)
    print('%s, %d textures' % (out, textures) if out else 'Nothing to do: convert it with jo_model.py')
    for note in notes:
        print('  ' + note)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
