#!/usr/bin/env python3
"""Split scan.json (+ located.json) into per-agent work lists: port-work/groups/<G>.json"""
import json, os, sys
from pathlib import Path

W = Path(os.environ.get("PORT_WORK", "port-work"))  # scratch dir for the work lists
GROUPS = {
    "A": ["Patches/ASMPatches/ASMVanillaFeatures.cpp@1"],
    "B": ["Patches/ASMPatches/ASMVanillaFeatures.cpp@2"],
    "C": ["Patches/ASMPatches/ASMFixes.cpp"],
    "D": ["Patches/ASMPatches/ASMCallbacks.cpp"],
    "E": ["Patches/ASMPatches/ASMGridEntitySpawn_Definitions.cpp", "Patches/ASMPatches/ASMGridEntityCollision.cpp",
          "Patches/ASMPatches/ASMGridEntitySpawn.cpp", "Patches/ASMPatches/ASMTweaks.cpp", "Patches/ASMPatches/ASMSplitTears.cpp"],
    "F1": ["(unused)", "Patches/ASMPatches/ASMPlayer.cpp", "Patches/ASMPatches/ASMLocalization.cpp",
           "Patches/ASMPatches/ASMBagOfCrafting.cpp", "Patches/ASMPatches/ASMLevel.cpp"],
    "F2": ["Patches/ASMPatches/ASMHud.cpp", "Patches/ASMPatches/ASMRender.cpp", "Patches/ASMPatches/ASMPlayerManager.cpp",
           "Patches/ASMPatches/ASMMenu.cpp", "Patches/ASMPatches/ASMRoom.cpp", "Patches/ASMPatches/ASMEntityNPC.cpp",
           "Patches/ASMPatches/ASMDelirium.cpp", "Patches/ASMPatches/ASMLuaJIT.cpp", "Patches/ASMPatches/ASMEntityKnife.cpp",
           "Patches/ASMPatches/ASMCamera.cpp", "Patches/ASMPatches.cpp", "dllmain.cpp", "LuaInterfaces/", "ImGuiFeatures/",
           "Bosses/"],
    "G1": ["Patches/CustomCache.cpp", "Patches/ItemPoolManager.cpp", "Patches/PocketItems.cpp", "Patches/PlayerTags.cpp",
           "Patches/EvaluateStats.cpp"],
    "G2": ["SaveStateManagement/", "SaveSyncing/", "Patches/CustomModManager.cpp", "Patches/ExtraLives.cpp",
           "Patches/ExtraRenderSteps.cpp", "Patches/GetCoinValue.cpp", "Patches/ImagePatches.cpp", "Patches/EntityPlus.cpp",
           "Patches/EntityManager.cpp", "Patches/NullItemsAndCostumes.cpp", "Patches/XMLPlayerExtras.cpp",
           "Patches/PlayerFeatures.cpp", "Patches/MinimapPatches.cpp", "Patches/CardsExtras.cpp", "Patches/FamiliarTags.cpp",
           "Patches/ASMPatches/ASMStatusEffects.cpp", "Patches/ASMPatches/ASMVanillaFeatures.h"],
}

VF = "repentogon/Patches/ASMPatches/ASMVanillaFeatures.cpp"


def main():
    scan = json.loads((W / "scan.json").read_text())
    loc = json.loads((W / "located.json").read_text()) if (W / "located.json").is_file() else {}
    vf_lines = len(Path(__file__).resolve().parents[2].joinpath(VF).read_text(encoding="utf8", errors="replace").splitlines())
    lines = Path(__file__).resolve().parents[2].joinpath(VF).read_text(encoding="utf8", errors="replace").splitlines()
    uses = sorted(int(u.split(":")[1]) for r in scan if r["kind"] == "asmdef" for u in r["uses"][:1] if u.startswith(VF))
    split = uses[len(uses) // 2]
    while split < len(lines) and not lines[split].startswith("}"):
        split += 1
    split += 1
    out = {g: [] for g in GROUPS}
    for r in scan:
        if r["kind"] == "asmdef":
            fs = sorted(set(u.split(":")[0] for u in r["uses"]))
            first = r["uses"][0] if r["uses"] else None
            f = fs[0] if fs else "(unused)"
            ln = int(first.split(":")[1]) if first else 0
        else:
            f, ln = r["file"], r["line"]
        key = f.replace("repentogon/", "")
        if f == VF:
            key = key + ("@1" if ln <= split else "@2")
        g = None
        for name, pats in GROUPS.items():
            for p in pats:
                if key == p or (p.endswith("/") and key.startswith(p)) or key.startswith(p + "@"):
                    g = name
            if g:
                break
        if g is None:
            g = "F2"
        r = dict(r)
        r["group_file"] = f
        if r["name"] in loc:
            r["located"] = loc[r["name"]].get("cands")
        out[g].append(r)
    (W / "groups").mkdir(exist_ok=True)
    for g, items in out.items():
        (W / "groups" / f"{g}.json").write_text(json.dumps(items, indent=1))
        n_review = sum(1 for r in items if r["status"] != "ok")
        print(g, len(items), "review", n_review)
    print("VanillaFeatures split at line", split)


if __name__ == "__main__":
    main()
