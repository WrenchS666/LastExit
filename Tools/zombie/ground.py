"""LAST EXIT - keeps the bodies of the zombie clips on the floor: measures the skinned zombie frame by frame and lifts what sinks."""
import numpy as np

from rig import SLICES, unpack


class Skin:
    def __init__(self, rig, npz, step=5):
        v = npz["v"]; keep = np.arange(0, len(v), step)
        self.rig = rig; self.V = (np.stack([v[:, 0], -v[:, 2], v[:, 1]], 1) / 100)[keep]; self.W = npz["w"][keep]
        self.names = [str(n) for n in npz["names"]]; self.ids = [rig.idx[n] for n in self.names]
        top = np.array(self.names)[self.W.argmax(1)]
        self.group = np.array([("lf" if n.startswith("Left") else "rf") if ("Foot" in n or "Toe" in n) else ("lh" if n.startswith("Left") else "rh") if "Hand" in n else "body" for n in top])

    def z(self, D, X):
        out = np.zeros(len(self.V))
        for k, i in enumerate(self.ids):
            w = self.W[:, k]; m = w > 0
            out[m] += w[m] * ((self.V[m] - self.rig.pos[i]) @ D[i][2] + X[i, 2])
        return out / np.maximum(self.W.sum(1), 1e-6)

    def lows(self, D, X):
        z = self.z(D, X)
        return {g: float(z[self.group == g].min()) for g in ("lf", "rf", "lh", "rh", "body")}


def settle(rig, skin, A, info, name):
    """Raises hips, feet and hands out of the ground (and lets a lying body down onto it)."""
    lying = name.split("_")[2] in ("Fall", "Death", "GetUp", "Feed")
    n = len(A); win = np.hanning(7) / np.hanning(7).sum()
    for _ in range(4 if lying else 2):
        fix = {g: np.zeros(n) for g in ("lf", "rf", "lh", "rh", "body")}
        for f in range(n):
            c = unpack(A[f]); low = skin.lows(*rig.solve(c))
            for g, z in low.items():
                fix[g][f] = max(-z, 0) if g != "body" else max(-z - .012, 0)
            # Lying: the lowest part of the trunk rests on the floor.
            if lying and low["body"] > .015 and A[f, SLICES["hip"].start + 2] < -.80: fix["body"][f] = -(low["body"] - .005) * .7
        for g, y in fix.items():
            if np.abs(y).max() < .002: continue
            s = np.convolve(np.pad(y, 3, "wrap" if info.get("loop") else "edge"), win, "valid"); s = np.where(y > 0, np.maximum(s, y * .8), s)
            if g == "body": A[:, SLICES["hip"].start + 2] += s
            elif g[1] == "f": A[:, SLICES[g].start + 2] += s
            else: A[:, SLICES[g].start + 2] += s * np.where(A[:, SLICES[g + "w"].start] > .5, 1, 1.4)
    return A
