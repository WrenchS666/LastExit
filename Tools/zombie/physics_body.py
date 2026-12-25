"""
LAST EXIT - the zombies' physical body: capsules fitted to our own meshes, weights of a grown man, joints with a man's limits.

    python Tools/zombie/physics_body.py <skeleton.json> <out.json> <zombie.npz> [zombie.npz ...]

Everything is in the game's component space at rest (cm; X = its left, Y = forward, Z = up) and in left-handed frames, so
ULEZombieTools::BuildPhysicsBody (LastExitEditor) only has to turn it into each bone's own space. A joint is a pair of
frames that coincide in the middle of its range: X along the limb, Z the hinge it mostly bends about.
"""
import json, sys
import numpy as np

# body bone: (parent body, mass kg, bones whose skin belongs to it)
BODIES = {
    "Hips": (None, 11.0, ()), "Spine": ("Hips", 9.0, ("Spine1",)), "Spine2": ("Spine", 17.0, ("LeftShoulder", "RightShoulder")),
    "Neck": ("Spine2", 1.8, ()), "Head": ("Neck", 5.0, ()),
}
for s in ("Left", "Right"):
    BODIES[s + "Arm"] = ("Spine2", 2.3, ()); BODIES[s + "ForeArm"] = (s + "Arm", 1.5, ()); BODIES[s + "Hand"] = (s + "ForeArm", 0.8, ("*",))
    BODIES[s + "UpLeg"] = ("Hips", 8.0, ()); BODIES[s + "Leg"] = (s + "UpLeg", 3.8, ()); BODIES[s + "Foot"] = (s + "Leg", 1.3, ("*",))
L, F, U = np.eye(3)


def unit(v): return np.asarray(v, float) / np.linalg.norm(v)


def turn(axis, deg):
    """Rotation by the plain matrix formula; the same numbers mean the same picture in any handedness."""
    x, y, z = unit(axis); a = np.radians(deg); c, s = np.cos(a), np.sin(a); k = 1 - c
    return np.array([[c + x*x*k, x*y*k - z*s, x*z*k + y*s], [y*x*k + z*s, c + y*y*k, y*z*k - x*s], [z*x*k - y*s, z*y*k + x*s, c + z*z*k]])


def frame(x, z):
    x = unit(x); z = unit(np.asarray(z, float) - x * np.dot(x, z)); y = np.cross(z, x)
    return np.stack([x, y, z], 1)  # columns; X, Y = Z x X, Z: Unreal's own convention


