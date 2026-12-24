"""
LAST EXIT - every zombie animation of the game, authored here as channel curves (see rig.py): no captured or bought clips.

CLIPS: name -> (channel array, info). info: loop, speed (m/s for gaits), impact (s) for attacks, travel (keep = root moves).
"""
import numpy as np

from rig import DEFAULT, FPS, SLICES, add, keys, mirror, periodic, pose, spring

CLIPS = {}


def smooth(a, b, x):
    x = np.clip((x - a) / (b - a), 0, 1)
    return x * x * (3 - 2 * x)


def clip(name, A, **info):
    CLIPS[name] = (A, info)
    return A


# ------------------------------------------------------------------------------------------------------- stances
# A dead man's stand: weight on the heels of the shoes, knees never locked, chest caved in, head hanging off the neck.
STAND = pose(hip=(.015, 0, -.045), hrot=(6, 2, 0), spine=(13, -3, 2), chest=(12, -2, -3), neck=(8, 3, 4), head=(-14, 9, 5),
             lf=(.13, .05, 0), rf=(-.12, -.06, 0), lfr=(0, 0, 14), rfr=(0, 0, -24), lk=(.25, 0, 0), rk=(-.42, 0, 0),
             lh=(.13, .10, -.94), rh=(-.10, .20, -.89), lw=(16, 6, 12), rw=(28, -4, 20), lc=22, rc=34, lsh=(-7, 9), rsh=(3, 14))
HUNCH = pose(STAND, hip=(-.02, -.03, -.085), hrot=(13, -3, -4), spine=(21, 4, -3), chest=(18, 5, 4), neck=(4, -6, -5), head=(-26, -10, -6),
             lh=(.14, .28, -.84), rh=(-.16, .20, -.90), lw=(34, 0, 20), rw=(18, 0, 10), lc=40, rc=24)
LOLL = pose(STAND, hip=(.045, 0, -.04), hrot=(3, 5, 3), spine=(6, -8, 0), chest=(9, -6, 0), neck=(-6, 13, 4), head=(-16, 21, 8), lsh=(-10, 4), rsh=(9, 8))
WEIGHT = pose(STAND, hip=(-.055, -.01, -.05), hrot=(7, -6, -6), spine=(15, 8, 4), chest=(15, 5, 6), neck=(15, -4, 0), head=(4, -7, -10), lf=(.16, .10, 0), lfr=(0, 0, 26))


def idle(name, base, sec, seed, sway=1.0, twitch=(), shift=None):
    n = int(sec * FPS) + 1
    A = np.repeat(np.concatenate([np.atleast_1d(np.array(base[k], float)) for k in DEFAULT])[None], n, 0)
    q = lambda d, amp, s, lo=1, hi=3: periodic(n, d, amp, seed * 31 + s, lo, hi)
    t = np.arange(n) / (n - 1)
    breath = np.sin(2 * np.pi * t * round(sec / 2.6))[:, None]
    slow = q(2, (.022 * sway, .016 * sway), 1)
    add(A, hip=np.concatenate([slow, -np.abs(slow[:, :1]) * .25 - .003 * breath], 1),
        hrot=q(3, (1.1, 1.6, 1.8), 2) * sway, spine=q(3, (1.8, 1.8, 2.0), 3) * sway, chest=q(3, (1.4, 1.3, 1.6), 4) * sway + breath * np.array([-1.5, 0, 0]),
        neck=q(3, (2.2, 2.4, 3.2), 5), head=q(3, (3.2, 3.6, 5.0), 6), lh=q(3, (.018, .03, .008), 7), rh=q(3, (.018, .03, .008), 8), lc=q(1, (6,), 9), rc=q(1, (6,), 10),
        lw=q(3, (4, 3, 4), 11), rw=q(3, (4, 3, 4), 12))
    # Tremor in the hands and jaw-side of the head; sudden small jerks.
    add(A, lh=q(3, (.0025,) * 3, 13, 18, 30), rh=q(3, (.0025,) * 3, 14, 18, 30), head=q(3, (.35, .3, .35), 15, 16, 28))
    for at, ch, amount in twitch:
        k = np.exp(-np.maximum((t * sec - at), 0) * 5.5) * smooth(at - .05, at + .06, t * sec)
        k *= 1 - smooth(sec - .5, sec - .05, t * sec)
        A[:, SLICES[ch]] += k[:, None] * np.array(amount)
    if shift:  # takes a small step under itself and back
        for side, at, d in shift:
            tt = t * sec; go = smooth(at, at + .45, tt); lift = np.sin(np.pi * np.clip((tt - at) / .45, 0, 1)) * .035
            back = smooth(at + sec * .45, at + sec * .45 + .5, tt); lift2 = np.sin(np.pi * np.clip((tt - at - sec * .45) / .5, 0, 1)) * .03
            A[:, SLICES[side + "f"]] += np.stack([d[0] * (go - back), d[1] * (go - back), lift + lift2], 1)
            A[:, SLICES[side + "fr"]] += np.stack([14 * (lift + lift2) / .035, 0 * go, 0 * go], 1)
            A[:, SLICES["hip"]] += ((lift + lift2) * (-1.2 if side == "l" else 1.2))[:, None] * np.array([1, 0, .1])
    spring(A, ["lh", "rh"], 1.1, .3, True); spring(A, ["head", "neck"], 1.7, .45, True)
    return clip(name, A, loop=True)


idle("A_Z_Idle_A", STAND, 6.0, 3, 1.0, [(1.9, "head", (6, -15, 9)), (4.1, "rh", (.02, .10, .05))])
idle("A_Z_Idle_B", HUNCH, 5.2, 5, 1.25, [(1.1, "chest", (-7, 6, 8)), (1.15, "head", (-6, 10, -16)), (3.4, "lh", (.03, .12, .1))])
idle("A_Z_Idle_C", LOLL, 7.0, 7, .9, [(3.0, "head", (4, -30, -8)), (3.04, "neck", (3, -9, -4))], [("r", 4.0, (-.03, .07))])
idle("A_Z_Idle_D", WEIGHT, 6.4, 9, 1.4, [(2.2, "head", (-14, 5, 14))], [("l", 1.0, (.04, -.09))])

# Feeding: on its knees over a body, face in it, hands pulling.
KNEEL = pose(hip=(0, -.06, -.60), hrot=(32, 0, 0), spine=(34, 0, 0), chest=(20, 0, 0), neck=(10, 0, 0), head=(-22, 0, 0),
             lf=(.13, -.46, -.09), rf=(-.13, -.50, -.09), lfr=(130, 0, 4), rfr=(130, 0, -4), lk=(.30, 0, -1.6), rk=(-.30, 0, -1.6),
             lhw=1, rhw=1, lh=(.13, .50, .10), rh=(-.13, .53, .10), le=(1, -.4, .2), re=(-1, -.4, .2), lw=(-12, 0, 10), rw=(-12, 0, 10), lc=34, rc=34)


def feed(name, base, sec, seed, pulls):
    n = int(sec * FPS) + 1; t = np.arange(n) / FPS
    A = np.repeat(np.concatenate([np.atleast_1d(np.array(base[k], float)) for k in DEFAULT])[None], n, 0)
    q = lambda d, amp, s, lo=1, hi=4: periodic(n, d, amp, seed * 17 + s, lo, hi)
    chew = np.sin(2 * np.pi * t * round(sec * 1.9) / sec)[:, None]
    add(A, hip=q(3, (.012, .012, .006), 1), spine=q(3, (2.5, 2.5, 3), 2), chest=q(3, (2, 2.5, 3), 3), neck=q(3, (3, 4, 5), 4), head=q(3, (3, 5, 6), 5) + chew * np.array([2.4, .6, 0]),
        lh=q(3, (.02, .025, .01), 6), rh=q(3, (.02, .025, .01), 7), lc=q(1, (10,), 8), rc=q(1, (10,), 9))
    for at, hand in pulls:  # digs in, rips something loose with its whole back, lifts the head to swallow
        dig = smooth(at - .4, at, t) * (1 - smooth(at, at + .22, t)); rip = smooth(at, at + .2, t) * (1 - smooth(at + .55, at + 1.2, t))
        add(A, spine=(dig[:, None] * np.array([9, 0, 0]) + rip[:, None] * np.array([-20, 4 * hand, 7 * hand])), chest=rip[:, None] * np.array([-13, 4 * hand, 8 * hand]),
            head=dig[:, None] * np.array([10, 0, 0]) + rip[:, None] * np.array([-18, -9 * hand, -10 * hand]), hip=rip[:, None] * np.array([0, -.05, .05]))
        A[:, SLICES["lh" if hand > 0 else "rh"]] += rip[:, None] * np.array([.05 * hand, -.17, .24]) + dig[:, None] * np.array([0, .03, -.03])
        A[:, SLICES["lc" if hand > 0 else "rc"]] += ((dig + rip) * 40)[:, None]
    spring(A, ["head", "neck", "chest"], 2.6, .55, True)
    return clip(name, A, loop=True)


