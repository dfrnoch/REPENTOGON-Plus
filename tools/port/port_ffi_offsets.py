#!/usr/bin/env python3
"""Port the hard-coded struct field offsets of REPENTOGON's Lua FFI layer
(repentogon/resources/scripts/ffi/**/*.lua, `Type Name : 0xOFF;`) from 1.9.7.12 to 1.9.7.20.

Source of truth: the per-field struct port of the signature agent (work/structs_result.json: for every
zhl struct field its .12 offset and, when established, its .20 offset with a grade).

For an FFI field at .12 offset X in FFI struct S (mapped to zhl struct Z):
  * exact   - Z has a field at .12 offset X with a confirmed/probable .20 offset -> that offset
  * bracket - the nearest established fields of Z below and above X have the same delta -> X + delta
  * tail    - only a lower neighbour and Z's measured size moved by the same delta (or Z unchanged)
  * same    - Z has no established field that moved and its size did not change -> X
  * UNVERIFIED - anything else; the .12 offset is kept and the line is marked
Writes the files in place (unless --dry) and a TSV report.

  python port_ffi_offsets.py <structs_result.json> <ffi dir> <report.tsv> [--dry]
"""
import json, re, sys, pathlib, collections

# FFI struct name -> zhl struct name, where the generic rules below do not find it.
MANUAL = {
    "EntitySaveStateData": "EntitySaveState",
    "ItemPoolItem": "ItemPool_Item",
    "ItemPoolItemList": "PoolItemDesc",
    "LevelGeneratorRoom": "LevelGenerator_Room",
    "LevelGeneratorEntry": "LevelGenerator_Entry",
    "EntityConfigEntity": "EntityConfig_Entity",
    "EntityConfigPlayer": "EntityConfig_Player",
    "EntityConfigBoss": "EntityConfig_Boss",
    "EntityConfigBaby": "EntityConfig_Baby",
    "EntityConfigBossAlt": "EntityConfig_Boss",
    "ItemConfigCard": "ItemConfig_Card",
    "ItemConfigPillEffect": "ItemConfig_Pill",
    "RoomConfigRoom": "RoomConfig_Room",
    "RoomConfigStage": "RoomConfig_Stage",
    "RoomConfigSpawn": "RoomSpawn",
    "RoomConfigEntry": "RoomEntry",
    "RoomSet": "RoomConfigs",
    "PlayerHUDHeart": "PlayerHUDHeart",
    "HistoryItem": "History_HistoryItem",
    "MultiShotParams": "Weapon_MultiShotParams",
    "ProceduralItem": "ProceduralItem",
    "ProceduralEffect": "ProceduralEffect",
    "CostumeSpriteDesc": "CostumeSpriteDesc",
    "EntityList_EL": "EntityList_EL",
    "HistoryHUDPlayer": "HistoryHUD_Player",
    "FontRenderSettings": "FontSettings",
    "ColorParams": "ColorModState",
    "Beam": "BeamRenderer",
    "Point": "Point",
    "Shape": "Shape",
    "PathFinder": "NPCAI_Pathfinder",
    "HUDMessage": "HUD_Message",
    "EntitySmartPtr": "EntityPtr",
    "HistoryHUDItemData": "HistoryHUD_Item",
    "ENTITY": "Entity",
    "NPC": "Entity_NPC",
}
# struct sizes established by the signature port (REPORT-sigs.md "Struct sizes"); FFI name -> (.12, .20)
SIZES = {
    "EntityPlayer": (0x2ea0, 0x2f28),
    "EntityFamiliar": (0xf30, 0xf48),
    "Room": (0x7898, 0x78b0),
    "GridEntityDoor": (0x2f0, 0x408),
    "PauseMenu": (0xdf4, 0x144c),
    "TitleMenu": (0x124, 0x120),
    "PersistentGameData": (0xf90, 0xfb8),
    "ItemOverlay": (0x1260, 0x12b8),
}
GOOD = ("confirmed", "probable")
# zhl struct sizes in .20 (REPORT-sigs.md), used for the "tail" rule when structs_result.json has no size20
ZSIZE20 = {"Entity_Player": 0x2f28, "Entity_Familiar": 0xf48, "Room": 0x78b0, "GridEntity_Door": 0x408,
           "PersistentGameData": 0xfb8, "ItemOverlay": 0x12b8}
# FFI structs without zhl field data whose layout is known to be unchanged
VERIFIED_SAME = {
    "EntityProjectile": "Entity_Projectile size 0x470 in both; HandleCollision .12 0x657c60/.20 0x662200 use the same 0x410..0x43c offsets",
    "CardConfigList": "std::vector", "ItemConfigList": "std::vector", "PillConfigList": "std::vector",
    "ItemPoolItemList": "std::vector", "RoomDescriptorList": "{size, data} pair",
    "BossPoolManager": "BossPool fields 0x0/0x8ac/0x8bc confirmed unchanged",
}


def zhl_name(ffi, zs):
    if ffi in MANUAL and MANUAL[ffi] in zs:
        return MANUAL[ffi]
    cands = [ffi]
    if ffi.startswith("Entity") and ffi != "Entity" and not ffi.startswith("EntityConfig") and not ffi.startswith("EntityList"):
        cands.append("Entity_" + ffi[len("Entity"):])
    if ffi.startswith("GridEntity") and ffi != "GridEntity":
        cands.append("GridEntity_" + ffi[len("GridEntity"):])
    for c in cands:
        if c in zs:
            return c
    low = {k.lower(): k for k in zs}
    return low.get(ffi.lower())


