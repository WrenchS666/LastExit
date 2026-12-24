"""
LAST EXIT - real movement for the zombies: reads clips of the CMU Graphics Lab Motion Capture Database (BVH conversion by
B. Hahne; free for any use, see Docs/ThirdPartyAssets.md) and writes them into the channels of rig.py, so that the feet are
planted by the same solver and everything after it (ground, export, game) stays as it is.
"""
import os

import numpy as np

from rig import DEFAULT, FPS, SLICES, SIDES, eul, rz, unit

DIR = os.environ.get("LE_MOCAP", "/home/claude/work/mocap")
MAP = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)      # y up, looks to +z -> z up, looks to -y; +x is the left in both


def _rot(axis, deg):
    a = np.radians(deg); c, s = np.cos(a), np.sin(a); z, o = np.zeros_like(a), np.ones_like(a)
    m = {"X": [[o, z, z], [z, c, -s], [z, s, c]], "Y": [[c, z, s], [z, o, z], [-s, z, c]], "Z": [[c, -s, z], [s, c, z], [z, z, o]]}[axis]
    return np.moveaxis(np.array(m), (0, 1), (-2, -1))


_cache = {}


def load(name):
    """-> dict joint -> (rotation from the T pose (n,3,3), position (n,3)) at 30 fps, our axes, units of the file."""
    if name in _cache: return _cache[name]
    tok = open(os.path.join(DIR, name + ".bvh")).read().split(); i = 0; J, stack, ch = [], [], []
    while tok[i] != "MOTION":
        t = tok[i]
        if t in ("ROOT", "JOINT"): J.append([tok[i + 1], stack[-1] if stack else -1, None, None]); i += 2; cur = len(J) - 1
        elif t == "End": J.append([None, stack[-1], None, []]); cur = len(J) - 1; i += 2
        elif t == "{": stack.append(cur); i += 1
        elif t == "}": stack.pop(); i += 1
        elif t == "OFFSET": J[cur][2] = np.array(tok[i + 1:i + 4], float); i += 4
        elif t == "CHANNELS": n = int(tok[i + 1]); J[cur][3] = tok[i + 2:i + 2 + n]; i += 2 + n
        else: i += 1
    n = int(tok[i + 2]); dt = float(tok[i + 5]); D = np.array(tok[i + 6:], float).reshape(n, -1)
    G, X, k = [], [], 0
    for nm, p, off, c in J:
        R = np.tile(np.eye(3), (n, 1, 1)); T = np.tile(off, (n, 1))
        for q in c:
            if q.endswith("position"): T[:, "XYZ".index(q[0])] = D[:, k] + (off["XYZ".index(q[0])] if p >= 0 else 0)
            else: R = R @ _rot(q[0], D[:, k])
            k += 1
        if p < 0: G.append(R); X.append(T)
        else: G.append(G[p] @ R); X.append(X[p] + np.einsum("nij,nj->ni", G[p], T))
    step = 1 / FPS / dt; at = np.arange(1, n - step, step); lo = np.floor(at).astype(int)      # frame 0 is the T pose
    out = {}
    for (nm, *_), g, x in zip(J, G, X):
        if nm: r = g @ g[0].T; out[nm] = (MAP @ r[lo] @ MAP.T, x[lo] @ MAP.T, MAP @ x[0])
    _cache[name] = out
    return out


def _angles(R):
    """Inverse of eul = rz(yaw) ry(roll) rx(pitch)."""
    return np.stack([np.arctan2(R[:, 2, 1], R[:, 2, 2]), np.arcsin(np.clip(-R[:, 2, 0], -1, 1)), np.arctan2(R[:, 1, 0], R[:, 0, 0])], 1) * 180 / np.pi


def smooth(y, w):
    if w < 3: return y
    k = np.hanning(w + 2)[1:-1]; k /= k.sum(); h = w // 2
    return np.stack([np.convolve(np.pad(y[:, i], h, "edge"), k, "valid") for i in range(y.shape[1])], 1)


