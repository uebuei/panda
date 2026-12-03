# Converte i GLB del gioco web in un formato leggero per raylib (.vm):
# triangoli non indicizzati, colore per vertice con luce "cotta" (niente shader, niente texture),
# geometria ridotta per girare su Raspberry Pi 3 / Fire Stick.
# Sotto-mesh 0 = colori fissi, 1 = carrozzeria ricolorabile (tinta a runtime).
import json, struct, sys, io, math
import numpy as np
from PIL import Image
import fast_simplification
from scipy.spatial import cKDTree

CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}
NORM = {5120: 127., 5121: 255., 5122: 32767., 5123: 65535.}

def load_glb(path):
    b = open(path, 'rb').read()
    jl = struct.unpack('<I', b[12:16])[0]
    g = json.loads(b[20:20 + jl])
    off = 20 + jl
    bl = struct.unpack('<I', b[off:off + 4])[0]
    bin_ = b[off + 8:off + 8 + bl]
    return g, bin_

def acc(g, bin_, i):
    a = g['accessors'][i]; bv = g['bufferViews'][a['bufferView']]
    dt = CT[a['componentType']]; n = NC[a['type']]; cnt = a['count']
    start = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
    item = np.dtype(dt).itemsize * n
    stride = bv.get('byteStride', item)
    raw = np.frombuffer(bin_, dtype=np.uint8, count=stride * (cnt - 1) + item, offset=start)
    rows = np.lib.stride_tricks.as_strided(raw, shape=(cnt, item), strides=(stride, 1)).copy()
    arr = rows.view(dt).reshape(cnt, n).astype(np.float64)
    if a.get('normalized') and a['componentType'] in NORM: arr = np.maximum(arr / NORM[a['componentType']], -1)
    return arr

def node_mat(nd):
    if 'matrix' in nd: return np.array(nd['matrix'], dtype=np.float64).reshape(4, 4).T
    T = np.eye(4); R = np.eye(4); S = np.eye(4)
    if 'translation' in nd: T[:3, 3] = nd['translation']
    if 'rotation' in nd:
        x, y, z, w = nd['rotation']
        R[:3, :3] = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    if 'scale' in nd: S[0, 0], S[1, 1], S[2, 2] = nd['scale']
    return T @ R @ S

def rot(ax, a):
    c, s = math.cos(a), math.sin(a); M = np.eye(3)
    if ax == 'x': M[1:, 1:] = [[c, -s], [s, c]]
    if ax == 'y': M[0, 0], M[0, 2], M[2, 0], M[2, 2] = c, s, -s, c
    if ax == 'z': M[:2, :2] = [[c, -s], [s, c]]
    return M

