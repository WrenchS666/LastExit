"""LAST EXIT - contact sheet of the zombie clips on our own zombie (no Unreal needed): preview.py <skeleton.json> <zombie.npz> <out.png> <view> <clip[,clip]> [cols]"""
import json, sys
import cv2, numpy as np
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from rig import Rig, unpack, FPS
from clips import CLIPS
sk = json.load(open(sys.argv[1])); rig = Rig([(b[0], b[1], np.array(b[2])) for b in sk])
z = np.load(sys.argv[2]); v = z["v"]; V = np.stack([v[:, 0], -v[:, 2], v[:, 1]], 1) / 100; W = z["w"]; T = z["t"]
ids = [rig.idx[str(n)] for n in z["names"]]
from ground import Skin, settle
import recorded
SK = Skin(rig, z); recorded.apply(rig, SK, False)
def skin(D, X): 
    out = np.zeros_like(V)
    for k, i in enumerate(ids):
        w = W[:, k:k + 1]
        m = w[:, 0] > 0
        out[m] += w[m] * ((V[m] - rig.pos[i]) @ D[i].T + X[i])
    return out / np.maximum(W.sum(1, keepdims=True), 1e-6)
def draw(D, X, view, S=300, sc=105):
    P = skin(D, X); yaw = {"front": 0, "side": -90, "q": -40, "back": 180}[view]; a = np.radians(yaw)
    x = P[:, 0] * np.cos(a) - P[:, 1] * np.sin(a); d = P[:, 0] * np.sin(a) + P[:, 1] * np.cos(a)
    img = np.full((S, S, 3), 38, np.uint8); base = S - 34
    cv2.line(img, (0, base), (S, base), (90, 90, 90), 1)
    p = np.stack([S / 2 + x * sc, base - P[:, 2] * sc], 1); t = T
    n = np.cross(P[t[:, 1]] - P[t[:, 0]], P[t[:, 2]] - P[t[:, 0]]); n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-9
    fd = -(n[:, 0] * np.sin(a) + n[:, 1] * np.cos(a)); keep = fd > 0; order = np.argsort(-d[t[keep]].mean(1))
    shade = (55 + 170 * np.clip(.5 * fd[keep] + .35 * n[keep, 2] + .2, 0, 1)).astype(int); q = np.round(p[t[keep]] * 16).astype(np.int32)
    for i in order: cv2.fillConvexPoly(img, q[i], (int(shade[i] * .85), int(shade[i] * .95), int(shade[i])), shift=4)
    return img
if __name__ == "__main__":
    rows = []; cols = int(sys.argv[6]) if len(sys.argv) > 6 else 8
    for name in sys.argv[5].split(","):
        A, info = CLIPS[name]; settle(rig, SK, A, info, name); r = []
        for f in np.linspace(0, len(A) - 1, cols).astype(int):
            D, X = rig.solve(unpack(A[f])); im = draw(D, X, sys.argv[4]); low = skin(D, X)[:, 2].min()
            cv2.putText(im, "%s %.2f low%.2f" % (name[4:], f / FPS, low), (4, 14), 0, .4, (255, 255, 255), 1); r.append(im)
        rows.append(np.hstack(r))
    cv2.imwrite(sys.argv[3], np.vstack(rows))