feed("A_Z_Feed_A", KNEEL, 6.0, 2, [(1.3, 1), (3.9, -1)])
feed("A_Z_Feed_B", pose(KNEEL, hip=(.05, -.02, -.56), hrot=(46, 5, 8), spine=(28, 6, 4), chest=(14, 6, 0), head=(-10, 14, 10), lh=(.24, .52, .055), lc=6, lw=(-50, 0, 0)), 5.2, 4, [(2.4, -1)])


# ------------------------------------------------------------------------------------------------------- gaits
def gait(name, base, v, T, duty, lift, width, seed, drag=0.0, bob=.02, sway=.03, drop=4.0, turn=6.0, lean=0.0, arms=.10, toe=22, heel=14, head=1.0, strides=2, offset=.5, flail=0.0, lurch=0.0):
    """Feet on the ground move back at exactly v. drag: 0..1, the right leg is dead: never lifts, its toes scrape."""
    n = int(round(strides * T * FPS)); T = n / FPS / strides; n += 1
    t = np.arange(n) / FPS / T
    A = np.repeat(np.concatenate([np.atleast_1d(np.array(base[k], float)) for k in DEFAULT])[None], n, 0)
    q = lambda d, amp, s, lo=1, hi=3: periodic(n, d, amp, seed * 13 + s, lo, hi)
    stance = []
    for s, sg, off, dt, dr in (("l", 1, 0.0, duty + .06 * drag, 0), ("r", -1, offset, duty - .05 * drag, drag)):
        ph = (t + off) % 1.0; run = v * T * dt; on = ph < dt; sw = np.clip((ph - dt) / (1 - dt), 0, 1)
        # Swing: leaves at -v, arrives at -v (so the shoe does not skate as it lands), passes forward in between.
        h00, h10, h01, h11 = 2*sw**3 - 3*sw**2 + 1, sw**3 - 2*sw**2 + sw, -2*sw**3 + 3*sw**2, sw**3 - sw**2
        m = -v * T * (1 - dt)
        y = np.where(on, run / 2 - v * T * ph, h00 * (-run / 2) + h10 * m + h01 * (run / 2) + h11 * m)
        z = lift * (1 - .82 * dr) * np.sin(np.pi * sw ** .82) ** 1.25 * ~on
        late = smooth(dt * .62, dt, ph) * on + (1 - smooth(0, .5, sw)) * ~on            # heel comes up, foot trails
        early = (1 - smooth(0, .16 * dt / .6, ph)) * on + smooth(.62, 1, sw) * ~on       # toes up before the strike
        pitch = toe * late * (1 + .9 * dr) - heel * early * (1 - 1.2 * dr)
        f = SLICES[s + "f"]
        A[:, f.start] = sg * width + q(1, (.008,), 40 + (sg > 0))[:, 0]; A[:, f.start + 1] = y + base[s + "f"][1] * .35
        # The ankle rises as the foot rolls over its toes.
        A[:, f.start + 2] = z + .15 * np.sin(np.radians(np.maximum(pitch, 0))) * 1.0 + .03 * np.sin(np.radians(np.maximum(-pitch, 0)))
        A[:, SLICES[s + "fr"]] += np.stack([pitch, 0 * pitch, -sg * 26 * dr * np.ones(n)], 1)
        A[:, SLICES[s + "toe"]] += (np.maximum(pitch, 0) * .75 * on)[:, None]
        stance.append(np.cos(2 * np.pi * (ph - dt / 2)))
        # The arm of the other side answers; a zombie's barely does.
        a = SLICES[("r" if s == "l" else "l") + "h"]
        A[:, a.start + 1] += arms * np.sin(2 * np.pi * (ph + .30)); A[:, a.start + 2] += .25 * arms * np.abs(np.sin(2 * np.pi * (ph + .30)))
    L, R = stance
    c = 2 * np.pi * t
    add(A, hip=np.stack([sway * (L - R) / 2, .018 * np.cos(2 * c + 1), -bob * np.cos(2 * c) - .03 * drag * np.maximum(R, 0)], 1),
        hrot=np.stack([lean + 1.5 * np.sin(2 * c) + lurch * np.maximum(L, 0), drop * (R - L) / 2 - 5 * drag * np.maximum(R, 0), turn * np.sin(c + .4)], 1),
        spine=np.stack([lean * .4 + 1.8 * np.sin(2 * c + .7), drop * .9 * (L - R) / 2 + 7 * drag * np.maximum(R, 0), -turn * 1.1 * np.sin(c + .1)], 1),
        chest=np.stack([1.2 * np.sin(2 * c + .3), drop * .5 * (L - R) / 2, -turn * .8 * np.sin(c - .2)], 1),
        neck=np.stack([2.5 * head * np.sin(2 * c - .6), -3 * head * (L - R) / 2, turn * .5 * np.sin(c - .5)], 1),
        head=np.stack([-lean * .6 + 3.5 * head * np.sin(2 * c - 1.2), 4 * head * np.sin(c - 1.3), turn * .5 * np.sin(c - .8)], 1))
    add(A, spine=q(3, (1.2, 1.5, 1.2), 1), chest=q(3, (1, 1.2, 1.4), 2), head=q(3, (2.2, 3, 3), 3), lh=q(3, (.02, .02, .01), 4), rh=q(3, (.02, .02, .01), 5), lc=q(1, (7,), 6), rc=q(1, (7,), 7))
    if flail:
        add(A, lh=q(3, (.10 * flail, .13 * flail, .16 * flail), 8, 1, 4), rh=q(3, (.10 * flail, .13 * flail, .16 * flail), 9, 1, 4))
    spring(A, ["lh", "rh"], 1.5 if v < 2 else 2.6, .35, True); spring(A, ["head", "neck"], 2.4 if v < 2 else 3.5, .45, True)
    return clip(name, A, loop=True, speed=v)


gait("A_Z_Walk_A", pose(STAND, hip=(0, .02, -.05), hrot=(8, 0, 0)), .54, 1.34, .66, .05, .105, 1, drag=.85, bob=.018, sway=.045, drop=6, turn=9, arms=.05, lean=3, offset=.54)
gait("A_Z_Walk_B", pose(HUNCH, hip=(0, .02, -.09)), .34, 1.22, .72, .028, .12, 2, drag=.25, bob=.010, sway=.050, drop=7, turn=6, arms=.03, toe=12, heel=2, head=1.5)
gait("A_Z_Walk_C", pose(LOLL, hip=(0, .03, -.055), hrot=(9, 2, 0), lh=(.12, .22, -.90)), 1.08, 1.20, .61, .075, .095, 3, drag=.3, bob=.028, sway=.034, drop=6, turn=11, arms=.13, lean=5, head=1.3, lurch=4)
REACH = pose(HUNCH, hip=(0, .05, -.10), hrot=(15, 0, 0), spine=(15, 0, 0), chest=(8, 0, 0), neck=(2, 0, 0), head=(-20, 5, 0),
             lh=(.08, .74, -.30), rh=(-.16, .60, -.52), le=(.7, -.6, -.5), re=(-.7, -.6, -.5), lw=(26, 0, 15), rw=(30, 0, 15), lc=30, rc=38)
gait("A_Z_Jog", REACH, 2.95, .74, .44, .15, .085, 4, drag=.15, bob=.036, sway=.022, drop=5, turn=13, arms=.13, lean=7, toe=42, heel=6, strides=4, flail=.35)
gait("A_Z_Run", pose(REACH, hip=(0, .06, -.095), hrot=(20, 0, 0), lh=(.10, .76, -.20), rh=(-.12, .70, -.34)), 4.5, .60, .34, .24, .070, 5, bob=.042, sway=.014, drop=5, turn=16, arms=.20, lean=8, toe=58, heel=4, strides=4, flail=.5)