def convert(path, out, yaw=0, fz=0, fy=0, world_box=False, target=3500, paint_mat=None, glass=None, glass_col=(0x9e, 0xc4, 0xd8), recolor=None, post_z=0):
    g, bin_ = load_glb(path)
    imgs = []
    for im in g.get('images', []):
        bv = g['bufferViews'][im['bufferView']]
        data = bin_[bv.get('byteOffset', 0):bv.get('byteOffset', 0) + bv['byteLength']]
        imgs.append(np.asarray(Image.open(io.BytesIO(data)).convert('RGBA')).astype(np.float64) / 255)
    mats = g.get('materials', [])
    # raccoglie le primitive (stessa logica del loader web: un solo nodo mesh -> nessuna trasformazione di nodo)
    prims = []
    roots = g['scenes'][g.get('scene', 0)]['nodes'] if g.get('scenes') else [0]
    mesh_nodes = []
    def walk(i, M):
        nd = g['nodes'][i]; M2 = M @ node_mat(nd)
        if 'mesh' in nd: mesh_nodes.append((nd['mesh'], M2))
        for c in nd.get('children', []): walk(c, M2)
    for r in roots: walk(r, np.eye(4))
    if len(mesh_nodes) <= 1: mesh_nodes = [(0, np.eye(4))]
    P, C, PAINT, MET = [], [], [], []
    for mi, M in mesh_nodes:
        for pr in g['meshes'][mi]['primitives']:
            pos = acc(g, bin_, pr['attributes']['POSITION'])
            pos = (np.c_[pos, np.ones(len(pos))] @ M.T)[:, :3]
            idx = acc(g, bin_, pr['indices']).astype(np.int64).ravel() if 'indices' in pr else np.arange(len(pos))
            tri = idx.reshape(-1, 3)
            mat = mats[pr['material']] if 'material' in pr else {}
            mname = mat.get('name', '')
            pbr = mat.get('pbrMetallicRoughness', {})
            base = np.array(pbr.get('baseColorFactor', [1, 1, 1, 1]))
            tex = pbr.get('baseColorTexture')
            fc = np.tile(base[:3], (len(tri), 1))
            metal = pbr.get('metallicFactor', 1.0)   # come il loader web: senza valore = metallo (scuro senza riflessi)
            if tex is not None and 'TEXCOORD_0' in pr['attributes']:
                uv = acc(g, bin_, pr['attributes']['TEXCOORD_0'])
                kt = tex.get('extensions', {}).get('KHR_texture_transform')
                if kt:
                    sc = kt.get('scale', [1, 1]); of = kt.get('offset', [0, 0])
                    uv = uv * sc + of
                img = imgs[g['textures'][tex['index']]['source']]
                H, W = img.shape[:2]
                # colore medio del triangolo: 4 campioni (vertici + baricentro)
                acc_c = np.zeros((len(tri), 3)); wsum = 0
                for w, k in (([1, 0, 0], 1), ([0, 1, 0], 1), ([0, 0, 1], 1), ([1 / 3, 1 / 3, 1 / 3], 3), ([.5, .25, .25], 1), ([.25, .5, .25], 1), ([.25, .25, .5], 1)):
                    u = uv[tri[:, 0]] * w[0] + uv[tri[:, 1]] * w[1] + uv[tri[:, 2]] * w[2]
                    px = (np.mod(u[:, 0], 1) * (W - 1)).astype(int); py = (np.mod(u[:, 1], 1) * (H - 1)).astype(int)
                    c = img[py, px, :3]; c = np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)
                    acc_c += c * k; wsum += k
                fc = fc * acc_c / wsum
            if glass and mname == glass: fc[:] = np.array(glass_col) / 255; metal = 0
            if recolor and mname in recolor: fc[:] = np.array(recolor[mname]) / 255
            fc = fc * (1 - metal) + .04 * metal   # i metalli senza mappa d'ambiente restano quasi neri, come nel web
            P.append(pos[tri]); C.append(fc); PAINT.append(np.full(len(tri), 1 if mname == paint_mat else 0))
    P = np.concatenate(P); C = np.concatenate(C); PAINT = np.concatenate(PAINT)
    # centra e normalizza (lato maggiore = 1), poi le rotazioni del gioco web
    allp = P.reshape(-1, 3)
    mn, mx = allp.min(0), allp.max(0)
    ctr = (mn + mx) / 2; md = (mx - mn).max()
    allp = (allp - ctr) / md
    R = rot('z', post_z) @ rot('y', yaw) @ (rot('y', fy) @ rot('z', fz))   # Euler XYZ di three.js: prima z poi y; yaw esterno
    allp = allp @ R.T
    P = allp.reshape(-1, 3, 3)
    ntri = len(P)
    # saldatura dei vertici e semplificazione
    flat = P.reshape(-1, 3)
    key = np.round(flat / 1e-4).astype(np.int64)
    uq, inv = np.unique(key, axis=0, return_inverse=True)
    verts = np.zeros((len(uq), 3)); verts[inv.ravel()] = flat
    faces = inv.reshape(-1, 3)
    good = (faces[:, 0] != faces[:, 1]) & (faces[:, 1] != faces[:, 2]) & (faces[:, 0] != faces[:, 2])
    cent_o = P.mean(1)
    if ntri > target:
        v2, f2 = fast_simplification.simplify(verts.astype(np.float32), faces[good].astype(np.int32), target_reduction=1 - target / good.sum())
    else:
        v2, f2 = verts, faces[good]
    v2 = np.asarray(v2, dtype=np.float64); f2 = np.asarray(f2)
    tri2 = v2[f2]
    cent2 = tri2.mean(1)
    tree = cKDTree(cent_o)
    _, near = tree.query(cent2, k=3)
    col2 = C[near].mean(1)
    paint2 = (PAINT[near].mean(1) > .5).astype(int)
    # normali: di faccia e lisciate (angolo < 50°)
    fn = np.cross(tri2[:, 1] - tri2[:, 0], tri2[:, 2] - tri2[:, 0])
    fl = np.linalg.norm(fn, axis=1, keepdims=True); fn = fn / np.maximum(fl, 1e-12)
    vn = np.zeros_like(v2)
    for k in range(3): np.add.at(vn, f2[:, k], fn * fl)
    vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-12)
    cn = vn[f2]                                     # normali agli angoli
    dot = (cn * fn[:, None, :]).sum(2)
    cn = np.where(dot[..., None] > math.cos(math.radians(50)), cn, fn[:, None, :])
    # luci della scena web (emisfero + principale + controluce azzurra), cotte nel colore
    def L(n):
        key_d = np.array([3, 5, 4.]); key_d /= np.linalg.norm(key_d)
        rim_d = np.array([-4, 2, -3.]); rim_d /= np.linalg.norm(rim_d)
        t = n[:, 1:2] * .5 + .5
        hemi = (0x20 / 255 * (1 - t) + 1 * t) * 1.1
        k = np.maximum(0, n @ key_d)[:, None] * 1.0
        r = np.maximum(0, n @ rim_d)[:, None] * .6 * np.array([0x88 / 255, 0xcc / 255, 1.])[None]
        return hemi + k + r
    out_sub = []
    for kind in (0, 1):
        sel = paint2 == kind
        if not sel.any(): continue
        pos = tri2[sel].reshape(-1, 3).astype(np.float32)
        lit = np.stack([L(cn[sel][:, i, :]) for i in range(3)], 1)   # (n,3,3)
        # carrozzeria ricolorabile: si salva la luce / 2 (0..2), il gioco la moltiplica per la tinta
        cc = np.clip(lit * col2[sel][:, None, :], 0, 1) if kind == 0 else np.clip(lit / 2, 0, 1)
        rgba = np.concatenate([cc, np.ones(cc.shape[:2] + (1,))], 2).reshape(-1, 4)
        out_sub.append((kind, pos, (rgba * 255 + .5).astype(np.uint8)))
    with open(out, 'wb') as f:
        f.write(b'SDVM'); f.write(struct.pack('<I', len(out_sub)))
        for kind, pos, col in out_sub:
            f.write(struct.pack('<II', kind, len(pos))); f.write(pos.tobytes()); f.write(col.tobytes())
    ext = tri2.reshape(-1, 3)
    print(out, 'tri', ntri, '->', len(tri2), 'paint', int(paint2.sum()), 'bbox', ext.min(0).round(2), ext.max(0).round(2))

if __name__ == '__main__':
    PI = math.pi
    import os
    A = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'assets') + '/'
    T = int(sys.argv[1]) if len(sys.argv) > 1 else 3500
    convert(A + 'panda.glb', A + 'panda.vm', yaw=0, fz=PI, fy=PI, target=T, paint_mat='Mat_0', post_z=PI)
    convert(A + 'sebeto.glb', A + 'sebeto.vm', target=T)
    convert(A + 'ape.glb', A + 'ape.vm', target=T, glass='Dispersion_Glass', recolor={'Black_Metal_Paint': (0x4f, 0x8a, 0x45), 'Rusty_metal': (0x4f, 0x8a, 0x45)})
    convert(A + 'matiz.glb', A + 'matiz.vm', fy=PI, world_box=True, target=T)
    convert(A + 'tuk.glb', A + 'tuk.vm', yaw=PI / 2, world_box=True, target=T)
    convert(A + 'rainbow.glb', A + 'rainbow.vm', target=2000)
