"""
LAST EXIT - which recordings (mocap.py) become which zombie clip, and what the dead make of them: bent backs, arms that reach.
apply(rig) replaces / adds entries of clips.CLIPS. Without the recordings (LE_MOCAP) the authored clips stay.
"""
import os

import numpy as np

import mocap as M
from clips import CLIPS, REACH, STAND
from rig import DEFAULT, FPS, SLICES as S, SIDES, eul, pack, periodic, unpack

ANGLES = [S[k] for k in ("hrot", "spine", "chest", "neck", "head", "lfr", "rfr", "lw", "rw")]


def ease(a, b, x): x = np.clip((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x)


def near(A, ref):
    """The same angles, written so that a blend from ref does not go the long way round."""
    A = A.copy()
    for s in ANGLES: A[s] -= np.round((A[s] - ref[s]) / 360) * 360
    return A


def limbs(A, seed, curl=30):
    n = len(A)
    for s, sg in (("l", 1), ("r", -1)):
        A[:, S[s + "c"]] = curl + periodic(n, 1, (9,), seed + sg); A[:, S[s + "w"]] = np.array([22, 0, 10]) + periodic(n, 3, (6, 3, 5), seed * 3 + sg)
    return A


def toward(A, pose, k, chans=("lh", "rh", "le", "re")):
    p = pack(pose)
    for c in chans: A[:, S[c]] = A[:, S[c]] * (1 - k) + p[S[c]] * k
    return A


def walk(name, src, strides, window, seed, hunch=(0, 0, 0), arms=0.0, vmin=.05, curl=30, **kw):
    C, v, e, t0 = M.best(src, strides, window, vmin, .8 if vmin < 1 else 0)
    C[:, S["spine"]] += np.array(hunch) * .6; C[:, S["chest"]] += np.array(hunch) * .4; C[:, S["head"]] -= np.array([hunch[0] * .7, 0, 0])
    if arms: toward(C, REACH, arms)
    for k, q in kw.items(): C[:, S[k]] += np.array(q, float)
    # Yaw of the whole recording that is not walking (he may look where he likes, the body goes forward).
    for k in ("hrot",): C[:, S[k].start + 2] -= C[:, S[k].start + 2].mean() * .7
    limbs(C, seed, curl); C[-1] = C[0]
    if vmin < 1:                                            # a dead stoop: the hips a little lower than the actor's
        C[:, S["hip"].start + 2] -= .02
    CLIPS[name] = (C, dict(loop=True, speed=v, source=src)); return v


def still(name, src, sec, seed, hunch=(0, 0, 0), t0=1.0, t1=None):
    """Standing about: the stretch of the recording whose end looks most like its beginning."""
    J = M.load(src); T = len(J["Hips"][0]) / FPS; A = M.channels(src, 0, None, 0.0); m = int(sec * FPS); w = int(.6 * FPS); best = None
    P = J["Hips"][1][:, :2]; unitm = M.LEG / 7.4 / 1.9; feet = np.concatenate([A[:, S["lf"]], A[:, S["rf"]]], 1); up = np.concatenate([A[:, S[k]] * q for k, q in (("spine", .01), ("chest", .01), ("head", .006), ("lh", 1), ("rh", 1))], 1)
    f = np.unwrap(np.radians(A[:, S["hrot"].start + 2]))
    for a in range(int(t0 * FPS), int((t1 or T - 1) * FPS) - m - w, 5):
        for L in range(m - 30, m + 31, 6):
            b = a + L
            if b + w >= len(A): continue
            e = np.abs(feet[a:a + w:4] - feet[b:b + w:4]).sum(1).mean() * 3 + np.abs(up[a:a + w:4] - up[b:b + w:4]).sum(1).mean() + abs(f[a] - f[b]) * 2 + np.ptp(feet[a:b, [0, 1, 3, 4]], 0).sum() * .25 + np.ptp(f[a:b]) * .5
            if best is None or e < best[0]: best = (e, a, b)
    e, a, b = best; q = J["Hips"][0][a:b] @ np.array([0, -1.0, 0]); q = q.mean(0); head = np.degrees(-np.pi / 2 - np.arctan2(q[1], q[0]))
    C = M.channels(src, a / FPS, (b + w) / FPS, head); n = b - a
    k = ease(0, 1, np.linspace(0, 1, w))[:, None]
    for i in range(w): C[i] = near(C[n + i], C[i]) * (1 - k[i]) + C[i] * k[i]             # the end runs into the beginning
    C = np.concatenate([C[:n], C[:1]]); mid = (C[:, S["lf"]][:, :2].mean(0) + C[:, S["rf"]][:, :2].mean(0)) / 2
    for c in ("hip", "lf", "rf"): C[:, S[c].start:S[c].start + 2] -= mid
    C[-1] = near(C[-1], C[-2])
    C[:, S["spine"]] += np.array(hunch) * .6; C[:, S["chest"]] += np.array(hunch) * .4; C[:, S["head"]] -= np.array([hunch[0] * .6, 0, 0])
    limbs(C, seed); C[-1] = near(C[0], C[-1]); C[:, S["hip"].start + 2] -= .015
    CLIPS[name] = (C, dict(loop=True, source=src)); return a / FPS, b / FPS, e


def getup(name, src, t0, t1, falls, rig, lie, rate=1.0):
    """Off the floor as people really do it. The falls before it then end in the pose this one starts in."""
    J = M.load(src); a, b = int(t0 * FPS), int(t1 * FPS)
    d = (J["Neck1"][1][a] - J["Hips"][1][a])[:2]; h0 = np.degrees((-np.pi / 2 if lie == "front" else np.pi / 2) - np.arctan2(d[1], d[0]))
    A = M.channels(src, t0, t1, h0); n = len(A)
    f = A[-1, S["hrot"].start + 2]; f = (f + 180) % 360 - 180                              # he ends up looking elsewhere: turned back on the way
    A[:, S["hrot"].start + 2] -= A[-1, S["hrot"].start + 2] - f
    phi = -f * ease(.15, .95, np.arange(n) / (n - 1)); r = np.radians(phi)
    for c in ("hip", "lf", "rf"):
        x, y = A[:, S[c].start].copy(), A[:, S[c].start + 1].copy(); A[:, S[c].start] = x * np.cos(r) + y * np.sin(r); A[:, S[c].start + 1] = y * np.cos(r) - x * np.sin(r)
    for c in ("hrot", "lfr", "rfr"): A[:, S[c].start + 2] += phi
    if rate != 1:
        t = np.arange(0, n - 1 + 1e-6, rate); i = np.minimum(t.astype(int), n - 2); w = (t - i)[:, None]; A = A[i] * (1 - w) + A[i + 1] * w; n = len(A)
    limbs(A, 7, 16)
    # Ends in the common stand.
    st = near(pack(STAND), A[-1]); mid = (A[-1, S["lf"]][:2] + A[-1, S["rf"]][:2]) / 2
    for c in ("hip", "lf", "rf"): st[S[c].start:S[c].start + 2] += mid
    k = ease(n - 1 - .7 * FPS, n - 1, np.arange(n))[:, None]
    for i in range(n):
        if k[i] > 0: A[i] = A[i] * (1 - k[i]) + near(st, A[i]) * k[i]
    from clips import steps
    CLIPS[name] = (A, dict(travel=True, source=src))
    # The falls: from the moment they touch the ground they settle into this pose.
    D, X = rig.solve(unpack(A[0]))
    for fall in falls:
        F, info = CLIPS[fall]; q = A[0].copy(); end = F[-1]; dx = end[S["hip"]][:2] - q[S["hip"]][:2]
        for c in ("hip", "lf", "rf"): q[S[c].start:S[c].start + 2] += dx
        for s, _ in SIDES:
            c = s[0].lower(); w = X[rig.idx[s + "Hand"]]; q[S[c + "h"]] = [w[0] + dx[0], -w[1] + dx[1], w[2]]; q[S[c + "hw"]] = 1
        m = len(F); hit = m - int(.95 * FPS); k = ease(hit - .35 * FPS, hit + .45 * FPS, np.arange(m))[:, None]
        for i in range(m):
            if k[i] > 0: F[i] = F[i] * (1 - k[i]) + near(q, F[i]) * k[i]
        F[:, S["lhw"]] = np.maximum(F[:, S["lhw"]], 0)
    return (n - 1) / FPS


def onfloor(rig, skin):
    """The recordings' floor is a guess: the soles of the loops are put on ours."""
    for name, (A, info) in CLIPS.items():
        if "source" not in info or not info.get("loop"): continue
        low = [min((l := skin.lows(*rig.solve(unpack(a))))["lf"], l["rf"]) for a in A[::2]]; z = np.percentile(low, 8)
        for c in ("hip", "lf", "rf"): A[:, S[c].start + 2] -= z


def apply(rig, skin=None, verbose=True):
    if not os.path.exists(os.path.join(M.DIR, "120_22.bvh")):
        print("no recordings: authored clips only"); return
    M.LEG = float(np.mean([sum(l) for l in rig.leg])); say = print if verbose else (lambda *a: None)
    say("A_Z_Walk_A drag   %.2f" % walk("A_Z_Walk_A", "105_25", 2, None, 1, (5, 0, 0)))
    say("A_Z_Walk_B arms   %.2f" % walk("A_Z_Walk_B", "104_41", 1, 4.2, 2, (4, 0, 0), curl=20))
    say("A_Z_Walk_C zombie %.2f" % walk("A_Z_Walk_C", "120_22", 1, 4.2, 3, (2, 0, 0)))
    say("A_Z_Walk_D hurt   %.2f" % walk("A_Z_Walk_D", "105_24", 2, None, 4, (6, 0, 0)))
    say("A_Z_Walk_E mummy  %.2f" % walk("A_Z_Walk_E", "105_05", 2, None, 5, (7, 0, 0), arms=.25))
    say("A_Z_Walk_F limp   %.2f" % walk("A_Z_Walk_F", "105_16", 2, None, 6, (9, 0, 0)))
    say("A_Z_Walk_G drunk  %.2f" % walk("A_Z_Walk_G", "105_09", 2, None, 7, (5, 0, 0)))
    say("A_Z_Jog   %.2f" % walk("A_Z_Jog", "02_03", 1, 1.15, 8, (16, 0, 0), .55, 1.5, hrot=(7, 0, 0)))
    say("A_Z_Run   %.2f" % walk("A_Z_Run", "127_06", 1, 1.15, 9, (12, 0, 0), .50, 1.5, hrot=(8, 0, 0)))
    say("A_Z_Run_B %.2f" % walk("A_Z_Run_B", "104_37", 1, 1.15, 10, (17, 0, 0), .22, 1.5, hrot=(9, 0, 0)))
    say("A_Z_Idle_A", still("A_Z_Idle_A", "137_15", 6.0, 11, (9, 0, 0)))
    say("A_Z_Idle_B", still("A_Z_Idle_B", "137_11", 5.5, 12, (6, 0, 0)))
    say("A_Z_Idle_C", still("A_Z_Idle_C", "137_32", 6.0, 13, (10, 0, 0)))
    say("GetUp_Front %.2f" % getup("A_Z_GetUp_Front", *GET["front"], FACE, rig, "front"))
    say("GetUp_Back %.2f" % getup("A_Z_GetUp_Back", *GET["back"], BACK, rig, "back"))
    if skin: onfloor(rig, skin)


FACE = ("A_Z_Fall_Front", "A_Z_Fall_HeadB", "A_Z_Fall_Gut", "A_Z_Fall_Spine")
BACK = ("A_Z_Fall_Back", "A_Z_Fall_Head", "A_Z_Fall_Chest", "A_Z_Fall_Kick", "A_Z_Fall_ShoulderL", "A_Z_Fall_ShoulderR")
GET = {"front": ("140_01", 1.0, 5.2), "back": ("140_09", 0.6, 5.0)}
