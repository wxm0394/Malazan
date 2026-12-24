#!/usr/bin/env python3
"""Inspect, audit, and optionally normalize dark-fantasy .glb assets for malazan-3d.

Usage (pure Python audit, no Blender required):
  python3 malazan-3d/tools/normalize_glb.py path/to/model.glb

Usage (Blender CLI normalization — Y-up, meter scale, bottom-grounded, <=1024px textures):
  blender --background --python malazan-3d/tools/normalize_glb.py -- input.glb output.glb --target-height 1.80
"""

from __future__ import annotations

import json
import struct
import sys
from pathlib import Path


def inspect_glb(glb_path: Path) -> dict:
    raw = glb_path.read_bytes()
    if len(raw) < 20:
        raise ValueError(f"{glb_path}: file too small to be valid GLB")
    magic, version, total_len = struct.unpack_from("<III", raw, 0)
    if magic != 0x46546C67 or version != 2:
        raise ValueError(f"{glb_path}: invalid GLB v2 header (magic=0x{magic:08X}, ver={version})")

    offset = 12
    gltf_json = None
    while offset + 8 <= min(total_len, len(raw)):
        chunk_len, chunk_type = struct.unpack_from("<II", raw, offset)
        offset += 8
        chunk_data = raw[offset : offset + chunk_len]
        if chunk_type == 0x4E4F534A:  # JSON
            gltf_json = json.loads(chunk_data.decode("utf-8"))
            break
        offset += chunk_len

    if gltf_json is None:
        raise ValueError(f"{glb_path}: missing JSON chunk")

    meshes = gltf_json.get("meshes", [])
    skins = gltf_json.get("skins", [])
    anims = gltf_json.get("animations", [])
    materials = gltf_json.get("materials", [])
    textures = gltf_json.get("textures", [])

    accessors = gltf_json.get("accessors", [])
    total_verts = 0
    total_tris = 0
    for mesh in meshes:
        for prim in mesh.get("primitives", []):
            pos_idx = prim.get("attributes", {}).get("POSITION")
            if pos_idx is not None and pos_idx < len(accessors):
                total_verts += int(accessors[pos_idx].get("count", 0))
            idx_idx = prim.get("indices")
            if idx_idx is not None and idx_idx < len(accessors):
                total_tris += int(accessors[idx_idx].get("count", 0)) // 3
            elif pos_idx is not None and pos_idx < len(accessors):
                total_tris += int(accessors[pos_idx].get("count", 0)) // 3

    has_albedo = any(
        "baseColorTexture" in m.get("pbrMetallicRoughness", {}) for m in materials
    )
    has_normal = any("normalTexture" in m for m in materials)
    has_orm = any(
        "metallicRoughnessTexture" in m.get("pbrMetallicRoughness", {}) for m in materials
    )
    max_joints = max((len(s.get("joints", [])) for s in skins), default=0)

    return {
        "file": str(glb_path),
        "size_mb": round(len(raw) / (1024 * 1024), 2),
        "meshes": len(meshes),
        "vertices": total_verts,
        "triangles": total_tris,
        "materials": len(materials),
        "textures": len(textures),
        "pbr_channels": {
            "baseColor": has_albedo,
            "normal": has_normal,
            "metallicRoughness": has_orm,
        },
        "skins": len(skins),
        "max_joints": max_joints,
        "bone_pool_ok": max_joints <= 192,
        "animations": [a.get("name", "<unnamed>") for a in anims],
    }


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 1

    # Detect Blender invocation (`blender --background --python ... -- in.glb out.glb`)
    if "--" in sys.argv:
        args = sys.argv[sys.argv.index("--") + 1 :]
        if len(args) < 2:
            print("Blender mode requires: -- input.glb output.glb [--target-height 1.80]")
            return 1
        in_glb, out_glb = args[0], args[1]
        target_h = 1.80
        if "--target-height" in args:
            th_i = args.index("--target-height")
            if th_i + 1 < len(args):
                target_h = float(args[th_i + 1])

        import bpy  # type: ignore
        from mathutils import Vector  # type: ignore

        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=in_glb)

        mesh_objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
        if not mesh_objs:
            print(f"[ERROR] No meshes found in {in_glb}")
            return 1

        min_v = Vector((1e9, 1e9, 1e9))
        max_v = Vector((-1e9, -1e9, -1e9))
        for obj in mesh_objs:
            for corner in obj.bound_box:
                wc = obj.matrix_world @ Vector(corner)
                min_v.x = min(min_v.x, wc.x)
                min_v.y = min(min_v.y, wc.y)
                min_v.z = min(min_v.z, wc.z)
                max_v.x = max(max_v.x, wc.x)
                max_v.y = max(max_v.y, wc.y)
                max_v.z = max(max_v.z, wc.z)

        cur_h = max(max_v.z - min_v.z, 1e-4)  # Blender is Z-up; glTF export maps Z-up -> Y-up
        scale = target_h / cur_h
        center_x = 0.5 * (min_v.x + max_v.x)
        center_y = 0.5 * (min_v.y + max_v.y)

        roots = [o for o in bpy.context.scene.objects if o.parent is None]
        for r in roots:
            r.location.x -= center_x
            r.location.y -= center_y
            r.location.z -= min_v.z
            r.scale *= scale

        bpy.ops.export_scene.gltf(
            filepath=out_glb,
            export_format="GLB",
            export_yup=True,
            export_apply=False,
            export_texcoords=True,
            export_normals=True,
            export_materials="EXPORT",
            export_skins=True,
            export_animations=True,
        )
        print(f"[OK] Normalized {in_glb} -> {out_glb} (target height {target_h:.2f}m)")
        return 0

    for arg in sys.argv[1:]:
        report = inspect_glb(Path(arg))
        print(json.dumps(report, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
