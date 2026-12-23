"""
LAST EXIT - the zombies' animation rig: poses from a handful of channels, solved to the game's zombie skeleton.

World: metres, z up, the body faces -y, +x is its left. Channels use (left, forward, up); angles in degrees, positive =
lean forward, lean to the left, turn to the left. Limbs are two-bone IK, so a planted foot stays exactly where it is.
"""
import numpy as np
from scipy.interpolate import PchipInterpolator

FPS = 30
SIDES = (("Left", 1.0), ("Right", -1.0))

DEFAULT = dict(
    hip=(0, 0, 0), hrot=(0, 0, 0),          # hips offset from standing; (pitch, roll, yaw)
    spine=(0, 0, 0), chest=(0, 0, 0),       # bend of the lower / upper back
    neck=(0, 0, 0), head=(0, 0, 0),
    lf=(.10, 0, 0), rf=(-.10, 0, 0),        # ankles: ground position, height above standing
    lfr=(0, 0, 9), rfr=(0, 0, -9), lfs=(0,), rfs=(0,), ltoe=(0,), rtoe=(0,),  # foot rotation; 1 = relative to the shin
    lk=(.18, 0, 0), rk=(-.18, 0, 0),        # knee direction added to the hips' forward
    lh=(.16, .10, -.92), rh=(-.16, .10, -.92), lhw=(0,), rhw=(0,),            # hand from the shoulder (arm lengths; turns with the chest, stays level); 1 = world (m)
    le=(.25, -1, -.35), re=(-.25, -1, -.35),                                 # elbow direction (chest frame)
    lw=(0, 0, 0), rw=(0, 0, 0), lc=(28,), rc=(28,), lsh=(0, 0), rsh=(0, 0),   # wrist (flex, side, twist); finger curl; shoulder (up, forward)
)
MIRROR = {"l": "r", "r": "l"}


def P(v):
    return np.array([v[0], -v[1], v[2]], float)


def rx(a): c, s = np.cos(np.radians(a)), np.sin(np.radians(a)); return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])
def ry(a): c, s = np.cos(np.radians(a)), np.sin(np.radians(a)); return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
def rz(a): c, s = np.cos(np.radians(a)), np.sin(np.radians(a)); return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])
def eul(v, k=1.0): return rz(v[2] * k) @ ry(v[1] * k) @ rx(v[0] * k)
def unit(v): return v / (np.linalg.norm(v) + 1e-9)


def axis_rot(axis, deg):
    a = np.radians(deg); x, y, z = unit(axis); c, s = np.cos(a), np.sin(a)
    return np.array([[c + x*x*(1-c), x*y*(1-c) - z*s, x*z*(1-c) + y*s], [y*x*(1-c) + z*s, c + y*y*(1-c), y*z*(1-c) - x*s], [z*x*(1-c) - y*s, z*y*(1-c) + x*s, c + z*z*(1-c)]])


def frame(a, h):
    a = unit(a); h = unit(h - a * np.dot(a, h))
    return np.stack([a, h, np.cross(a, h)], 1)


def blend_rot(A, B, t):
    if t <= 0: return A
    if t >= 1: return B
    M = A.T @ B
    ang = np.degrees(np.arccos(np.clip((np.trace(M) - 1) / 2, -1, 1)))
    if ang < 1e-3: return A
    if ang > 179: ang = 179
    ax = np.array([M[2, 1] - M[1, 2], M[0, 2] - M[2, 0], M[1, 0] - M[0, 1]])
    return A @ axis_rot(ax, ang * t)


