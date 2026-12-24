"""
LAST EXIT - Chinatown: neon, shop boards, posters and lit windows (Pillow). python3 ct_textures.py <out_dir>

Every name is made of ordinary trade words (tea house, pharmacy, noodles, video rental ...): no real shops, no brands.
T_CT_Neon     4096 x 4096  upper half: 8 blade signs 1:4, lower half: 16 boards 2:1. Light only, black = dark metal.
T_CT_Signs    2048 x 2048  2 x 8 painted light boxes 4:1 (layout of kit.sign); the last row is the hotel board.
T_CT_Posters  2048 x 2048  4 x 4 bills
T_CT_Shop     2048 x 1024  4 shop windows seen from the street, light
T_CT_Rooms    2048 x 1024  8 x 4 flat windows at night, light
"""
import os
import random
import sys

import numpy as np
try:
    import cv2
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
except ImportError:      # Blender's Python: only the tables below are needed there
    cv2 = None

OUT = sys.argv[1] if len(sys.argv) > 1 else "."
CJK = "/usr/share/fonts/opentype/noto/NotoSansCJK-%s.ttc"
SERIF = "/usr/share/fonts/opentype/noto/NotoSerifCJK-Bold.ttc"
LAT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
C = {"red": (255, 38, 30), "pink": (255, 60, 150), "cyan": (40, 220, 255), "green": (50, 255, 120), "yellow": (255, 196, 40), "white": (255, 232, 205), "blue": (60, 110, 255), "orange": (255, 110, 26), "violet": (170, 80, 255)}

# (characters, small English line, colour of the characters, colour of the frame)
BLADES = [("大茶樓", "TEA HOUSE", "red", "yellow"), ("麻雀館", "MAHJONG", "green", "red"), ("金龍酒店", "HOTEL", "pink", "cyan"), ("海鮮酒家", "SEAFOOD", "cyan", "pink"),
          ("中藥行", "HERBS", "green", "yellow"), ("卡拉OK", "KARAOKE", "violet", "cyan"), ("燒臘飯店", "ROAST DUCK", "orange", "red"), ("錄影帶", "VIDEO", "blue", "pink")]
BOARDS = [("點心", "DIM SUM", "yellow", "red"), ("粉麵", "NOODLES", "red", "yellow"), ("押", "PAWN SHOP", "red", "green"), ("電子遊戲", "ARCADE", "cyan", "violet"), ("髮廊", "HAIR SALON", "pink", "cyan"), ("鐘錶", "WATCHES", "white", "blue"),
          ("藥房", "PHARMACY", "green", "green"), ("餅店", "BAKERY", "orange", "yellow"), ("唱片", "RECORDS", "violet", "pink"), ("跌打", "BONE SETTER", "white", "red"), ("酒吧", "BAR", "pink", "blue"), ("宵夜", "OPEN LATE", "red", "cyan"),
          ("冰室", "ICE CAFE", "cyan", "white"), ("旅館", "ROOMS", "yellow", "pink"), ("雀鳥", "PET BIRDS", "green", "cyan"), ("魚市場", "FISH MARKET", "blue", "cyan")]
SHOPS = [("福記茶樓", "TEA HOUSE", 0), ("大利五金", "HARDWARE", 1), ("新華書局", "BOOKS", 2), ("明記理髮", "BARBER", 3), ("永昌肉店", "BUTCHER", 0), ("快捷修理", "AUTO REPAIR", 4), ("香香咖啡", "COFFEE", 5), ("巧手裁縫", "TAILOR", 2),
         ("老街當舖", "PAWN SHOP", 1), ("甜甜餅家", "BAKERY", 4), ("百草藥行", "PHARMACY", 3), ("街角雜貨", "GROCERY", 0), ("南北貨行", "DRY GOODS", 5), ("聲寶電器", "RADIO TV", 2), ("金龍大酒店", "GOLDEN DRAGON HOTEL", 0)]