def turning():
    """Shuffles round to its right at 90 degrees a second: the feet are planted in the world while the body turns."""
    rate, step = 90.0, .5; n = int(2 * step * 2 * FPS) + 1; t = np.arange(n) / FPS
    A = np.repeat(np.concatenate([np.atleast_1d(np.array(STAND[k], float)) for k in DEFAULT])[None], n, 0)
    for s, sg, off in (("l", 1, 0), ("r", -1, .5)):
        ph = (t / (2 * step) + off) % 1; dt = .62; on = ph < dt; sw = np.clip((ph - dt) / (1 - dt), 0, 1); sp = rate * 2 * step
        a = np.where(on, sp * (dt / 2 - ph) * -1, sp * dt / 2 - sp * dt * smooth(0, 1, sw))      # yaw of the foot in the body's space
        r = np.radians(a); x, y = sg * .125, .02
        A[:, SLICES[s + "f"]] = np.stack([x * np.cos(r) + y * np.sin(r), y * np.cos(r) - x * np.sin(r), .045 * np.sin(np.pi * sw) * ~on], 1)
        A[:, SLICES[s + "fr"]] = np.stack([9 * np.sin(np.pi * sw) * ~on, 0 * a, a + sg * 12], 1)
        A[:, SLICES["hip"].start] += sg * .02 * np.cos(2 * np.pi * (ph - dt / 2))
    add(A, hrot=np.array([0, 0, -6.0]), spine=np.array([0, 0, -9.0]), chest=np.array([0, 0, -8.0]), neck=np.array([0, 0, -10.0]), head=np.array([0, 4, -12.0]), lh=np.array([-.05, .12, .02]))
    add(A, head=periodic(n, 3, (2, 3, 3), 5), spine=periodic(n, 3, (1.5, 2, 1.5), 6))
    spring(A, ["lh", "rh"], 1.4, .35, True)
    clip("A_Z_Turn", A, loop=True, turn=rate)


turning()


# ------------------------------------------------------------------------------------------------------- one-shots
LATE = dict(head=.05, neck=.03, lw=.06, rw=.06, lc=.05, rc=.05)


def shot(name, table, seed=1, shake=1.0, hz=4.2, damp=.6, lag=None, **info):
    A = keys(table, lag=LATE if lag is None else lag); n = len(A)
    fade = np.minimum(np.arange(n) / 5, 1)[:, None] * np.minimum((n - 1 - np.arange(n)) / 5, 1)[:, None]
    q = lambda d, amp, s, lo=2, hi=7: periodic(n, d, np.array(amp) * shake, seed * 7 + s, lo, hi, False) * fade
    add(A, spine=q(3, (1.2, 1.2, 1.2), 1), chest=q(3, (1, 1, 1.2), 2), head=q(3, (2, 2.4, 2.4), 3), lh=q(3, (.008, .008, .008), 4), rh=q(3, (.008, .008, .008), 5))
    spring(A, ["head", "neck", "lw", "rw"], hz, damp, False)
    return clip(name, A, **info)


S = STAND
# Notices somebody: the head snaps round first, the body is dragged after it.
shot("A_Z_Alert_A", [(0, S), (.16, pose(S, head=(-20, -16, 20), neck=(-2, -8, 9), chest=(5, 0, 5))), (.42, pose(S, hrot=(10, 0, 0), spine=(6, 0, 3), chest=(-3, 0, 5), neck=(-4, 0, 4), head=(-15, 12, 6), lh=(.24, .30, -.80), rh=(-.24, .34, -.76), lsh=(7, 6), rsh=(9, 6), lc=48, rc=48)),
                    (.80, pose(S, hrot=(13, 0, 0), spine=(17, 0, 0), chest=(7, 0, 0), head=(-26, -8, 0), lh=(.20, .52, -.64), rh=(-.22, .56, -.60), lc=20, rc=20)), (1.25, pose(REACH, hip=S["hip"], lf=S["lf"], rf=S["rf"], lfr=S["lfr"], rfr=S["rfr"])), (1.5, S)], 1, 1.6)
shot("A_Z_Alert_B", [(0, HUNCH), (.22, pose(HUNCH, spine=(26, -5, -10), head=(-8, 22, -16))), (.5, pose(HUNCH, spine=(2, 4, 6), chest=(-6, 3, 8), neck=(-10, 5, 5), head=(-24, 14, 12), lh=(.30, .10, -.80), rh=(-.30, .16, -.78), lc=52, rc=52)),
                    (.95, pose(HUNCH, spine=(20, 0, 2), head=(-30, -12, 0), lh=(.16, .56, -.6), rh=(-.2, .42, -.72))), (1.45, S)], 2, 1.8)
# Scream: draws air, throws the chest open, empties itself forward.
IN = pose(S, hip=(0, -.03, -.03), hrot=(2, 0, 0), spine=(-4, 0, 0), chest=(-9, 0, 0), neck=(-8, 0, 0), head=(-12, 0, 0), lh=(.26, .02, -.86), rh=(-.26, .02, -.86), lsh=(12, -6), rsh=(12, -6), lc=20, rc=20)
OUT = pose(S, hip=(0, .05, -.13), hrot=(17, 0, 0), spine=(24, 0, 0), chest=(13, 0, 0), neck=(-6, 0, 0), head=(-36, 0, 0), lh=(.46, .12, -.74), rh=(-.46, .12, -.74), le=(.7, -.8, .2), re=(-.7, -.8, .2), lw=(-26, 0, 0), rw=(-26, 0, 0), lc=46, rc=46, lsh=(6, 10), rsh=(6, 10), lf=(.19, .12, 0), rf=(-.18, -.10, 0))
IN = pose(IN, lf=OUT["lf"], rf=OUT["rf"])
A = shot("A_Z_Scream", [(0, S), (.45, IN), (.62, IN), (.80, OUT), (1.25, pose(OUT, spine=(29, 3, 5), head=(-40, 5, 8))), (1.75, pose(OUT, spine=(26, -4, -6), head=(-36, -7, -9), hip=(0, .06, -.15))), (2.35, S)], 3, 1.5)
n = len(A); k = (smooth(.78, .86, np.arange(n) / FPS) * (1 - smooth(1.7, 1.95, np.arange(n) / FPS)))[:, None]
add(A, head=k * periodic(n, 3, (2.0, 1.6, 1.8), 8, 24, 40), chest=k * periodic(n, 3, (1.0, .8, .8), 9, 24, 40), lh=k * periodic(n, 3, (.012, .012, .012), 10, 22, 38), rh=k * periodic(n, 3, (.012, .012, .012), 11, 22, 38))

