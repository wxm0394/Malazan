#!/usr/bin/env python3
"""Malazan 3D — Dark-Fantasy glTF/GLB Asset Pipeline Validator & Installer.

Validates drop-in .glb/.gltf models against Malazan 3D's GPU skinning pool
(<= 64 bones per skinned actor slot, embedded textures, TRS animation clips),
and provides one-command installation into malazan-3d/assets/models/ slots.
"""

from __future__ import annotations

import argparse
import json
import shutil
import struct
import sys
import urllib.request
from pathlib import Path

SLOTS = {
    "enemy_claw": ("Imperial Claw Assassins / Scouts", 1.85),
    "boss_commander": ("Wave 3 Boss (Claw Commander)", 2.25),
    "ally_mage": ("Allied Ranged Mage (Quick Ben)", 1.82),
    "ally_vanguard": ("Allied Melee Vanguard (Bridgeburners)", 1.86),
    "weapon_blade": ("First-Person Darujhistan Blade", 0.82),
}

MAX_GPU_BONES_PER_SLOT = 64

# Open-source Khronos glTF-Sample-Assets rigged humanoid (Apache-2.0) for instant GPU skinning verification
DEMO_RIG_URL = (
    "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/main/"
    "Models/CesiumMan/glTF-Binary/CesiumMan.glb"
)


def parse_gltf_json(path: Path) -> dict:
    raw = path.read_bytes()
    if len(raw) >= 20 and struct.unpack_from("<I", raw, 0)[0] == 0x46546C67:
        version, total_len = struct.unpack_from("<II", raw, 4)
        if version != 2:
            raise ValueError(f"Unsupported GLB version {version}")
        offset = 12
        while offset + 8 <= min(total_len, len(raw)):
            chunk_len, chunk_type = struct.unpack_from("<II", raw, offset)
            offset += 8
            if chunk_type == 0x4E4F534A:  # JSON
                return json.loads(raw[offset : offset + chunk_len].decode("utf-8"))
            offset += chunk_len
        raise ValueError("GLB missing JSON chunk")
    return json.loads(raw.decode("utf-8"))


def inspect_gltf(path: Path) -> dict:
    root = parse_gltf_json(path)
    meshes = root.get("meshes", [])
    accessors = root.get("accessors", [])
    skins = root.get("skins", [])
    anims = root.get("animations", [])
    images = root.get("images", [])

    verts = 0
    tris = 0
    for m in meshes:
        for prim in m.get("primitives", []):
            attrs = prim.get("attributes", {})
            if "POSITION" in attrs and attrs["POSITION"] < len(accessors):
                verts += accessors[attrs["POSITION"]].get("count", 0)
            if "indices" in prim and prim["indices"] < len(accessors):
                tris += accessors[prim["indices"]].get("count", 0) // 3

    joint_count = len(skins[0].get("joints", [])) if skins else 0
    clip_names = [a.get("name", f"clip_{i}") for i, a in enumerate(anims)]

    return {
        "file": path.name,
        "size_kb": round(path.stat().st_size / 1024.0, 1),
        "vertices": verts,
        "triangles": tris,
        "skinned": joint_count > 0,
        "joints": joint_count,
        "gpu_skin_ok": joint_count <= MAX_GPU_BONES_PER_SLOT,
        "animations": clip_names,
        "textures": len(images),
    }


