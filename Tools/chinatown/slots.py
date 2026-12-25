"""LAST EXIT - Chinatown material slots, shared by the Unreal builder and the previews."""
# slot: (scan, tile m, tint, wet darkening, puddles, metallic, master)
SURFACES = {
    "Wall": ("@PlasterOld", 3.0, (1, 1, 1), .6, 0, 0, "Tint0"), "Siding": ("Siding", 2.2, (.95, .95, .95), .55, 0, 0, ""), "Panel": ("@ConcreteOld", 3.4, (.72, .75, .70), .6, 0, 0, ""), "Brick": ("Brick", 2.0, (.92, .74, .66), .55, 0, 0, ""),
    "Stone": ("Stone", 2.0, (.8, .8, .8), .6, .3, 0, ""), "Concrete": ("@ConcreteOld", 3.0, (.7, .7, .7), .6, .8, 0, ""), "Trim": ("@ConcreteOld", 1.6, (.72, .69, .63), .6, 0, 0, ""), "RoofTile": ("RoofSlate", 2.0, (.52, .53, .55), .6, 0, 0, ""),
    "Metal": ("MachinePaint", 1.6, (.24, .27, .28), .8, .2, 0, ""), "Rust": ("Rust", 1.5, (.52, .60, .66), .65, .2, .35, ""), "Wood": ("FloorWood", 1.9, (.62, .56, .50), .55, 0, 0, ""), "Paint": ("MachinePaint", 2.0, (.62, .61, .55), .8, 0, 0, ""),
    "FloorTile": ("FloorTile", 2.0, (.75, .75, .75), .7, .6, 0, ""), "FloorWood": ("FloorWood", 2.2, (.8, .8, .8), .6, .2, 0, ""), "InteriorWall": ("InteriorWall", 3.0, (.85, .85, .85), .7, 0, 0, ""), "Pavement": ("Pavement", 2.6, (.62, .62, .62), .55, .75, 0, ""),
    "Cobble": ("Cobble", 2.0, (.85, .85, .85), .55, .8, 0, ""), "Asphalt": ("Asphalt", 4.0, (.62, .62, .64), .5, 1.35, 0, ""), "Machine": ("MachinePaint", 1.1, (.17, .23, .15), .8, 0, 0, ""), "Copper": ("Rust", 1.2, (.42, .62, .50), .7, 0, .6, ""),
    "ShopTile": ("FloorTile", 1.0, (.50, .62, .54), .7, 0, 0, ""), "Iron": ("MachinePaint", 1.2, (.075, .08, .085), .8, 0, .2, ""), "NeonBox": ("MachinePaint", 1.6, (.05, .05, .06), .8, 0, 0, ""), "Steel": ("MachinePaint", 1.4, (.62, .64, .66), .85, 0, .85, ""),
    "RedLacquer": ("MachinePaint", 1.6, (.34, .045, .035), .85, 0, 0, ""), "GreenLacquer": ("MachinePaint", 1.6, (.02, .19, .13), .85, 0, 0, ""), "Gold": ("MachinePaint", 1.2, (.92, .55, .14), .9, 0, .7, ""), "GreenTile": ("RoofSlate", 1.4, (.10, .44, .27), .7, 0, 0, ""),
    "Bamboo": ("FloorWood", 1.1, (.95, .82, .52), .6, 0, 0, ""), "RoadPaint": ("Asphalt", 4.0, (2.6, 2.6, 2.5), .7, .5, 0, "")}
NO_DIRT = ("FloorTile", "FloorWood", "InteriorWall", "Paint", "Machine", "Copper", "ShopTile", "NeonBox", "Steel", "RedLacquer", "GreenLacquer", "Gold", "RoadPaint")
# painted walls of the tong lau: washed-out pink, green, yellow, blue
WALLS = [(.86, .66, .58), (.60, .76, .64), (.88, .80, .56), (.62, .74, .80), (.84, .82, .74), (.78, .60, .54), (.70, .74, .66), (.90, .74, .66)]
WALLS = [tuple(.80 * (.55 * v + .45 * sum(w) / 3) for v in w) for w in WALLS]        # forty years of rain
# picture, share of it in the base colour, power of the light
PICTURES = {"Neon": ("T_CT_Neon", .10, 5.0), "Sign": ("T_CT_Signs", .42, .65), "Shop": ("T_CT_Shop", .05, 1.5), "Rooms": ("T_CT_Rooms", .05, .55), "Posters": ("T_CT_Posters", .85, 0.0)}
LIGHTS = {"Lamp": ((1.0, .72, .42), 22.0), "Bulb": ((1.0, .66, .42), 14.0), "Lantern": ((1.0, .022, .010), 1.7), "TubeLight": ((.85, 1.0, .92), 9.0)}
STRIPES = {"StripeRed": (.50, .035, .03), "StripeGreen": (.02, .22, .10), "StripeBlue": (.04, .13, .40)}
COLOURS = {"Orange": (.42, .16, .030), "Greens": (.075, .14, .030), "Red": (.30, .035, .025), "Yellow": (.50, .33, .06), "Fish": (.40, .45, .50), "Cloth": (.42, .44, .48), "Dial": (.62, .59, .48), "Dark": (.012, .012, .012), "Fabric": (.10, .05, .035), "Net": (.03, .20, .09)}