# --- attacks: a wind-up that can be read, a committed blow with the whole body behind it, a stumbling recovery
FW = dict(lf=(.15, .32, 0), rf=(-.13, -.24, .05), rfr=(24, 0, -22), rtoe=20)            # steps into it on the left foot
SW0 = pose(S, hip=(-.05, -.06, -.07), hrot=(2, -4, -20), spine=(4, -5, -16), chest=(2, -4, -20), neck=(0, 0, 18), head=(-10, 6, 24), rh=(-.62, -.28, .34), re=(-.7, -.8, .2), rw=(-30, 0, 0), rc=44, lh=(.18, .55, -.55), lc=22, rsh=(14, -14), lf=(.14, .09, .06), lfr=(-8, 0, 12))
SW1 = pose(S, hip=(.05, .16, -.13), hrot=(17, 3, 14), spine=(16, 3, 14), chest=(12, 4, 20), neck=(0, 0, -14), head=(-22, -5, -16), rh=(-.02, .92, -.02), re=(-.8, .2, .3), rw=(18, 0, 0), rc=40, lh=(.34, -.05, -.80), rsh=(4, 20), **FW)
SW2 = pose(SW1, hip=(.08, .19, -.17), hrot=(22, 6, 26), spine=(23, 7, 22), chest=(18, 6, 26), rh=(.42, .62, -.48), head=(-22, -12, -28), rc=24)
shot("A_Z_Attack_Swipe", [(0, S), (.42, SW0), (.62, pose(SW0, hrot=(0, -5, -24), chest=(0, -5, -24))), (.80, SW1), (.94, SW2), (1.18, pose(SW2, spine=(27, 5, 14), hrot=(20, 3, 14), rh=(.26, .40, -.80))), (1.75, S)], 4, impact=.80)
GR0 = pose(S, hip=(0, -.05, -.10), hrot=(5, 0, 0), spine=(4, 0, 0), chest=(-4, 0, 0), head=(-14, 0, 0), lh=(.44, .22, -.10), rh=(-.44, .22, -.02), le=(.9, -.6, -.2), re=(-.9, -.6, -.2), lw=(-30, 0, 0), rw=(-30, 0, 0), lc=16, rc=16, lsh=(12, -4), rsh=(12, -4), lf=(.14, .08, .05))
GR1 = pose(S, hip=(0, .22, -.16), hrot=(25, 0, 0), spine=(16, 0, 0), chest=(6, 0, 0), neck=(-4, 0, 0), head=(-30, 10, 0), lh=(.02, .93, -.02), rh=(-.02, .93, -.06), lc=14, rc=14, lsh=(4, 24), rsh=(4, 24), **FW)
GR2 = pose(GR1, hip=(0, .20, -.20), hrot=(29, 0, 0), spine=(24, 0, 5), chest=(14, 0, 5), head=(-24, -14, 5), lh=(.10, .52, -.22), rh=(-.10, .50, -.26), lc=58, rc=58)
shot("A_Z_Attack_Grab", [(0, S), (.40, GR0), (.58, GR0), (.80, GR1), (1.0, GR2), (1.3, pose(GR2, spine=(28, 4, -8), head=(-14, 16, -8), lh=(.14, .44, -.42), rh=(-.14, .40, -.46), lc=40, rc=40)), (1.9, S)], 5, impact=.80)
SM0 = pose(S, hip=(0, -.05, -.02), hrot=(-3, 3, 14), spine=(-8, 3, 8), chest=(-12, 3, 10), neck=(4, 0, -8), head=(-2, 0, -12), lh=(.28, .02, .84), le=(.8, -.6, .5), lw=(-20, 0, 0), lc=62, rh=(-.2, .42, -.6), lsh=(26, -4), rf=(-.12, .06, .06))
SM1 = pose(S, hip=(-.03, .17, -.19), hrot=(24, -3, -12), spine=(28, -4, -12), chest=(20, -4, -14), head=(-32, 4, 14), lh=(-.02, .86, -.22), le=(.9, .1, .2), lc=66, rh=(-.36, -.1, -.78), lsh=(0, 18), rf=(-.15, .30, 0), lf=(.13, -.22, .05), lfr=(24, 0, 20), ltoe=20)
shot("A_Z_Attack_Smash", [(0, S), (.46, SM0), (.66, pose(SM0, chest=(-15, 3, 12))), (.84, SM1), (1.02, pose(SM1, hip=(-.03, .17, -.24), spine=(34, -4, -14), lh=(-.12, .58, -.72))), (1.35, pose(SM1, spine=(26, 0, -6), lh=(.02, .42, -.84), lc=34)), (1.9, S)], 6, impact=.84)
BT0 = pose(S, hip=(0, -.07, -.05), hrot=(0, 0, 0), spine=(-3, 0, 0), chest=(-7, 0, 0), neck=(-16, 0, 0), head=(-18, 14, 0), lh=(.26, .48, -.40), rh=(-.26, .48, -.44), lc=30, rc=30, lf=(.14, .09, .04))
BT1 = pose(S, hip=(0, .25, -.17), hrot=(30, 0, 0), spine=(22, 0, 0), chest=(10, 0, 0), neck=(20, 0, 0), head=(-34, -6, 0), lh=(.20, .60, -.30), rh=(-.20, .60, -.34), lc=60, rc=60, lsh=(4, 18), rsh=(4, 18), **FW)
shot("A_Z_Attack_Bite", [(0, S), (.45, BT0), (.66, pose(BT0, neck=(-20, 0, 0))), (.86, BT1), (.98, pose(BT1, neck=(12, 8, 10), head=(-20, 12, 14))), (1.12, pose(BT1, neck=(14, -8, -10), head=(-22, -14, -14))), (1.85, S)], 7, impact=.86)

# --- hits: the bullet's push runs through the spine, a step catches it. Direction of the blow, not of the fall.
def hit(name, push, sec=.85, seed=1):
    (p, r, y), st = push, {}
    k = pose(S, hip=(S["hip"][0] + .0016 * r, .0028 * p, -.075), hrot=(6 + .35 * p, 2 + .3 * r, .25 * y), spine=(13 + .85 * p, -3 + .9 * r, 2 + .9 * y), chest=(12 + .7 * p, -2 + .7 * r, -3 + 1.0 * y),
             neck=(8 - .3 * p, 3 - .3 * r, 4), head=(-14 - .5 * p, 9 - .6 * r, 5 - .4 * y), lh=(.24, .14 - .006 * p, -.84), rh=(-.24, .20 - .006 * p, -.80), lsh=(8, 0), rsh=(8, 0), lc=8, rc=10)
    late = pose(k, spine=(13 + .3 * p, -3 + .3 * r, .3 * y), chest=(12 + .1 * p, 0, 0), head=(-6 + .5 * p, 9 + .5 * r, 5 + .5 * y), hip=(k["hip"][0], .0035 * p, -.095))
    shot(name, [(0, S), (.09, k), (.26, pose(k, chest=(12 + .5 * p, .5 * r, .6 * y))), (.46, late), (sec, S)], seed, hz=3.2, damp=.38)


hit("A_Z_Hit_Front", (-26, 2, 10), seed=1); hit("A_Z_Hit_Back", (24, -3, -8), seed=2); hit("A_Z_Hit_Left", (-6, -24, -16), seed=3); hit("A_Z_Hit_Right", (-6, 24, 16), seed=4)
shot("A_Z_Hit_Head", [(0, S), (.07, pose(S, neck=(-26, 5, 12), head=(-38, 12, 22), spine=(4, 0, 3), chest=(0, 0, 6), hip=(.01, -.03, -.05))), (.22, pose(S, neck=(-14, 6, 8), head=(-20, 16, 14), spine=(2, 0, 2), hip=(.01, -.06, -.08))), (.5, pose(S, neck=(22, -4, 0), head=(12, -12, -6), spine=(20, 0, 0))), (1.0, S)], 5, hz=2.8, damp=.35)


def stagger(name, sg, sec, dist, seed):
    """Heavy hit: thrown sg (-1 back, 1 forward), three catching steps, each later and shorter than the body needs."""
    B = sg * dist; F0 = {"l": S["lf"], "r": S["rf"]}
    a = lambda **k: pose(S, **k)
    x = -sg
    t = [(0, S),
         (.10, a(hip=(0, B * .06, -.05), hrot=(6 - x * 10, 2, 5), spine=(13 - x * 34, 0, 9), chest=(12 - x * 26, 0, 14), neck=(8 + x * 12, 0, 0), head=(-14 + x * 24, 9, -8), lh=(.36, .14 + x * .42, -.62), rh=(-.38, .2 + x * .40, -.58), lc=6, rc=8, lsh=(12, x * 8), rsh=(12, x * 8))),
         (.30, a(hip=(-.02, B * .30, -.10), hrot=(6 - x * 17, -3, 9), spine=(13 - x * 24, 3, 6), chest=(12 - x * 14, 3, 6), head=(-14 + x * 6, 12, 0), lh=(.55, .1 + x * .30, -.42), rh=(-.48, .2 + x * .3, -.5), rf=(-.14, F0["r"][1] + B * .52, .0), rfr=(8, 0, -28), lf=(.13, F0["l"][1], .03), lfr=(18 * sg, 0, 14))),
         (.52, a(hip=(.03, B * .64, -.15), hrot=(6 - x * 13, 5, -4), spine=(13 - x * 8, -5, -6), chest=(12, -4, -4), head=(4, -12, 0), lh=(.48, .3, -.5), rh=(-.52, .05, -.5), rf=(-.14, F0["r"][1] + B * .52, 0), lf=(.17, F0["l"][1] + B * .98, 0), lfr=(0, 0, 24))),
         (.76, a(hip=(-.03, B * .88, -.17), hrot=(12, -4, 4), spine=(26, 6, 5), chest=(18, 4, 4), head=(8, 10, 6), lh=(.3, .3, -.76), rh=(-.34, .34, -.7), rf=(-.16, F0["r"][1] + B * 1.08, 0), rfr=(0, 0, -34), lf=(.17, F0["l"][1] + B * .98, 0), lfr=(0, 0, 24))),
         (1.05, a(hip=(.02, B * 1.0, -.10), spine=(22, -4, 0), head=(2, -6, 0), rf=(-.13, F0["r"][1] + B * 1.05, 0), lf=(.14, F0["l"][1] + B * 1.0, 0), lfr=(0, 0, 18))),
         (sec, a(hip=(.015, B, -.045), lf=(.13, F0["l"][1] + B, 0), rf=(-.12, F0["r"][1] + B, 0)))]
    A = shot(name, t, seed, hz=3.0, damp=.4, travel=True)
    steps(A, sg)


def steps(A, sg=1):
    """A foot that travels leaves the ground: height and roll from its own speed."""
    for s in "lr":
        f = SLICES[s + "f"]; y = np.linalg.norm(np.gradient(A[:, f.start:f.start + 2], 1 / FPS, axis=0), axis=1)
        k = np.convolve(np.clip(y / 1.6, 0, 1), np.hanning(5) / np.hanning(5).sum(), "same")
        A[:, f.start + 2] += .055 * k; A[:, SLICES[s + "fr"].start] += 13 * k