def channels(name, t0=0.0, t1=None, heading=None, floor=None, arm=1.0):
    """Clip -> channel array. heading: degrees to turn the actor so that he looks forward (None: from the pelvis at t0)."""
    J = load(name); a, b = int(t0 * FPS), int(t1 * FPS) if t1 else len(J["Hips"][0]); n = b - a
    R = {k: v[0][a:b] for k, v in J.items()}; X = {k: v[1][a:b] for k, v in J.items()}; T = {k: v[2] for k, v in J.items()}
    if heading is None:
        f = R["Hips"][:8] @ np.array([0, -1.0, 0]); f = f.mean(0); heading = np.degrees(np.arctan2(-1.0, 0) - np.arctan2(f[1], f[0]))
    Z = rz(heading); O = X["Hips"][0] * [1, 1, 0]
    R = {k: Z @ v for k, v in R.items()}; X = {k: (v - O) @ Z.T for k, v in X.items()}
    leg = np.linalg.norm(T["LeftUpLeg"] - T["LeftLeg"]) + np.linalg.norm(T["LeftLeg"] - T["LeftFoot"]); s = LEG / leg
    stand = T["LeftFoot"][2] - T["LeftToeBase"][2]
    # The floor of the room: the lowest the toes and ankles get.
    if floor is None: floor = np.percentile(np.minimum(X["LeftToeBase"][:, 2], X["RightToeBase"][:, 2]), 3)
    hip0 = T["Hips"][2] - T["LeftToeBase"][2]
    A = np.repeat(np.concatenate([np.atleast_1d(np.array(DEFAULT[k], float)) for k in DEFAULT])[None], n, 0); S = SLICES
    fwd = lambda v: v * [1, -1, 1]
    A[:, S["hip"]] = fwd((X["Hips"] - [0, 0, floor + hip0]) * s)
    unwrap = lambda d: np.degrees(np.unwrap(np.radians(d), axis=0))
    H = R["Hips"]; A[:, S["hrot"]] = unwrap(_angles(H)); A[:, S["spine"]] = _angles(np.swapaxes(H, 1, 2) @ R["Spine"])
    P2 = np.array([eul(v, .5) for v in A[:, S["spine"]]]); C0 = H @ P2 @ P2
    A[:, S["chest"]] = _angles(np.swapaxes(C0, 1, 2) @ R["Spine1"]); C = R["Spine1"]
    A[:, S["neck"]] = _angles(np.swapaxes(C, 1, 2) @ R["Neck1"]); A[:, S["head"]] = _angles(np.swapaxes(R["Neck1"], 1, 2) @ R["Head"])
    Y = np.array([rz(v) for v in A[:, S["hrot"].start + 2] + A[:, S["spine"].start + 2] + A[:, S["chest"].start + 2]])
    for side, sg in SIDES:
        c = side[0].lower(); sh, el, ha = X[side + "Arm"], X[side + "ForeArm"], X[side + "Hand"]
        L = np.linalg.norm(T[side + "Arm"] - T[side + "ForeArm"]) + np.linalg.norm(T[side + "ForeArm"] - T[side + "Hand"])
        A[:, S[c + "h"]] = fwd(np.einsum("nji,nj->ni", Y, (ha - sh) / L * arm))
        d = np.einsum("nji,nj->ni", Y, el - (sh + ha) / 2); m = np.linalg.norm(d, axis=1, keepdims=True); d = fwd(d / (m + 1e-6)); w = np.clip(m / (L * .06), 0, 1)
        A[:, S[c + "e"]] = d * w + np.array(DEFAULT[c + "e"]) * (1 - w)
        # The game's shoes are flat on the floor at ankle height 0.
        an, to = X[side + "Foot"], X[side + "ToeBase"]
        A[:, S[c + "f"]] = fwd((an - [0, 0, floor + stand]) * s)
        A[:, S[c + "fr"]] = unwrap(_angles(R[side + "Foot"]))
        k = np.einsum("nji,nj->ni", H, X[side + "Leg"] - (X[side + "UpLeg"] + an) / 2); m = np.linalg.norm(k, axis=1, keepdims=True); k = fwd(k / (m + 1e-6)); w = np.clip(m / (leg * .05), 0, 1)
        A[:, S[c + "k"]] = (k - [0, 1, 0]) * w + np.array(DEFAULT[c + "k"]) * (1 - w)
        A[:, S[c + "toe"]] = np.clip(-_angles(np.swapaxes(R[side + "Foot"], 1, 2) @ R[side + "ToeBase"])[:, :1], 0, 45)
    return A


LEG = .90       # set from the rig by the caller
ANG = [k for k in DEFAULT if k in ("hrot", "spine", "chest", "neck", "head") or k[1:] in ("fr", "h", "e", "k", "toe", "f")] + ["hip"]


