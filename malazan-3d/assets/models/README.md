# Malazan 3D — Drop-In Dark Fantasy `.glb` / `.gltf` Asset Slots

`malazan3d_demo` automatically detects and loads realistic glTF 2.0 (`.glb` / `.gltf`) models placed in this directory (`malazan-3d/assets/models/`) at startup — no recompilation needed.

## Supported Automatic Slots

| Filename | Target Slot | Auto-Normalized Height |
| :--- | :--- | :--- |
| `enemy_claw.glb` | All standard hostile Claw assassins (Waves 1–3) | `1.85 m` |
| `boss_commander.glb` | Wave 3 Boss (`Claw Commander`) | `2.25 m` (scaled ×1.38 in-game) |
| `weapon_blade.glb` | First-person right-hand melee weapon viewmodel | `0.82 m` |

If any file is omitted, `malazan3d_demo` seamlessly falls back to the built-in sculpted dark-fantasy humanoid/blade meshes.

## Recommended Open-Source / Free Realistic Dark-Fantasy Sources
- **The Dark Mod (TDM 2.x)** (`CC-BY-NC-SA`): Realistic medieval assassins, guards, mages, gothic architecture, and blades — convert to `.glb` via Blender.
- **Sketchfab (filter CC0 / CC-BY + Downloadable glTF)**: Realistic dark-fantasy armored knights, hooded rogues, and PBR medieval blades.
- **Poly Haven / ambientCG (`CC0`)**: Realistic gothic statues, stone architecture, lanterns, and 2K/4K PBR cobblestone & limestone textures.
- **MPFB2 / MakeHuman (`CC0`) + Mixamo**: Realistic proportioned humanoid meshes + sword combat animations exported to `.glb`.