SHOPS[2], SHOPS[13] = ("街坊書局", "BOOKS", 2), ("大眾電器", "RADIO TV", 2)
PAL = [((176, 18, 20), (255, 214, 70)), ((250, 206, 60), (170, 20, 20)), ((238, 236, 226), (180, 20, 24)), ((14, 98, 62), (250, 240, 214)), ((255, 240, 205), (20, 70, 130)), ((24, 60, 140), (255, 236, 200))]


def fit(d, text, path, w, h, idx=3):
    s = int(h * 1.3)
    while True:
        f = ImageFont.truetype(path, s, index=idx) if path.endswith("ttc") else ImageFont.truetype(path, s)
        b = d.textbbox((0, 0), text, font=f)
        if b[2] - b[0] <= w and b[3] - b[1] <= h:
            return f, b
        s = int(s * .95)


def tube(mask, colour, core=.62):
    """mask: 0..255 outline of the glass tube -> glowing line: white-hot core, colour, halo."""
    m = np.asarray(mask).astype(np.float32) / 255
    c = np.array(colour, np.float32) / 255
    halo = cv2.GaussianBlur(m, (0, 0), 13) * .42 + cv2.GaussianBlur(m, (0, 0), 34) * .34
    hot = cv2.GaussianBlur(m, (0, 0), 1.2)
    out = c * (m[..., None] + halo[..., None]) + (1 - c) * (hot ** 3)[..., None] * core
    return out


def outline(size, draw, width):
    im = Image.new("L", size, 0)
    draw(ImageDraw.Draw(im), 255)
    a = np.asarray(im)
    k = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (width * 2 + 1,) * 2)
    return cv2.GaussianBlur(cv2.subtract(cv2.dilate(a, np.ones((3, 3), np.uint8)), cv2.erode(a, k)), (0, 0), 1.0)


