# Malazan 3D — Drop-In Realistic Dark-Fantasy `.glb` Slots & GPU Skeletal Skinning

`malazan3d_demo` automatically scans `malazan-3d/assets/models/` at startup and binds any matching `.glb` / `.gltf` file (including embedded PNG/JPEG `baseColorTexture`, `JOINTS_0`/`WEIGHTS_0` skinning, and TRS animation clips) into the real-time FP-ARPG combat loop:

| Filename | Slot | Auto-Normalized Height | GPU Skeletal Skinning |
|---|---|---|---|
| `enemy_claw.glb` | Imperial Claw Assassins / Scouts | `1.85 m` | Live multi-bone (`<= 64` bones) |
| `boss_commander.glb` | Wave 3 Boss (`Claw Commander`) | `2.25 m` | Live multi-bone (`<= 64` bones, highest priority) |
| `ally_mage.glb` | Allied Ranged Mage (`Quick Ben`) | `1.82 m` | Live multi-bone (`<= 64` bones) |
| `ally_vanguard.glb` | Allied Melee Vanguard (`Bridgeburners`) | `1.86 m` | Live multi-bone (`<= 64` bones) |
| `weapon_blade.glb` | First-person held Darujhistan blade | `0.82 m` | Camera-attached viewmodel |

### How Skeletal Skinning Works
- `SkinningUBO[0..63]` serves as a **64-bone GPU skeletal pool** for real `.glb` characters (`boss_commander` > Wave 1 enemies > allies > Wave 2/3 enemies).
- Animation clips are matched automatically by name (`idle`/`stand` for idle, `run`/`walk` for chase, `attack`/`slash`/`cast` for windup/attack).
- Mixamo / Blender `0.01` cm-scale armatures are normalized using rest-pose skinned bounds so heights match `1.85 m` / `2.25 m` automatically.
- If a `.glb` exceeds 64 bones or the 64-bone pool is full for extra clones, the loader cleanly bakes rest-pose geometry onto the actor's rigid transform slot `[64..87]` with zero crashes or exploding vertices.
- When a slot file is absent, the engine renders a weathered dark-fantasy hooded warrior/assassin fallback silhouette.

### Validate or Install `.glb` Assets
```bash
# Audit current assets/models/ slots (tri count, bone count, animation clips, textures)
python3 malazan-3d/scripts/setup_dark_fantasy_assets.py --check

# Install any downloaded Mixamo / Quaternius / Sketchfab dark-fantasy .glb into a slot
python3 malazan-3d/scripts/setup_dark_fantasy_assets.py --install ~/Downloads/knight.glb --slot boss_commander

# Optional: fetch Khronos CesiumMan.glb (Apache-2.0, 19 bones + walk clip) to verify live GPU skinning immediately
python3 malazan-3d/scripts/setup_dark_fantasy_assets.py --fetch-demo-rig --slot boss_commander
```

## Recommended Realistic Dark-Fantasy Open-Source Sources (glTF/GLB)
1. **Mixamo** (free rigged humanoid dark-fantasy knights, paladins, assassins, mages — export FBX -> Blender -> `.glb` with `<= 64` bones, or keep standard Mixamo skeleton `52–65` bones and decimate finger bones in Blender if >64):
   - `https://www.mixamo.com/`
2. **Sketchfab Dark Fantasy Collection** (download as glTF/GLB, check per-model CC-BY / CC0 license):
   - `https://sketchfab.com/koldfire/collections/dark-fantasy-d6eccca8c8094f6e94c74afb02535d5a`
3. **Quaternius CC0 Medieval / Fantasy Packs** (CC0 `.glb` characters & weapons ready to drop in):
   - `https://quaternius.com/`
4. **The Dark Mod** (CC-BY-NC-SA realistic gothic/dark-fantasy guards, mages & assassins — export from Blender to `.glb`):
   - `https://forums.thedarkmod.com/index.php?/topic/18439-anthro-characters/`