class Rig:
    def __init__(self, bones):
        """bones: list of (name, parent index, rest 4x4 world in metres), parents first."""
        self.names = [b[0] for b in bones]; self.parent = [b[1] for b in bones]
        self.rest = np.array([b[2] for b in bones]); self.idx = {n: i for i, n in enumerate(self.names)}
        self.pos = self.rest[:, :3, 3]
        q = lambda n: self.pos[self.idx[n]]
        self.leg = [(np.linalg.norm(q(s + "Leg") - q(s + "UpLeg")), np.linalg.norm(q(s + "Foot") - q(s + "Leg"))) for s, _ in SIDES]
        self.arm = [(np.linalg.norm(q(s + "ForeArm") - q(s + "Arm")), np.linalg.norm(q(s + "Hand") - q(s + "ForeArm"))) for s, _ in SIDES]
        self.ankle = [q(s + "Foot")[2] for s, _ in SIDES]
        self.hip0 = q("Hips").copy()

    def ik(self, a, target, l1, l2, pole):
        d = target - a; n = np.linalg.norm(d); full = l1 + l2
        # Soft limit: the limb never snaps straight.
        soft = full * .06; da = full - soft
        n2 = da + soft * (1 - np.exp(-(n - da) / soft)) if n > da else max(n, abs(l1 - l2) + .02)
        L = unit(d); Pn = pole - L * np.dot(pole, L)
        if np.linalg.norm(Pn) < 1e-4: Pn = np.array([0, 0, 1.0]) - L * L[2]
        Pn = unit(Pn)
        ca = np.clip((l1 * l1 + n2 * n2 - l2 * l2) / (2 * l1 * n2), -1, 1); sa = np.sqrt(1 - ca * ca)
        u = L * ca + Pn * sa
        f = unit(L * n2 - u * l1)
        return u, f, unit(np.cross(Pn, L))

    def solve(self, c):
        """Channels -> per bone world rotation delta from rest (n,3,3) and position (n,3)."""
        D = [None] * len(self.names); X = np.zeros((len(self.names), 3)); I = self.idx
        def place(n, R):
            i = I[n]; p = self.parent[i]
            D[i] = R
            X[i] = X[p] + D[p] @ (self.pos[i] - self.pos[p]) if p >= 0 else self.hip0 + P(c["hip"])
        place("Hips", eul(c["hrot"])); H = D[I["Hips"]]
        place("Spine", H @ eul(c["spine"], .5)); place("Spine1", D[I["Spine"]] @ eul(c["spine"], .5))
        place("Spine2", D[I["Spine1"]] @ eul(c["chest"])); C = D[I["Spine2"]]
        Y = rz(c["hrot"][2] + c["spine"][2] + c["chest"][2])
        place("Neck", C @ eul(c["neck"])); place("Head", D[I["Neck"]] @ eul(c["head"]))
        for k, (s, sg) in enumerate(SIDES):
            p = s[0].lower()
            up, fw = c[p + "sh"]
            place(s + "Shoulder", C @ rz(-sg * fw) @ ry(-sg * up))
            i = I[s + "Arm"]; par = I[s + "Shoulder"]
            a = X[par] + D[par] @ (self.pos[i] - self.pos[par])
            l1, l2 = self.arm[k]
            t = a + Y @ P(c[p + "h"]) * (l1 + l2)
            ew = c[p + "hw"][0]; pole = (Y * (1 - ew) + C * ew) @ P(c[p + "e"])
            if c[p + "hw"][0] > 0:
                w = c[p + "hw"][0]; t = t * (1 - w) + P(c[p + "h"]) * w
            u, f, h = self.ik(a, t, l1, l2, pole)
            rest = frame(np.array([sg, 0, 0]), np.array([0, 0, -sg]))
            place(s + "Arm", frame(u, h) @ rest.T)
            tw, fl = c[p + "w"][2], c[p + "w"]
            place(s + "ForeArm", axis_rot(f, tw * .5) @ frame(f, h) @ rest.T)
            Fh = axis_rot(f, tw) @ frame(f, h) @ rest.T
            place(s + "Hand", Fh @ rz(-sg * fl[1]) @ ry(sg * fl[0]))
            curl = c[p + "c"][0]
            for i, n in enumerate(self.names):
                if n.startswith(s + "Hand") and n != s + "Hand":
                    thumb = "Thumb" in n; q = D[self.parent[i]]
                    place(n, q @ (rz(-sg * curl * .35) if thumb else ry(sg * curl)) if not n.endswith("4") else q)
            i = I[s + "UpLeg"]; hip = X[0] + H @ (self.pos[i] - self.pos[0])
            t = P(c[p + "f"]) + np.array([0, 0, self.ankle[k]])
            l1, l2 = self.leg[k]
            u, f, h = self.ik(hip, t, l1, l2, H @ P((c[p + "k"][0], 1 + c[p + "k"][1], c[p + "k"][2])))
            r = frame(self.pos[I[s + "Leg"]] - self.pos[i], np.array([1.0, 0, 0])); r2 = frame(self.pos[I[s + "Foot"]] - self.pos[I[s + "Leg"]], np.array([1.0, 0, 0]))
            place(s + "UpLeg", frame(u, h) @ r.T); place(s + "Leg", frame(f, h) @ r2.T)
            place(s + "Foot", blend_rot(eul(c[p + "fr"]), D[I[s + "Leg"]] @ eul(c[p + "fr"]), c[p + "fs"][0]))
            place(s + "ToeBase", D[I[s + "Foot"]] @ rx(-c[p + "toe"][0]))
        for i, n in enumerate(self.names):
            if D[i] is None:
                place(n, D[self.parent[i]])
        return np.array(D), X