def cmd_check(models_dir: Path) -> int:
    print(f"=== Malazan 3D glTF/GLB Asset Slot Audit ({models_dir}) ===")
    found_any = False
    for slot, (desc, target_h) in SLOTS.items():
        matched = None
        for ext in (".glb", ".gltf", ".GLB", ".GLTF"):
            cand = models_dir / f"{slot}{ext}"
            if cand.is_file():
                matched = cand
                break
        if not matched:
            print(f"  [EMPTY] {slot}.glb — {desc} (auto-height {target_h:.2f}m; using dark-fantasy procedural fallback)")
            continue
        found_any = True
        try:
            info = inspect_gltf(matched)
            skin_str = (
                f"SKINNED {info['joints']} bones ({'GPU-LIVE' if info['gpu_skin_ok'] else 'STATIC-BAKE >64'})"
                if info["skinned"]
                else "STATIC"
            )
            anim_str = ", ".join(info["animations"][:4]) if info["animations"] else "none"
            print(
                f"  [OK]    {info['file']} ({info['size_kb']} KB) | "
                f"{info['vertices']} verts / {info['triangles']} tris | "
                f"{skin_str} | clips: [{anim_str}] | textures: {info['textures']}"
            )
        except Exception as exc:
            print(f"  [ERR]   {matched.name}: {exc}")
            return 1

    if not found_any:
        print("\nTip: Drop Mixamo / Quaternius CC0 / Sketchfab .glb models into malazan-3d/assets/models/")
        print("     or run: python3 malazan-3d/scripts/setup_dark_fantasy_assets.py --fetch-demo-rig --slot boss_commander")
    return 0


def cmd_install(src: Path, slot: str, models_dir: Path) -> int:
    if slot not in SLOTS:
        print(f"Unknown slot '{slot}'. Valid slots: {', '.join(SLOTS)}", file=sys.stderr)
        return 2
    if not src.is_file():
        print(f"Source file not found: {src}", file=sys.stderr)
        return 2
    info = inspect_gltf(src)
    models_dir.mkdir(parents=True, exist_ok=True)
    ext = src.suffix.lower() if src.suffix.lower() in (".glb", ".gltf") else ".glb"
    dst = models_dir / f"{slot}{ext}"
    shutil.copy2(src, dst)
    print(f"Installed {src} -> {dst}")
    print(
        f"  Verified: {info['vertices']} verts, {info['triangles']} tris, "
        f"{info['joints']} bones, {len(info['animations'])} clips, {info['textures']} texture(s)."
    )
    if info["skinned"] and not info["gpu_skin_ok"]:
        print(
            f"  Note: {info['joints']} bones exceeds the {MAX_GPU_BONES_PER_SLOT}-bone live GPU pool; "
            "engine will cleanly bake rest-pose for rigid rendering."
        )
    return 0


def cmd_fetch_demo(slot: str, models_dir: Path) -> int:
    if slot not in SLOTS:
        print(f"Unknown slot '{slot}'. Valid slots: {', '.join(SLOTS)}", file=sys.stderr)
        return 2
    models_dir.mkdir(parents=True, exist_ok=True)
    dst = models_dir / f"{slot}.glb"
    print(f"Downloading Khronos CesiumMan.glb (Apache-2.0, 19 bones + walk clip) -> {dst} ...")
    req = urllib.request.Request(
        DEMO_RIG_URL,
        headers={"User-Agent": "Malazan3D-AssetSetup/1.0"},
    )
    with urllib.request.urlopen(req, timeout=30) as resp:
        dst.write_bytes(resp.read())
    info = inspect_gltf(dst)
    print(
        f"Ready: {dst} ({info['size_kb']} KB, {info['vertices']} verts, "
        f"{info['joints']} bones, clips={info['animations']})"
    )
    return 0


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    default_models = repo_root / "assets" / "models"

    ap = argparse.ArgumentParser(description="Malazan 3D glTF/GLB asset slot validator & installer")
    ap.add_argument("--models-dir", type=Path, default=default_models, help="Target assets/models directory")
    ap.add_argument("--check", action="store_true", help="Inspect and validate all .glb/.gltf model slots")
    ap.add_argument("--install", type=Path, help="Install a local .glb/.gltf file into --slot")
    ap.add_argument("--fetch-demo-rig", action="store_true", help="Download Khronos CesiumMan.glb into --slot to test live GPU skinning")
    ap.add_argument("--slot", type=str, default="boss_commander", help="Target slot name (default: boss_commander)")
    args = ap.parse_args()

    if args.install:
        return cmd_install(args.install, args.slot, args.models_dir)
    if args.fetch_demo_rig:
        return cmd_fetch_demo(args.slot, args.models_dir)
    return cmd_check(args.models_dir)


if __name__ == "__main__":
    sys.exit(main())