def main(sk, out, *meshes):
    bones = json.load(open(sk)); names = [b[0] for b in bones]; ix = {n: i for i, n in enumerate(names)}
    M = np.array([b[2] for b in bones]); P = M[:, :3, 3] * [100, -100, 100]
    q = lambda n: P[ix[n]]
    owner = {}
    for n in names:
        i = ix[n]
        while names[i] not in BODIES and not any(names[i] in b[2] for b in BODIES.values()): i = bones[i][1]
        owner[n] = names[i] if names[i] in BODIES else next(k for k, b in BODIES.items() if names[i] in b[2])
    points = {k: [] for k in BODIES}
    for f in meshes:
        z = np.load(f); v = z["v"]; V = np.stack([v[:, 0], -v[:, 2], v[:, 1]], 1) * [1, -1, 1]
        o = [owner[str(n)] for n in z["names"]]; W = z["w"]; keys = list(BODIES)
        A = np.zeros((len(V), len(keys)))
        for j, k in enumerate(o): A[:, keys.index(k)] += W[:, j]
        top = A.argmax(1); sure = A.max(1) > .55
        for j, k in enumerate(keys): points[k].append(V[(top == j) & sure])
    points = {k: np.concatenate(p) for k, p in points.items()}
    rows = []
    for name, (parent, mass, _) in BODIES.items():
        p = points[name]; side = 1 if name.startswith("Left") else -1; limb = name.replace("Left", "").replace("Right", "")
        at = q(name); s = name[:-len(limb)] if limb != name else ""
        tip = {"Arm": "ForeArm", "ForeArm": "Hand", "UpLeg": "Leg", "Leg": "Foot"}.get(limb)
        if tip:
            a, b = at, q(s + tip); d = unit(b - a)
        elif limb in ("Hips", "Spine", "Spine2"):
            d = L; c = p.mean(0); a, b = c - d, c + d
        elif limb == "Neck": a, b = at, q("Head"); d = unit(b - a)
        elif limb == "Head": d = U; c = (p.min(0) + p.max(0)) / 2; a, b = c - d, c + d
        elif limb == "Hand": d = unit(p.mean(0) - at); a, b = at, at + d * 10
        else: d = unit([d0 for d0 in (q(s + "ToeBase") - at) * [1, 1, 0]]); c = np.array([p[:, 0].mean(), 0, (p[:, 2].min() + p[:, 2].max()) / 2]); a = np.array([c[0], at[1], c[2]]); b = a + d
        t = (p - a) @ d; r = np.linalg.norm(p - a - t[:, None] * d, axis=1)
        if limb in ("Hips", "Spine", "Spine2"): # broad and flat: as thick as front to back
            r0 = (np.percentile(p[:, 1], 96) - np.percentile(p[:, 1], 4)) / 2 * .97; lo, hi = np.percentile(t, 4), np.percentile(t, 96)
            if limb == "Spine2": lo, hi = -17.5 - r0 * .2, 17.5 + r0 * .2   # the shoulders proper belong to the arms
        elif limb == "Foot": r0 = 4.6; lo, hi = np.percentile(t, 2), np.percentile(t, 98); a[2] = b[2] = p[:, 2].min() + r0
        elif limb == "Hand": r0 = 3.4; lo, hi = 0, min(np.percentile(t, 90), 17)
        elif limb == "Neck": r0 = 5.6; lo, hi = -1, np.linalg.norm(q("Head") - at) + 2
        elif limb == "Head": r0 = 9.6; hi = t.max(); lo = hi - 23.5   # skull and jaw, without the hair
        else: r0 = np.percentile(r, 62); lo, hi = 0, np.linalg.norm(b - a)
        mid = a + d * (lo + hi) / 2; length = max(0.5, (hi - lo) - 2 * r0)
        row = dict(bone=name, parent=parent, mass=mass, center=mid.round(3).tolist(), axis=d.round(5).tolist(), radius=round(float(r0), 2), length=round(float(length), 2))
        if parent:
            # Rest: arms straight out to the sides, legs down. Each: X axis, hinge axis, then the turn that brings the
            # frame to the middle of the range, and half the range about hinge (swing1), across (swing2), along (twist).
            dn, lat = -U, L * side
            if limb == "UpLeg": J = frame(dn, L), turn(L, 45) @ turn(F, -side * 8), (68, 30, 28)       # thigh 23 back .. 113 forward
            elif limb == "Leg": J = frame(dn, L), turn(L, -68), (70, 5, 6)                              # knee: heel towards the seat only
            elif limb == "Foot": J = frame(unit(q(s + "ToeBase") - at), L), turn(L, -8), (32, 14, 12)
            elif limb == "Arm": J = frame(lat, U), turn(L, 0) @ turn(U, side * 32) @ turn(F, side * 34), (82, 78, 55)  # middle: out, down and ahead
            elif limb == "ForeArm": J = frame(lat, U), turn(U, side * 70), (73, 5, 60)
            elif limb == "Hand": J = frame(lat, F), np.eye(3), (55, 25, 12)
            elif limb == "Spine": J = frame(U, L), turn(L, -10), (30, 20, 20)
            elif limb == "Spine2": J = frame(U, L), turn(L, -8), (26, 20, 22)
            elif limb == "Neck": J = frame(U, L), turn(L, -4), (32, 26, 30)
            else: J = frame(U, L), turn(L, -2), (26, 20, 32)
            row.update(at=at.round(3).tolist(), child_x=J[0][:, 0].round(6).tolist(), child_y=J[0][:, 1].round(6).tolist(),
                       parent_x=(J[1] @ J[0][:, 0]).round(6).tolist(), parent_y=(J[1] @ J[0][:, 1]).round(6).tolist(), limits=J[2])
        rows.append(row)
    near = lambda a, b: BODIES[a][0] == b or BODIES[b][0] == a
    trunk = ("Hips", "Spine", "Spine2")
    touch = [["LeftLeg", "RightLeg"], ["LeftUpLeg", "RightLeg"], ["LeftLeg", "RightUpLeg"], ["LeftFoot", "RightLeg"], ["LeftLeg", "RightFoot"], ["LeftFoot", "RightFoot"]]
    touch += [[s + p, t] for s in ("Left", "Right") for p in ("ForeArm", "Hand") for t in trunk + (s + "UpLeg",) if not near(s + p, t)]
    json.dump(dict(bodies=rows, touch=touch), open(out, "w"), indent=1)
    for r in rows: print("%-13s r %5.1f len %5.1f  centre %s mass %.1f" % (r["bone"], r["radius"], r["length"], np.round(r["center"], 1), r["mass"]))
    print("mass %.1f" % sum(r["mass"] for r in rows))


if __name__ == "__main__":
    main(*sys.argv[1:])