# ------------------------------------------------------------------------------------------------- channels over time

def pose(base=None, **kw):
    out = dict(DEFAULT if base is None else base)
    for k, v in kw.items():
        out[k] = tuple(v) if isinstance(v, (tuple, list)) else (v,)
    return out


def mirror(c):
    out = {}
    for k, v in c.items():
        v = tuple(v)
        n = MIRROR[k[0]] + k[1:] if k[0] in MIRROR and k not in ("lf_",) and (k[0] + k[1:]) in DEFAULT and k[0] in "lr" else k
        if k in ("hip",) or k[1:] in ("f", "k", "h", "e") and k[0] in "lr": v = (-v[0],) + v[1:]
        elif k in ("hrot", "spine", "chest", "neck", "head") or k[1:] == "fr": v = (v[0], -v[1], -v[2])
        elif k[1:] == "w": v = (v[0], v[1], -v[2])
        out[n] = v
    return out


def pack(c): return np.concatenate([np.atleast_1d(np.array(c[k], float)) for k in DEFAULT])
SLICES = {}
_n = 0
for _k, _v in DEFAULT.items():
    SLICES[_k] = slice(_n, _n + len(_v)); _n += len(_v)


def unpack(v): return {k: v[s] for k, s in SLICES.items()}


def keys(table, length=None, lag=None):
    """table: [(time, pose)] -> array (frames, channels); monotone curves, so held keys stay held and nothing overshoots.
    lag: seconds per channel, a limb that follows late."""
    t = np.array([k[0] for k in table], float); V = np.array([pack(k[1]) for k in table])
    n = int(round((length or t[-1]) * FPS)) + 1
    at = np.arange(n) / FPS
    f = PchipInterpolator(t, V, axis=0)
    out = f(np.clip(at, t[0], t[-1]))
    for k, s in (lag or {}).items():
        out[:, SLICES[k]] = f(np.clip(at - s, t[0], t[-1]))[:, SLICES[k]]
    return out


def add(A, **kw):
    """Adds arrays / functions of the frame count to channels: add(A, head=fn(n) -> (n, dims))"""
    for k, v in kw.items():
        A[:, SLICES[k]] += v
    return A


def periodic(n, dims, amp, seed, lo=1, hi=5, loop=True):
    """Smooth noise that repeats after n - 1 frames."""
    r = np.random.default_rng(seed); t = np.arange(n) / max(n - 1, 1)
    y = np.zeros((n, dims))
    for h in range(lo, hi + 1):
        y += np.sin(2 * np.pi * (h * t[:, None] + r.random(dims))) * r.uniform(.4, 1, dims) / h ** .6
    y /= np.sqrt(np.mean(y * y, 0)) * 1.4 + 1e-9
    if not loop:
        y -= y[0]
    return y * np.array(amp)


def spring(A, chans, hz, damp, loop):
    """Second-order follow: loose limbs overshoot and settle. Loops are run three times to become periodic."""
    n = len(A); idx = np.concatenate([np.arange(SLICES[c].start, SLICES[c].stop) for c in chans])
    T = A[:, idx]; m = n - 1 if loop else n; x = T[0].copy(); v = np.zeros_like(x); w = 2 * np.pi * hz; out = T.copy()
    for rnd in range(4 if loop else 1):
        for i in range(m):
            for _ in range(4):
                v += ((T[i] - x) * w * w - 2 * damp * w * v) / (FPS * 4); x = x + v / (FPS * 4)
            out[i] = x
    if loop: out[-1] = out[0]
    A[:, idx] = out
    return A