stagger("A_Z_Stagger_Back", -1, 1.45, 1.0, 1); stagger("A_Z_Stagger_Front", 1, 1.55, 1.15, 2)

# ------------------------------------------------------------------------------------------------------- down and up
# On the ground: hips 9-13 cm above it. Positions are relative to where the clip starts.
ZG = -.93
BACK = pose(hip=(.02, -.72, ZG), hrot=(-88, 0, 6), spine=(4, 0, 0), chest=(-3, 3, 0), neck=(6, 0, 5), head=(2, 12, 24),
            lf=(.24, .12, -.045), rf=(-.20, .02, -.045), lfr=(-52, 0, 34), rfr=(-46, 0, -40), lk=(.5, 0, .1), rk=(-.9, 0, .1),
            lhw=1, rhw=1, lh=(.62, -1.02, .055), rh=(-.60, -1.42, .055), le=(.6, -.6, -.4), re=(-.6, -.6, -.3), lw=(-6, 0, 70), rw=(-6, 0, 60), lc=34, rc=30)
FRONT = pose(hip=(-.02, .74, ZG), hrot=(98, 0, -5), spine=(6, 0, 0), chest=(7, 0, 0), neck=(-12, 0, 8), head=(-22, 6, 52),
             lf=(.15, -.17, -.08), rf=(-.24, -.05, -.08), lfr=(130, 0, 14), rfr=(130, 0, -28), lk=(.3, 0, 0), rk=(-1.6, .2, 0),
             lhw=1, rhw=1, lh=(.36, 1.60, .05), rh=(-.52, 1.12, .05), le=(1, .1, .1), re=(-1, -.2, .1), lw=(0, 0, 0), rw=(0, 0, 0), lc=26, rc=32)
SIDE = pose(hip=(.56, -.06, -.89), hrot=(8, 88, 0), spine=(14, 5, 0), chest=(10, 8, 0), neck=(6, 10, 0), head=(4, 18, 0),
            lf=(.18, .24, -.02), rf=(.10, -.18, .07), lfr=(-6, 78, 0), rfr=(24, 74, 0), lk=(.1, .6, 0), rk=(-.1, .1, 0),
            lhw=1, rhw=1, lh=(1.02, .52, .05), rh=(.92, .46, .06), le=(.2, -.3, -.6), re=(-.6, -.8, .2), lc=30, rc=34)


def grounded(A, *spans):
    return A


def fall(name, table, seed, sec=None, **info):
    A = shot(name, table, seed, shake=.8, hz=3.4, damp=.42, travel=True, **info)
    steps(A)
    return A


air = dict(lhw=0, rhw=0)
# Backwards: hips go over the heels, seat, back, head (which bounces), arms last.
B1 = pose(S, hip=(0, -.07, -.05), hrot=(-12, 0, 4), spine=(-9, 0, 5), chest=(-10, 0, 8), neck=(16, 0, 0), head=(6, 6, 0), lh=(.42, .52, -.40), rh=(-.42, .56, -.34), lc=8, rc=8, lsh=(10, 0), rsh=(10, 0), lf=(.13, .05, 0), rf=(-.13, -.22, .03))
B2 = pose(B1, hip=(0, -.30, -.24), hrot=(-34, 3, 6), spine=(6, 0, 0), chest=(8, 0, 0), neck=(22, 0, 0), head=(12, 0, 0), lh=(.36, .64, -.10), rh=(-.46, .54, -.24), rf=(-.15, -.27, 0), lf=(.14, .10, 0), lfr=(-14, 0, 16))
B3 = pose(B2, hip=(.01, -.58, -.74), hrot=(-58, 2, 6), spine=(22, 0, 0), chest=(16, 0, 0), neck=(26, 0, 0), head=(16, 0, 0), lh=(.46, .50, .34), rh=(-.60, .36, .22), lf=(.18, .06, .02), rf=(-.17, -.16, 0), lfr=(-26, 0, 22))
B4 = pose(BACK, hip=(.02, -.69, ZG + .005), hrot=(-84, 0, 6), spine=(6, 0, 0), neck=(-4, 0, 3), head=(-14, 6, 10), lf=(.22, .10, .06), rf=(-.19, 0, .04), lh=(.70, -1.10, .34), rh=(-.70, -1.42, .38))
B5 = pose(BACK, neck=(12, 0, 4), head=(12, 8, 14), hip=(.02, -.71, ZG + .02), lh=(.64, -1.04, .07), rh=(-.62, -1.42, .08), lf=(.24, .12, -.02))
fall("A_Z_Fall_Back", [(0, S), (.13, B1), (.40, B2), (.66, B3), (.80, B4), (.93, B5), (1.12, BACK), (1.7, BACK)], 1, stun=.06)
# Forwards: the knees give, then it goes down flat without putting the hands out properly.
F1 = pose(S, hip=(0, .10, -.12), hrot=(16, 0, -3), spine=(26, 0, -4), chest=(20, 0, -6), neck=(-6, 0, 0), head=(-22, -6, 0), lh=(.34, -.10, -.80), rh=(-.36, -.16, -.76), lf=(.13, .05, 0), rf=(-.13, .20, .03))
F2 = pose(F1, hip=(0, .32, -.44), hrot=(34, 0, -4), spine=(26, 3, -3), chest=(12, 0, 0), head=(-16, 8, 0), lh=(.30, .44, -.66), rh=(-.34, .30, -.74), lf=(.13, -.02, .06), rf=(-.14, .10, .03), lfr=(38, 0, 10), rfr=(26, 0, -12), ltoe=30, rtoe=20)
F3 = pose(FRONT, hip=(-.01, .52, -.60), hrot=(58, 0, -5), spine=(10, 0, 0), chest=(4, 0, 0), neck=(-10, 0, 0), head=(-20, 4, 12), lhw=0, rhw=0, lh=(.20, .80, .10), rh=(-.34, .66, -.18), lf=(.14, -.15, -.02), rf=(-.18, -.06, -.02), lfr=(118, 0, 12), rfr=(108, 0, -20), ltoe=0, rtoe=0)
F4 = pose(FRONT, hip=(-.02, .72, ZG + .01), hrot=(94, 0, -5), neck=(-14, 0, 6), head=(-22, 4, 34), lf=(.15, -.17, .06), rf=(-.22, -.05, .05))
fall("A_Z_Fall_Front", [(0, S), (.18, F1), (.44, F2), (.68, F3), (.86, F4), (1.02, pose(FRONT, neck=(-2, 0, 8), head=(-4, 6, 48), hip=(-.02, .74, ZG + .012))), (1.2, FRONT), (1.75, FRONT)], 2, stun=.08)
# Sideways to its left over a leg that does not come along.
L1 = pose(S, hip=(.08, 0, -.06), hrot=(4, 12, -5), spine=(10, 15, 0), chest=(8, 12, 0), neck=(0, -14, 0), head=(-8, -16, 0), lh=(.42, .22, -.66), rh=(-.5, .14, -.42), rf=(-.10, -.06, .05))
L2 = pose(L1, hip=(.27, -.02, -.24), hrot=(6, 36, -4), spine=(12, 10, 0), chest=(10, 4, 0), neck=(0, -18, 0), head=(-6, -18, 0), lh=(.64, .34, -.40), rh=(-.5, .30, -.10), rf=(-.02, -.10, .05), lf=(.14, .06, 0), lfr=(0, 12, 14), rfr=(16, 14, -10))
L3 = pose(SIDE, hip=(.46, -.05, -.66), hrot=(7, 64, 0), spine=(14, 0, 0), chest=(10, -4, 0), neck=(0, -14, 0), head=(0, -14, 0), lhw=0, rhw=0, lh=(.50, .60, -.30), rh=(-.36, .60, .05), lf=(.16, .16, .0), rf=(.04, -.16, .10), lfr=(-4, 44, 6), rfr=(20, 46, 0))
L4 = pose(SIDE, hrot=(8, 85, 0), neck=(4, 20, 0), head=(4, 26, 0), rh=(.96, .50, .22), rf=(.10, -.18, .16))
fall("A_Z_Fall_Side", [(0, S), (.16, L1), (.44, L2), (.68, L3), (.84, L4), (1.02, pose(SIDE, neck=(4, 4, 0), head=(2, 10, 0))), (1.2, SIDE), (1.75, SIDE)], 3, stun=.07)

# --- shot down: every part of the body answers in its own way. Two frames of blow, then weight.
def mirrored(A):
    from rig import pack, unpack
    return np.array([pack(mirror(unpack(a))) for a in A])