def points(z):
    pts = {}
    for f in z["fields"]:
        if f.get("grade") in GOOD and f.get("off20") is not None:
            pts[f["off12"]] = (f["off20"], f["grade"], f["name"])
    return dict(sorted(pts.items()))


def size20(z):
    return z.get("size20") or ZSIZE20.get(z.get("_name"))


def translate(x, z):
    pts = points(z)
    if x in pts:
        n, g, name = pts[x]
        return n, f"exact:{g}:{name}"
    keys = list(pts)
    lo = [k for k in keys if k < x]
    hi = [k for k in keys if k > x]
    moved = any(pts[k][0] != k for k in keys)
    if lo and hi:
        dl = pts[lo[-1]][0] - lo[-1]
        dh = pts[hi[0]][0] - hi[0]
        if dl == dh:
            return x + dl, f"bracket:{pts[lo[-1]][2]}..{pts[hi[0]][2]}:{dl:+#x}"
        return None, f"UNVERIFIED: between {pts[lo[-1]][2]} ({dl:+#x}) and {pts[hi[0]][2]} ({dh:+#x})"
    s12, s20 = z.get("size12"), size20(z)
    if lo and not hi:
        dl = pts[lo[-1]][0] - lo[-1]
        if s12 is not None and s20 is not None and s20 - s12 == dl:
            return x + dl, f"tail:{pts[lo[-1]][2]}:{dl:+#x}(size)"
        if not moved and (s20 is None or s20 == s12):
            return x, "same"
        return None, f"UNVERIFIED: after {pts[lo[-1]][2]} ({dl:+#x}), size {s12}->{s20}"
    if hi and not lo:
        dh = pts[hi[0]][0] - hi[0]
        if dh == 0:
            return x, f"head:{pts[hi[0]][2]}:+0"
        return None, f"UNVERIFIED: before {pts[hi[0]][2]} ({dh:+#x})"
    if not moved and (s20 is None or s20 == s12):
        return x, "same(no data)"
    return None, "UNVERIFIED: no established field"


FIELD_RE = re.compile(r'(:\s*)(0x[0-9a-fA-F]+)(\s*;)([^\n]*)')


def main():
    zs = json.load(open(sys.argv[1]))
    for k, v in zs.items():
        v["_name"] = k
    root = pathlib.Path(sys.argv[2])
    report = open(sys.argv[3], "w", encoding="utf8")
    dry = "--dry" in sys.argv
    report.write("file\tffi_struct\tzhl_struct\tfield\toff12\toff20\tstatus\n")
    stats = collections.Counter()
    for f in sorted(root.rglob("*.lua")):
        s = f.read_text(encoding="utf8")
        out = []
        pos = 0
        changed = False
        # struct blocks: "struct Name {" ... "}" and Entity.Fields-style strings handled via the enclosing name
        for m in re.finditer(r'struct\s+(\w+)\s*\{|(\w+)\.Fields\s*=\s*\[\[|local\s+(\w+?)_?(?:Fields|FIELDS)\s*=\s*\[\[', s):
            name = m.group(1) or m.group(2) or m.group(3)
            start = m.end()
            end = s.find("}" if m.group(1) else "]]", start)
            body = s[start:end]
            if not FIELD_RE.search(body):
                continue
            zn = zhl_name(name, zs)
            def sub(fm):
                nonlocal changed
                old = int(fm.group(2), 16)
                line_start = body.rfind("\n", 0, fm.start()) + 1
                field = body[line_start:fm.start()].strip()
                if "PORT 1.9.7.20" in fm.group(4):
                    return fm.group(0)  # already ported
                if not zn and name in VERIFIED_SAME:
                    stats["same"] += 1
                    report.write(f"{f.as_posix()}\t{name}\t-\t{field}\t{old:#x}\t{old:#x}\tsame(verified: {VERIFIED_SAME[name]})\n")
                    return fm.group(0)
                if not zn:
                    stats["unmapped-struct"] += 1
                    report.write(f"{f.as_posix()}\t{name}\t-\t{field}\t{old:#x}\t-\tUNVERIFIED: no zhl struct\n")
                    return fm.group(0) + " // PORT 1.9.7.20 UNVERIFIED: no zhl struct mapping"
                new, why = translate(old, zs[zn])
                report.write(f"{f.as_posix()}\t{name}\t{zn}\t{field}\t{old:#x}\t{(hex(new) if new is not None else '-')}\t{why}\n")
                if new is None:
                    stats["unverified"] += 1
                    return fm.group(0) + f" // PORT 1.9.7.20 {why}"
                stats["moved" if new != old else "same"] += 1
                if new != old:
                    changed = True
                    return f"{fm.group(1)}{new:#x}{fm.group(3)}{fm.group(4)} // PORT 1.9.7.20: {old:#x} -> {new:#x} ({why})"
                return fm.group(0)
            newbody = FIELD_RE.sub(sub, body)
            out.append(s[pos:start]); out.append(newbody); pos = end
            if m.group(1) and name in SIZES:
                o12, o20 = SIZES[name]
                tail = re.compile(r'\}(\s*"?\s*:\s*)' + hex(o12) + r'\s*;', re.I)
                tm = tail.match(s, end) or tail.search(s, end, end + 400)
                if tm:
                    out.append(s[pos:tm.start()]); out.append(tm.group(0).replace(hex(o12), hex(o20)))
                    pos = tm.end(); changed = True
                    report.write(f"{f.as_posix()}\t{name}\t-\t(size)\t{o12:#x}\t{o20:#x}\tsize\n")
        out.append(s[pos:])
        ns = "".join(out)
        if ns != s and not dry:
            f.write_text(ns, encoding="utf8", newline="")
    print(dict(stats))


if __name__ == "__main__":
    main()