def straight(name, t0, t1):
    """Turns a walk so that its path from t0 to t1 runs forward."""
    p = load(name)["Hips"][1]; d = p[int(t1 * FPS) - 1] - p[int(t0 * FPS)]
    return np.degrees(-np.pi / 2 - np.arctan2(d[1], d[0]))


def cycle(name, lo, hi, strides=2, want=None):
    """Finds the piece of a walk that ends as it began, after `strides` strides; returns a loop on the spot and its speed (m/s)."""
    A = channels(name, lo, hi, straight(name, lo, hi)); f = SLICES["lf"].start + 1; h = SLICES["hip"].start + 1
    y = smooth((A[:, f] - A[:, h])[:, None], 5)[:, 0]; pk = [i for i in range(3, len(y) - 3) if y[i] == y[i - 3:i + 4].max() and y[i] > y.mean()]
    pk = [p for i, p in enumerate(pk) if i == 0 or p - pk[i - 1] > 8]
    feat = np.concatenate([A[:, SLICES[k]] * w for k, w in (("hrot", .02), ("spine", .02), ("chest", .02), ("head", .01), ("lh", 1.0), ("rh", 1.0))], 1)
    feat = np.concatenate([feat, A[:, SLICES["lf"]] - A[:, SLICES["hip"]] * [1, 1, 0], A[:, SLICES["rf"]] - A[:, SLICES["hip"]] * [1, 1, 0]], 1)
    best = None
    for i in range(len(pk) - strides):
        for da in range(-3, 4):
            for db in range(-3, 4):
                a, b = pk[i] + da, pk[i + strides] + db
                if a < 1 or b + 2 > len(A): continue
                e = np.abs(feat[a] - feat[b]).sum() + np.abs((feat[a + 1] - feat[a - 1]) - (feat[min(b + 1, len(A) - 1)] - feat[b - 1])).sum()
                if best is None or e < best[0]: best = (e, a, b)
    if best is None: raise ValueError("%s: no cycle, peaks %s" % (name, pk))
    e, a, b = best; C = A[a:b + 1].copy(); n = len(C); t = np.arange(n)[:, None] / (n - 1)
    v = (C[-1, SLICES["hip"]] - C[0, SLICES["hip"]])[:2]; x = t * v + C[0, SLICES["hip"]][:2]   # constant speed: the sway stays in the clip
    for k in ("hip", "lf", "rf"): C[:, SLICES[k].start:SLICES[k].start + 2] -= x
    for k in ("hrot", "lfr", "rfr"): C[:, SLICES[k].start + 2] -= np.round((C[0, SLICES[k].start + 2]) / 360) * 360
    d = C[-1] - C[0]; C -= d * (t - .5)                                                    # what does not close is spread over the clip
    C[-1] = C[0]
    return C, float(np.hypot(*v)) / ((n - 1) / FPS), e


def offset(A, **kw):
    for k, v in kw.items(): A[:, SLICES[k]] += np.array(v, float)
    return A


def best(name, strides=2, window=None, vmin=.05, ends=.8):
    """The cleanest loop of a whole recording: looks through every stretch that runs straight."""
    J = load(name); p = smooth(J["Hips"][1][:, :2], 21 if vmin > 1 else 45); n = len(p); T = n / FPS; w = window or min(T - .1, 2.2 * strides + 1.5); out = None
    unitm = LEG / (np.linalg.norm(J["LeftUpLeg"][2] - J["LeftLeg"][2]) + np.linalg.norm(J["LeftLeg"][2] - J["LeftFoot"][2]))
    for t0 in np.arange(ends if T > w + 2 * ends else 0, max(T - w - (ends if T > w + 2 * ends else 0), .01), .4 if vmin < 1 else .1):
        q = p[int(t0 * FPS):int((t0 + w) * FPS)]; d = np.diff(q, axis=0); L = np.linalg.norm(d, axis=1).sum(); net = np.linalg.norm(q[-1] - q[0])
        if net < (.955 if vmin > 1 else .90) * L or net * unitm / w < vmin: continue
        try: C, v, e = cycle(name, t0, t0 + w, strides)
        except ValueError: continue
        if out is None or e < out[2]: out = (C, v, e, t0)
    if out is None: raise ValueError(name + ": nothing straight")
    return out