def shift(c, dx, dy):
    """The same pose somewhere else on the ground."""
    c = dict(c)
    for k in ("hip", "lf", "rf"): c[k] = (c[k][0] + dx, c[k][1] + dy, c[k][2])
    for k in ("lh", "rh"):
        if c[k + "w"][0] >= 1: c[k] = (c[k][0] + dx, c[k][1] + dy, c[k][2])
    return c


def down(name, table, seed, hz=5.5):
    A = shot(name, table, seed, shake=.7, hz=hz, damp=.42, travel=True); steps(A); return A


F5 = pose(FRONT, neck=(-2, 0, 8), head=(-4, 6, 48), hip=(-.02, .74, ZG + .012))
# Head from the front: the skull goes first, the body hangs on it and drops like a plank, arms slack.
down("A_Z_Fall_Head", [(0, S), (.07, pose(S, neck=(-30, 6, 10), head=(-46, 12, 24), chest=(-2, 0, 8), spine=(2, 0, 5), hip=(.01, -.05, -.05), lh=(.22, .16, -.86), rh=(-.22, .24, -.84), lc=6, rc=6, lsh=(8, 0), rsh=(8, 0))),
                       (.24, pose(S, hip=(0, -.17, -.10), hrot=(-9, 0, 4), spine=(-14, 0, 4), chest=(-16, 0, 8), neck=(-20, 0, 6), head=(-30, 8, 16), lh=(.40, .34, -.62), rh=(-.38, .30, -.66), lc=8, rc=8, rf=(-.14, -.12, .03))),
                       (.46, pose(B2, hip=(.01, -.36, -.30), hrot=(-42, 2, 6), spine=(-8, 0, 2), chest=(-8, 0, 2), neck=(-8, 0, 0), head=(-12, 0, 8), lh=(.44, .30, -.52), rh=(-.48, .22, -.50))),
                       (.67, pose(B3, hip=(.02, -.63, -.76), hrot=(-70, 0, 6), spine=(4, 0, 0), chest=(0, 0, 0), neck=(6, 0, 0), head=(0, 0, 0), lh=(.66, .20, -.10), rh=(-.70, .14, -.04))), (.80, B4), (.93, B5), (1.12, BACK), (1.70, BACK)], 21, 7)
# Head from behind: chin on the chest, then flat on the face; the hands never come.
down("A_Z_Fall_HeadB", [(0, S), (.07, pose(S, neck=(28, -4, 0), head=(26, -6, -8), chest=(18, 0, -4), spine=(16, 0, -2), hip=(0, .05, -.06), lh=(.20, -.04, -.90), rh=(-.20, 0, -.88), lc=8, rc=8)),
                        (.28, pose(F1, hip=(0, .20, -.20), hrot=(22, 0, -3), spine=(24, 0, -3), chest=(20, 0, -4), neck=(18, 0, 0), head=(16, -4, 0), lh=(.22, -.34, -.76), rh=(-.24, -.38, -.72), rf=(-.13, .16, .03))),
                        (.52, pose(F2, hip=(0, .44, -.46), hrot=(46, 0, -4), neck=(4, 0, 0), head=(2, 0, 0), lh=(.26, -.24, -.78), rh=(-.28, -.20, -.78))), (.72, pose(F3, lh=(.24, .20, -.60), rh=(-.30, .10, -.60))), (.87, F4), (1.02, F5), (1.22, FRONT), (1.80, FRONT)], 22, 7)
# Belly: folds over it, both hands on the hole, knees, then over.
HOLD = dict(lh=(-.02, .34, -.50), rh=(.03, .30, -.56), le=(.34, -.55, -.8), re=(-.34, -.55, -.8), lsh=(-4, 14), rsh=(-4, 14), lc=52, rc=52)
KN = pose(pose(KNEEL, hip=(0, .06, -.55), hrot=(4, 0, 0), lf=(.13, -.40, -.09), rf=(-.13, -.44, -.09), lhw=0, rhw=0, lw=(20, 0, 0), rw=(20, 0, 0)), hrot=(12, 0, 0), spine=(34, 4, 0), chest=(26, 2, 0), neck=(14, 0, 0), head=(8, 8, 0), **HOLD)
down("A_Z_Fall_Gut", [(0, S), (.08, pose(S, hip=(0, -.17, -.12), hrot=(24, 0, 2), spine=(36, 0, 3), chest=(20, 0, 2), neck=(2, 0, 0), head=(-30, 4, 6), lh=(.20, .52, -.56), rh=(-.20, .56, -.52), lc=10, rc=10, lsh=(4, 12), rsh=(4, 12))),
                      (.32, pose(S, hip=(0, -.22, -.18), hrot=(30, 2, 0), spine=(36, 2, 0), chest=(24, 0, 0), neck=(6, 0, 0), head=(4, 6, 4), lf=(.15, .05, 0), rf=(-.14, -.24, 0), **HOLD)),
                      (.62, pose(S, hip=(0, -.08, -.34), hrot=(20, 0, 0), spine=(34, 3, 0), chest=(24, 0, 0), neck=(10, 0, 0), head=(8, 8, 0), lf=(.13, -.12, .05), rf=(-.12, -.24, .06), lfr=(34, 0, 10), rfr=(36, 0, -14), ltoe=30, rtoe=30, **HOLD)),
                      (.88, KN), (1.20, pose(KN, spine=(40, 7, 3), head=(16, 12, 4), hrot=(16, 2, 0))),
                      (1.48, pose(FRONT, hip=(-.01, .42, -.62), hrot=(50, 2, -3), spine=(18, 2, 0), chest=(12, 0, 0), neck=(2, 0, 4), head=(-6, 8, 20), lhw=0, rhw=0, lh=(.12, .34, -.70), rh=(-.12, .30, -.72), lf=(.14, -.30, -.08), rf=(-.17, -.30, -.08), lfr=(130, 0, 10), rfr=(130, 0, -16))),
                      (1.68, pose(F4, lf=(.15, -.17, -.04), rf=(-.22, -.05, -.04))), (1.82, F5), (2.0, FRONT), (2.58, FRONT)], 23, 4.5)
# Chest: the ribs cave in, two steps backwards that come too late, down on its back.
down("A_Z_Fall_Chest", [(0, S), (.07, pose(S, hip=(0, -.11, -.06), hrot=(-4, 0, 4), spine=(0, 0, 6), chest=(26, 0, 8), neck=(12, 0, 0), head=(-2, 6, 0), lh=(.30, .50, -.56), rh=(-.30, .54, -.52), lsh=(6, 22), rsh=(6, 22), lc=6, rc=6)),
                        (.26, pose(S, hip=(0, -.36, -.10), hrot=(-10, 0, 6), spine=(-2, 0, 4), chest=(8, 0, 4), neck=(12, 0, 0), head=(4, 6, 0), lh=(.52, .42, -.34), rh=(-.52, .40, -.36), lc=8, rc=8, rf=(-.15, -.54, 0), lf=(.13, .02, .02))),
                        (.50, pose(S, hip=(.02, -.72, -.16), hrot=(-14, 3, 2), spine=(6, -3, 0), chest=(8, 0, 0), neck=(12, 0, 0), head=(6, -6, 0), lh=(.56, .28, -.30), rh=(-.60, .22, -.28), lc=10, rc=10, rf=(-.15, -.60, 0), lf=(.16, -.70, 0))),
                        (.74, shift(B2, 0, -.72)), (.97, shift(B3, 0, -.72)), (1.10, shift(B4, 0, -.72)), (1.23, shift(B5, 0, -.72)), (1.42, shift(BACK, 0, -.72)), (2.04, shift(BACK, 0, -.72))], 24)
# From behind: bent like a bow, stumbles after its own chest, knees, face.
down("A_Z_Fall_Spine", [(0, S), (.07, pose(S, hip=(0, .13, -.05), hrot=(-4, 0, 0), spine=(-14, 0, 0), chest=(-20, 0, -4), neck=(-14, 0, 0), head=(-26, 6, 4), lh=(.50, -.30, -.44), rh=(-.50, -.26, -.42), lsh=(10, -18), rsh=(10, -18), lc=4, rc=4)),
                        (.28, pose(S, hip=(0, .36, -.10), hrot=(10, 0, -3), spine=(2, 0, 0), chest=(-10, 0, 0), neck=(-6, 0, 0), head=(-20, 0, 0), lh=(.56, 0, -.36), rh=(-.56, .06, -.34), lc=6, rc=6, rf=(-.13, .44, 0), lfr=(24, 0, 12), ltoe=16)),
                        (.54, pose(S, hip=(0, .66, -.22), hrot=(26, 0, -3), spine=(20, 0, 0), chest=(8, 0, 0), head=(-18, 0, 0), lh=(.40, .36, -.62), rh=(-.42, .30, -.62), lc=14, rc=14, rf=(-.13, .46, 0), rfr=(20, 0, -14), lf=(.13, .52, .03))),
                        (.78, shift(F2, 0, .42)), (1.0, shift(F3, 0, .42)), (1.16, shift(F4, 0, .42)), (1.31, shift(F5, 0, .42)), (1.5, shift(FRONT, 0, .42)), (2.08, shift(FRONT, 0, .42))], 25)
