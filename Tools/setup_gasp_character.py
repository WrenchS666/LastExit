"""
LAST EXIT - sets up the GASP (Game Animation Sample) player character. Editor Python, run once after the sample's
content was migrated into the project (Tools/migrate_gasp.py, run in a GASP 5.8 project) and the C++ was built:

    py "<ProjectDir>/Tools/setup_gasp_character.py"

1. ABP_LE_GASP: a copy of the sample's CMC motion-matching Anim Blueprint (SandboxCharacter_CMC_ABP) in
   /Game/LastExit/Animation/GASP. The original stays untouched as the reference.
2. BP_LE_Character (/Game/LastExit/Characters): Blueprint child of ALECharacter that implements the sample's
   BPI_SandboxCharacter_Pawn interface with plain variables (LEGraphTools.implement_interface_with_variables), so
   the Anim Blueprint reads what ALECharacter computes every frame (gait, stance, movement mode, velocity...).
3. Reports the retargeter (RTG_UEFN_to_UE5_Mannequin) and the meshes used. Results: Saved/LE_GASPSetup.txt.
"""
import os

import unreal

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()

ABP_SRC = "/Game/Blueprints/SandboxCharacter_CMC_ABP"
ABP_DIR = "/Game/LastExit/Animation/GASP"
ABP_DST = ABP_DIR + "/ABP_LE_GASP"
BP_DIR = "/Game/LastExit/Characters"
BP_NAME = "BP_LE_Character"
BPI = "/Game/Blueprints/BPI_SandboxCharacter_Pawn.BPI_SandboxCharacter_Pawn_C"
RTG = "/Game/Characters/UE5_Mannequins/Rigs/RTG_UEFN_to_UE5_Mannequin"

REPORT = []


def log(msg):
    REPORT.append(str(msg))
    unreal.log("GASP setup: " + str(msg))


def main():
    # 1) Anim Blueprint copy
    if not EAL.does_asset_exist(ABP_SRC):
        log("ERROR: %s missing - migrate the Game Animation Sample content first" % ABP_SRC)
        return
    if not EAL.does_asset_exist(ABP_DST):
        if EAL.duplicate_asset(ABP_SRC, ABP_DST):
            log("duplicated %s -> %s" % (ABP_SRC, ABP_DST))
        else:
            log("ERROR: could not duplicate the Anim Blueprint")
            return
    abp = EAL.load_asset(ABP_DST)
    log("ABP_LE_GASP compile: " + unreal.LEGraphTools.compile_blueprint(abp))
    EAL.save_asset(ABP_DST)

    # 2) Character Blueprint
    bp_path = BP_DIR + "/" + BP_NAME
    if EAL.does_asset_exist(bp_path):
        bp = EAL.load_asset(bp_path)
        log("using existing " + bp_path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.LECharacter)
        bp = TOOLS.create_asset(BP_NAME, BP_DIR, unreal.Blueprint, factory)
        log("created " + bp_path)
    iface = unreal.load_object(None, BPI)
    if iface is None:
        log("ERROR: interface %s not found" % BPI)
        return
    result = unreal.LEGraphTools.implement_interface_with_variables(bp, iface, "LE_")
    for line in result.split("\n"):
        log("  " + line)
    EAL.save_asset(bp_path)

    # 3) Retargeter and meshes
    rtg = EAL.load_asset(RTG)
    log("retargeter %s: %s" % (RTG, "found" if rtg else "MISSING"))
    for p in ("/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin", "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"):
        log("mesh %s: %s" % (p, "found" if EAL.does_asset_exist(p) else "MISSING"))
    gen = unreal.load_object(None, bp_path + "." + BP_NAME + "_C")
    if gen:
        cdo = unreal.get_default_object(gen)
        log("BP class %s ready" % gen.get_name())


main()
with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_GASPSetup.txt"), "w") as f:
    f.write("\n".join(REPORT) + "\n")