def neon():
    A = np.zeros((4096, 4096, 3), np.float32)
    for i, (zh, en, c1, c2) in enumerate(BLADES):
        w, h = 512, 2048
        cell = np.zeros((h, w, 3), np.float32)
        n = len(zh.replace("OK", "@"))
        chars = [("OK" if q == "@" else q) for q in zh.replace("OK", "@")]
        ch = (h - 420) / n

        def glyphs(d, v):
            for k, q in enumerate(chars):
                f, b = fit(d, q, CJK % "Black", 370, min(ch * .84, 370))
                d.text((w / 2 - (b[0] + b[2]) / 2, 110 + ch * (k + .5) - (b[1] + b[3]) / 2), q, font=f, fill=v)
        # the characters are filled with light (face-lit letters) and carry a tube round them
        fill = Image.new("L", (w, h), 0); glyphs(ImageDraw.Draw(fill), 255)
        cell += np.asarray(fill).astype(np.float32)[..., None] / 255 * np.array(C[c1], np.float32) / 255 * .50
        cell += tube(outline((w, h), glyphs, 9), C[c1])

        def frame(d, v):
            d.rounded_rectangle((26, 26, w - 27, h - 27), 60, outline=v, width=11)
        def frame2(d, v):
            d.rounded_rectangle((52, 52, w - 53, h - 53), 44, outline=v, width=7)
        for fn, c in ((frame, c2), (frame2, c1 if i % 2 else c2)):
            im = Image.new("L", (w, h), 0); fn(ImageDraw.Draw(im), 255); cell += tube(im, C[c], .5)
        im = Image.new("L", (w, h), 0); d = ImageDraw.Draw(im); f, b = fit(d, en, LAT, 380, 92)
        d.text((w / 2 - (b[0] + b[2]) / 2, h - 205 - (b[1] + b[3]) / 2), en, font=f, fill=255); d.line((90, h - 290, w - 90, h - 290), fill=255, width=8)
        cell += tube(im, C[c2])
        A[0:h, i * w:(i + 1) * w] = cell
    for i, (zh, en, c1, c2) in enumerate(BOARDS):
        w, h = 1024, 512
        cell = np.zeros((h, w, 3), np.float32)

        def glyphs(d, v):
            f, b = fit(d, zh, SERIF if i % 3 == 0 else CJK % "Black", 860, 250)
            d.text((w / 2 - (b[0] + b[2]) / 2, 196 - (b[1] + b[3]) / 2), zh, font=f, fill=v)
        fill = Image.new("L", (w, h), 0); glyphs(ImageDraw.Draw(fill), 255)
        cell += np.asarray(fill).astype(np.float32)[..., None] / 255 * np.array(C[c1], np.float32) / 255 * .42
        cell += tube(outline((w, h), glyphs, 7), C[c1])
        im = Image.new("L", (w, h), 0); d = ImageDraw.Draw(im); f, b = fit(d, en, LAT, 820, 80)
        d.text((w / 2 - (b[0] + b[2]) / 2, 412 - (b[1] + b[3]) / 2), en, font=f, fill=255); cell += tube(im, C[c2])
        im = Image.new("L", (w, h), 0); d = ImageDraw.Draw(im)
        if i % 4 == 1:                                      # running bulbs instead of a tube
            for x in range(40, w - 20, 44):
                for y in (30, h - 30): d.ellipse((x - 9, y - 9, x + 9, y + 9), fill=255)
            for y in range(74, h - 60, 44):
                for x in (30, w - 30): d.ellipse((x - 9, y - 9, x + 9, y + 9), fill=255)
        else:
            d.rounded_rectangle((24, 24, w - 25, h - 25), 50, outline=255, width=10)
        cell += tube(im, C[c2], .5)
        x, y = (i % 4) * w, 2048 + (i // 4) * h
        A[y:y + h, x:x + w] = cell
    A = 1 - np.exp(-A * 1.55)
    cv2.imwrite(os.path.join(OUT, "T_CT_Neon.png"), (A[..., ::-1] * 255).clip(0, 255).astype(np.uint8))


def grime(n, seed):
    g = np.random.default_rng(seed); a = np.zeros((n, n), np.float32)
    for cell, w in ((n // 4, .4), (n // 16, .3), (n // 64, .2), (n // 200, .1)):
        k = n // cell + 2; a += cv2.resize(g.random((k, k)).astype(np.float32), (n, n), interpolation=cv2.INTER_CUBIC) * w
    return a


def signs():
    im = Image.new("RGB", (2048, 2048)); d = ImageDraw.Draw(im)
    for i, (zh, en, p) in enumerate(SHOPS):
        x, y, w = (i % 2) * 1024, (i // 2) * 256, 2048 if i == 14 else 1024
        bg, fg = PAL[p]
        d.rectangle((x, y, x + w, y + 256), fill=bg); d.rectangle((x + 10, y + 10, x + w - 11, y + 245), outline=fg, width=5)
        f, b = fit(d, zh, SERIF if i % 2 else CJK % "Black", w - 120, 142); d.text((x + w / 2 - (b[0] + b[2]) / 2, y + 92 - (b[1] + b[3]) / 2), zh, font=f, fill=fg)
        f, b = fit(d, en, LAT, w - 260, 44); d.text((x + w / 2 - (b[0] + b[2]) / 2, y + 208 - (b[1] + b[3]) / 2), en, font=f, fill=fg)
    a = np.asarray(im).astype(np.float32) / 255; g = grime(2048, 3)
    a = a * (1.08 - .62 * np.clip(g - .42, 0, 1) * 1.6)[..., None]
    cv2.imwrite(os.path.join(OUT, "T_CT_Signs.png"), (a[..., ::-1] * 255).clip(0, 255).astype(np.uint8))


def posters():
    rnd = random.Random(9); im = Image.new("RGB", (2048, 2048)); d = ImageDraw.Draw(im)
    words = [("夜街", "NIGHT STREET"), ("拳王", "FIST KING"), ("招租", "ROOM TO LET"), ("大減價", "SALE"), ("龍虎", "TIGER AND DRAGON"), ("尋貓", "LOST CAT"), ("演唱會", "LIVE TONIGHT"), ("搬運", "MOVING VAN"),
             ("雨夜", "RAINY NIGHT"), ("英雄路", "HERO ROAD"), ("補習", "ENGLISH LESSONS"), ("平機票", "CHEAP FLIGHTS"), ("鬼屋", "GHOST HOUSE"), ("舞廳", "BALLROOM"), ("算命", "FORTUNE"), ("電話卡", "PHONE CARDS")]
    for i, (zh, en) in enumerate(words):
        x, y = (i % 4) * 512, (i // 4) * 512
        a, b2, c = rnd.choice(((150, 24, 20), (24, 40, 90), (226, 190, 60), (230, 224, 206), (30, 96, 70), (40, 30, 34))), rnd.choice(((240, 120, 40), (250, 220, 90), (220, 60, 60), (90, 180, 210))), None
        ink = (250, 240, 210) if sum(a) < 380 else (130, 16, 18)
        for q in range(512):
            t = q / 512; d.line((x, y + q, x + 512, y + q), fill=tuple(int(a[k] * (1 - t * .5) + b2[k] * t * .5) for k in range(3)))
        for _ in range(rnd.randint(2, 5)):                 # shapes: sun, skyline, stripes
            k = rnd.random()
            if k < .4: r = rnd.randint(50, 150); u, v = x + rnd.randint(100, 412), y + rnd.randint(200, 420); d.ellipse((max(x, u - r), max(y, v - r), min(x + 511, u + r), min(y + 511, v + r)), fill=b2)
            else:
                u = x + rnd.randint(0, 380); d.rectangle((u, y + rnd.randint(220, 420), u + rnd.randint(30, 110), y + 511), fill=tuple(int(v * .35) for v in a))
        f, b = fit(d, zh, SERIF, 420, 170); d.text((x + 256 - (b[0] + b[2]) / 2, y + 120 - (b[1] + b[3]) / 2), zh, font=f, fill=ink)
        f, b = fit(d, en, LAT, 420, 46); d.text((x + 256 - (b[0] + b[2]) / 2, y + 240 - (b[1] + b[3]) / 2), en, font=f, fill=ink)
        d.rectangle((x, y, x + 511, y + 511), outline=(210, 204, 188), width=10)
    a = np.asarray(im).astype(np.float32) / 255; g = grime(2048, 5)
    a = a * (1 - .5 * np.clip(g - .4, 0, 1))[..., None] * .8 + .04
    cv2.imwrite(os.path.join(OUT, "T_CT_Posters.png"), (a[..., ::-1] * 255).clip(0, 255).astype(np.uint8))


def shop_windows():
    """What one sees through the pane: shelves of goods, hanging ducks, tanks, tubes on the ceiling."""
    rnd = random.Random(4); A = []
    for kind in range(4):
        im = Image.new("RGB", (512, 1024), ((74, 60, 40), (90, 52, 30), (38, 70, 84), (84, 78, 62))[kind]); d = ImageDraw.Draw(im)
        for q in range(1024):
            t = 1 - q / 1024; base = im.getpixel((2, q)); d.line((0, q, 512, q), fill=tuple(int(v * (.45 + .9 * t)) for v in base))
        for x in (60, 300): d.rectangle((x, 60, x + 160, 84), fill=(255, 250, 230))
        if kind == 1:                                       # roast meats on hooks
            d.line((0, 210, 512, 210), fill=(190, 190, 180), width=8)
            for x in range(40, 500, 62):
                h = rnd.randint(150, 230); d.ellipse((x - 24, 250, x + 24, 250 + h), fill=(rnd.randint(120, 170), rnd.randint(44, 70), 18)); d.line((x, 210, x, 262), fill=(200, 200, 190), width=4); d.ellipse((x - 12, 230, x + 12, 268), fill=(128, 50, 20))
            d.rectangle((0, 620, 512, 660), fill=(200, 196, 180))
            for x in range(20, 500, 90): d.rectangle((x, 560, x + 70, 620), fill=(rnd.randint(150, 230), rnd.randint(90, 150), 40))
        elif kind == 2:                                     # fish tanks
            for y in (240, 520):
                for x in (16, 266):
                    d.rectangle((x, y, x + 230, y + 220), fill=(24, 120, 150), outline=(180, 200, 200), width=6)
                    for _ in range(9): u, v = x + rnd.randint(30, 190), y + rnd.randint(40, 180); d.ellipse((u - 16, v - 7, u + 16, v + 7), fill=(rnd.randint(170, 240), rnd.randint(110, 190), 90)); d.polygon(((u + 14, v), (u + 28, v - 9), (u + 28, v + 9)), fill=(210, 150, 90))
        else:
            for y in range(200, 860, 118):
                d.rectangle((0, y + 92, 512, y + 104), fill=(110, 90, 60))
                x = 6
                while x < 500:
                    w, h = rnd.randint(16, 44), rnd.randint(40, 88); c = rnd.choice(((200, 40, 36), (236, 190, 60), (60, 120, 80), (230, 222, 200), (50, 80, 150), (210, 110, 40)))
                    d.rectangle((x, y + 92 - h, x + w, y + 92), fill=c); d.rectangle((x + 3, y + 92 - h * .65, x + w - 3, y + 92 - h * .3), fill=(240, 236, 220)); x += w + rnd.randint(2, 8)
        d.rectangle((0, 880, 512, 1024), fill=(40, 30, 22))
        A.append(np.asarray(im.filter(ImageFilter.GaussianBlur(1.6))).astype(np.float32) / 255)
    a = np.concatenate(A, 1); a = a ** 1.25
    cv2.imwrite(os.path.join(OUT, "T_CT_Shop.png"), (a[..., ::-1] * 255).clip(0, 255).astype(np.uint8))


def rooms():
    rnd = random.Random(6); W, H = 256, 256; A = np.zeros((1024, 2048, 3), np.float32)
    for i in range(32):
        c = rnd.choice(((255, 190, 110), (255, 170, 84), (255, 214, 150), (200, 225, 255), (180, 255, 210), (255, 120, 110)))
        im = Image.new("RGB", (W, H), tuple(int(v * .55) for v in c)); d = ImageDraw.Draw(im)
        for q in range(H): t = 1 - q / H; d.line((0, q, W, q), fill=tuple(int(v * (.28 + .62 * t)) for v in c))
        d.ellipse((96, 6, 160, 40), fill=tuple(min(255, int(v * 1.1)) for v in c))
        if rnd.random() < .6:                              # curtains
            k = rnd.choice(((150, 40, 40), (70, 100, 90), (190, 170, 130), (90, 80, 120)))
            for x0, x1 in ((0, rnd.randint(40, 120)), (W - rnd.randint(40, 110), W)):
                for x in range(x0, x1): s = .62 + .3 * np.sin(x * .42); d.line((x, 0, x, H), fill=tuple(int(k[j] * s * c[j] / 255) for j in range(3)))
        if rnd.random() < .5: d.rectangle((rnd.randint(20, 100), 170, rnd.randint(130, 230), H), fill=(24, 20, 18))
        if rnd.random() < .22: u = rnd.randint(70, 180); d.ellipse((u - 17, 96, u + 17, 136), fill=(16, 13, 12)); d.rounded_rectangle((u - 34, 134, u + 34, H + 20), 22, fill=(16, 13, 12))
        x, y = (i % 8) * W, (i // 8) * H; A[y:y + H, x:x + W] = np.asarray(im.filter(ImageFilter.GaussianBlur(2.2))).astype(np.float32) / 255
    cv2.imwrite(os.path.join(OUT, "T_CT_Rooms.png"), (A[..., ::-1] ** 1.2 * 255).clip(0, 255).astype(np.uint8))


def bars():
    """1 m of railing: upright bars every 12.5 cm, two cross bars; alpha cuts out the rest."""
    a = np.zeros((512, 512, 4), np.uint8); a[..., :3] = (52, 50, 48)
    for i in range(8): cv2.line(a, (32 + i * 64, 0), (32 + i * 64, 512), (58, 56, 54, 255), 9)
    for y in (6, 262, 505): cv2.line(a, (0, y), (512, y), (46, 46, 48, 255), 13)
    g = grime(512, 2); a[..., :3] = (a[..., :3] * (.6 + .8 * g)[..., None] * np.where(g > .55, 1, .9)[..., None]).astype(np.uint8); a[g > .56, 2] = 86
    cv2.imwrite(os.path.join(OUT, "T_CT_Bars.png"), a)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    neon(); signs(); posters(); shop_windows(); rooms(); bars()