# A boot in the stomach: off its feet, lands on its back a good step further, slides.
down("A_Z_Fall_Kick", [(0, S), (.08, pose(S, hip=(0, -.24, -.09), hrot=(8, 0, 0), spine=(32, 0, 0), chest=(20, 0, 0), neck=(-2, 0, 0), head=(-4, 0, 0), lh=(.22, .80, -.26), rh=(-.24, .82, -.22), lc=6, rc=6, lsh=(4, 22), rsh=(4, 22), lfr=(-14, 0, 14), rfr=(-14, 0, -18))),
                       (.24, pose(S, hip=(0, -.74, -.12), hrot=(-24, 0, 3), spine=(28, 0, 0), chest=(16, 0, 0), neck=(8, 0, 0), head=(6, 0, 0), lh=(.30, .74, 0), rh=(-.34, .72, .05), lc=8, rc=8, lf=(.14, -.20, .16), lfr=(-26, 0, 14), rf=(-.14, -.32, .12), rfr=(-20, 0, -18))),
                       (.42, pose(S, hip=(0, -1.18, -.50), hrot=(-52, 0, 5), spine=(22, 0, 0), chest=(14, 0, 0), neck=(18, 0, 0), head=(12, 0, 0), lh=(.62, .40, .10), rh=(-.64, .34, .14), lc=10, rc=10, lf=(.18, -.54, .22), lfr=(-34, 0, 20), rf=(-.18, -.66, .18), rfr=(-30, 0, -24))),
                       (.57, pose(shift(B4, 0, -.74), hrot=(-78, 0, 6), lf=(.22, -.62, .24), rf=(-.19, -.72, .20))), (.72, pose(shift(B5, 0, -.88), lf=(.23, -.72, .04), rf=(-.20, -.84, .03))), (.95, shift(BACK, 0, -.95)), (1.52, shift(BACK, 0, -.95))], 26)


def shoulder(name, mir, seed):
    """Left shoulder shot: it is torn round, the feet follow half a turn late, over backwards."""
    m = mirror if mir else (lambda c: c)
    down(name, [(0, S), (.07, m(pose(S, hip=(0, -.05, -.05), hrot=(2, 0, 14), spine=(4, -4, 22), chest=(0, -4, 32), neck=(-6, 0, -12), head=(-10, 6, -20), lh=(.50, -.42, -.50), lsh=(6, -22), lc=6, rh=(-.12, .42, -.72), rsh=(4, 12), rc=10))),
                (.27, m(pose(S, hip=(.02, -.18, -.11), hrot=(-2, 0, 42), spine=(2, -4, 24), chest=(-4, 0, 28), neck=(-4, 0, -14), head=(-8, 0, -18), lh=(.58, -.34, -.34), lsh=(8, -18), lc=8, rh=(-.20, .60, -.50), rc=12, lf=(.17, -.22, 0), lfr=(0, 0, 44), rf=(-.06, .10, .02), rfr=(12, 0, 8)))),
                (.50, m(pose(S, hip=(.05, -.38, -.28), hrot=(-24, 4, 34), spine=(2, 0, 14), chest=(0, 0, 12), neck=(10, 0, -6), head=(4, 0, -8), lh=(.66, -.10, -.10), lc=10, rh=(-.42, .50, -.28), rc=12, lf=(.20, -.24, 0), lfr=(-6, 0, 36), rf=(-.12, -.02, .03), rfr=(-6, 0, -4)))),
                (.72, m(pose(B3, hip=(.02, -.60, -.75), hrot=(-60, 3, 20), lf=(.21, -.04, .02), rf=(-.16, -.04, .02)))), (.85, B4), (.98, B5), (1.16, BACK), (1.76, BACK)], seed)


shoulder("A_Z_Fall_ShoulderL", False, 27); shoulder("A_Z_Fall_ShoulderR", True, 28)
# A leg is gone from under it: down on that knee, reaches for the ground, over on that side.
A = down("A_Z_Fall_LegL", [(0, S), (.07, pose(S, hip=(.03, .02, -.13), hrot=(10, 8, -8), spine=(18, 6, -4), chest=(10, 4, -6), neck=(0, -6, 0), head=(-8, -10, 0), lf=(.15, -.24, .05), lfr=(36, 0, 14), ltoe=20, lh=(.36, .30, -.66), rh=(-.44, .16, -.58), lc=8, rc=8)),
                           (.28, pose(S, hip=(.10, .02, -.36), hrot=(16, 16, -10), spine=(24, 10, -4), chest=(14, 6, 0), neck=(-4, -8, 0), head=(-14, -10, 0), lf=(.15, -.36, .02), lfr=(80, 0, 14), ltoe=20, rf=(-.12, .12, 0), rfr=(0, 0, -18), lh=(.40, .46, -.60), rh=(-.50, .26, -.42), lc=8, rc=10)),
                           (.52, pose(S, hip=(.17, .02, -.55), hrot=(14, 24, -6), spine=(22, 8, -2), chest=(14, 4, 0), neck=(4, -8, 0), head=(-6, -12, 0), lf=(.18, -.40, -.07), lfr=(118, 0, 12), rf=(-.10, .16, 0), rfr=(0, 4, -16), lh=(.46, .52, -.62), rh=(-.52, .30, -.30), lc=6, rc=14, lw=(-30, 0, 0))),
                           (.76, pose(L3, hip=(.40, -.02, -.72), hrot=(9, 58, 0), lf=(.24, -.10, -.02), lfr=(60, 40, 6), rf=(.0, .02, .10))), (.93, L4), (1.10, pose(SIDE, neck=(4, 4, 0), head=(2, 10, 0))), (1.28, SIDE), (1.82, SIDE)], 29)
clip("A_Z_Fall_LegR", mirrored(A), travel=True); clip("A_Z_Fall_SideR", mirrored(CLIPS["A_Z_Fall_Side"][0]), travel=True)

# Deaths: slower than a fall, the life goes out of it on the way down.
K1 = pose(S, hip=(0, .05, -.30), hrot=(8, 0, 0), spine=(18, 4, 0), chest=(16, 3, 0), neck=(16, 0, 0), head=(12, 10, 0), lf=(.13, -.03, .05), rf=(-.12, -.10, .06), lfr=(34, 0, 10), rfr=(36, 0, -14), ltoe=30, rtoe=30, lh=(.14, .10, -.94), rh=(-.13, .14, -.93))
K2 = pose(KNEEL, hip=(0, .06, -.55), hrot=(4, 0, 0), spine=(20, 6, 0), chest=(18, 4, 0), neck=(20, 0, 0), head=(16, 12, 0), lf=(.13, -.40, -.09), rf=(-.13, -.44, -.09), lhw=0, rhw=0, lh=(.12, .16, -.92), rh=(-.12, .16, -.92), le=(.25, -1, -.35), re=(-.25, -1, -.35), lw=(20, 0, 0), rw=(20, 0, 0))
shot("A_Z_Death_Front", [(0, S), (.22, pose(S, hip=(0, .0, -.08), spine=(4, 3, 6), chest=(2, 2, 6), neck=(-6, 0, 0), head=(-26, 10, 8))), (.70, K1), (.98, K2), (1.45, pose(K2, hip=(0, .06, -.555), spine=(26, 9, 2), head=(20, 18, 4))),
                         (1.80, pose(FRONT, hip=(-.01, .42, -.62), hrot=(48, 2, -3), spine=(16, 2, 0), chest=(10, 0, 0), neck=(4, 0, 4), head=(-4, 8, 20), lhw=0, rhw=0, lh=(.14, .30, -.86), rh=(-.16, .24, -.88), lf=(.14, -.30, -.08), rf=(-.17, -.30, -.08), lfr=(130, 0, 10), rfr=(130, 0, -16))),
                         (2.06, pose(F4, lf=(.15, -.17, -.04), rf=(-.22, -.05, -.04))), (2.22, pose(FRONT, neck=(-2, 0, 8), head=(-4, 6, 48))), (2.4, FRONT), (3.0, FRONT)], 8, shake=.6, hz=2.8, damp=.45)
shot("A_Z_Death_Back", [(0, S), (.12, pose(B1, hrot=(-6, 0, 4))), (.45, pose(B1, hip=(.02, -.22, -.13), spine=(8, -6, -6), chest=(10, -4, -8), neck=(14, 0, 0), head=(10, -8, 0), lh=(.3, .2, -.78), rh=(-.34, .16, -.74), rf=(-.15, -.34, 0), lf=(.14, .02, .0))),
                        (.80, pose(B2, hip=(.02, -.44, -.26), rf=(-.15, -.36, 0), lh=(.5, .26, -.4), rh=(-.52, .2, -.36))), (1.08, B3), (1.23, B4), (1.38, B5), (1.6, BACK), (2.4, BACK)], 9, shake=.6, hz=2.8, damp=.45)
steps(CLIPS["A_Z_Death_Back"][0])


def up(name, table, seed):
    A = shot(name, table, seed, shake=1.3, hz=3.0, damp=.55, travel=True)
    # Ends on its feet: idle stance at the place it got up.
    return A


# Up from its back: jerks, rolls over its left side onto hands and knees, one foot, up.
b = shift(BACK, 0, .72)                                  # clips start with the hips at the origin's line
sit = pose(hip=(.02, .0, -.90), hrot=(-34, 6, 12), spine=(30, 6, 10), chest=(22, 4, 8), neck=(10, 0, 0), head=(-8, 10, 10), lf=(.26, .82, -.03), rf=(-.20, .60, -.02), lfr=(-30, 0, 30), rfr=(-10, 0, -14), lk=(.6, 0, .6), rk=(-.3, 0, 1),
           lhw=1, rhw=1, lh=(.44, -.22, .05), rh=(-.05, .42, .45), le=(.8, -.8, 0), re=(-.8, -.6, 0), lw=(-60, 0, 0), rw=(10, 0, 0), lc=8, rc=34)
roll = pose(hip=(.12, .14, -.66), hrot=(34, 20, 30), spine=(20, 6, 12), chest=(14, 4, 12), neck=(-4, 0, 0), head=(-20, 10, 10), lf=(.16, -.22, -.03), rf=(-.22, .20, 0), lfr=(70, 0, 20), rfr=(10, 0, -10), ltoe=-34, lk=(.3, 0, -1.4), rk=(-.35, 0, .3),
            lhw=1, rhw=1, lh=(.44, .42, .06), rh=(.10, .64, .06), le=(.8, -.5, .2), re=(-.8, -.5, .2), lw=(-55, 0, 0), rw=(-55, 0, 0), lc=6, rc=6)
knee = pose(hip=(.05, .12, -.47), hrot=(34, 4, 10), spine=(30, 0, 4), chest=(20, 0, 0), neck=(4, 0, 0), head=(-12, 10, 0), lf=(.14, -.26, -.02), rf=(-.15, .30, 0), lfr=(62, 0, 10), rfr=(0, 0, -14), ltoe=20, lk=(.2, 0, -.7), rk=(-.35, 0, .2),
            lhw=1, rhw=1, lh=(.28, .56, .22), rh=(-.16, .42, .50), le=(.7, -.7, 0), re=(-.8, -.4, .2), lw=(-20, 0, 0), rw=(-20, 0, 0), lc=20, rc=30)
rise = pose(S, hip=(-.02, .16, -.20), hrot=(26, -3, 0), spine=(34, -3, -4), chest=(22, -3, 0), neck=(12, 0, 0), head=(8, -10, 0), lf=(.14, .04, .03), rf=(-.15, .30, 0), lfr=(16, 0, 12), rfr=(0, 0, -16), lh=(.14, .24, -.86), rh=(-.16, .28, -.84))
end = lambda dy: pose(S, hip=(S["hip"][0], dy, S["hip"][2]), lf=(S["lf"][0], S["lf"][1] + dy, 0), rf=(S["rf"][0], S["rf"][1] + dy, 0))
A = up("A_Z_GetUp_Back", [(0, b), (.35, pose(b, chest=(5, 0, 0), head=(-4, -14, -18), rf=(-.20, .60, -.02), rfr=(-20, 0, -20), rk=(-.3, 0, 1))), (.62, pose(b, spine=(16, 4, 6), chest=(16, 0, 8), neck=(18, 0, 0), head=(6, 0, 0), rf=(-.20, .60, -.02), rfr=(-10, 0, -16), rk=(-.3, 0, 1), lh=(.5, -.28, .05), rh=(-.42, -.1, .30))),
                          (1.05, sit), (1.3, pose(sit, head=(6, -14, -6))), (1.75, roll), (2.2, knee), (2.45, knee), (2.95, rise), (3.3, pose(rise, hip=(.02, .20, -.12), spine=(24, 5, 4), head=(-2, 16, 6), lf=(.13, .24, 0), lfr=(0, 0, 14))), (3.8, end(.22))], 11)
A = steps(A)
# Up from its front: drags the hands in, pushes the chest off the ground, gathers the legs.
f = shift(FRONT, 0, -.74)
push = pose(hip=(-.01, -.06, -.80), hrot=(62, 0, -3), spine=(-16, 0, 0), chest=(-12, 0, 0), neck=(-4, 0, 0), head=(8, 10, 8), lf=(.15, -.88, -.08), rf=(-.22, -.76, -.08), lfr=(130, 0, 8), rfr=(130, 0, -20), lk=(.3, 0, -.6), rk=(-.8, 0, -.4),
            lhw=1, rhw=1, lh=(.27, .50, .055), rh=(-.27, .46, .055), le=(.9, -.6, .2), re=(-.9, -.6, .2), lw=(-62, 0, 0), rw=(-62, 0, 0), lc=6, rc=6)
fours = pose(push, hip=(0, -.24, -.55), hrot=(70, 0, 0), spine=(4, 0, 0), chest=(4, 0, 0), neck=(8, 0, 0), head=(6, -10, 0), lf=(.13, -.76, -.09), rf=(-.13, -.72, -.09), lfr=(130, 0, 6), rfr=(130, 0, -6), lk=(.2, 0, -1.8), rk=(-.2, 0, -1.8))
half = shift(pose(knee), -.02, -.24)
A = up("A_Z_GetUp_Front", [(0, f), (.4, pose(f, lh=(.40, .52, .05), rh=(-.36, .44, .05), head=(-16, 0, 20))), (.75, pose(push, hip=(-.01, .0, ZG + .02), hrot=(92, 0, -4), spine=(-4, 0, 0), chest=(-8, 0, 0), lf=(.15, -.90, -.08), rf=(-.22, -.78, -.08))), (1.15, push), (1.4, pose(push, head=(18, -12, 0))), (1.8, fours), (2.3, half), (2.5, half),
                           (2.95, shift(rise, 0, -.24)), (3.25, shift(pose(rise, hip=(.02, .20, -.12), spine=(24, 5, 4), head=(-2, 16, 6), lf=(.13, .24, 0), lfr=(0, 0, 14)), 0, -.24)), (3.7, end(-.02))], 12)
steps(A)
sd = shift(SIDE, -.56, .06)
elbow = pose(hip=(.0, .02, -.83), hrot=(24, 58, 6), spine=(16, -16, 0), chest=(12, -14, 6), neck=(0, -14, 0), head=(-10, -10, 0), lf=(-.36, .24, -.01), rf=(-.40, -.10, .05), lfr=(10, 60, 6), rfr=(30, 40, 0), lk=(.1, .6, 0), rk=(-.1, .5, .2),
             lhw=1, rhw=1, lh=(.52, .36, .055), rh=(.26, .56, .055), le=(.6, -.8, 0), re=(-.8, -.5, .2), lw=(-50, 0, 0), rw=(-55, 0, 0), lc=6, rc=6)
A = up("A_Z_GetUp_Side", [(0, sd), (.4, pose(sd, head=(10, -4, 14), rh=(.34, .60, .06))), (.95, elbow), (1.2, pose(elbow, head=(8, 6, -6))), (1.65, shift(roll, -.14, -.02)), (2.1, shift(knee, -.08, -.05)), (2.3, shift(knee, -.08, -.05)), (2.8, shift(rise, 0, -.05)),
                          (3.1, shift(pose(rise, hip=(.02, .20, -.12), spine=(24, 5, 4), head=(-2, 16, 6), lf=(.13, .24, 0), lfr=(0, 0, 14)), 0, -.05)), (3.6, end(.17))], 13)
steps(A)
clip("A_Z_GetUp_SideR", mirrored(CLIPS["A_Z_GetUp_Side"][0]), travel=True)
clip("A_Z_TurnL", mirrored(CLIPS["A_Z_Turn"][0]), **CLIPS["A_Z_Turn"][1])
