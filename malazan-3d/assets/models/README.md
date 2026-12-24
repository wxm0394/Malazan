# Malazan 3D — Drop-In Realistic Dark-Fantasy `.glb` Slots

`malazan3d_demo` automatically scans `malazan-3d/assets/models/` at startup and binds any matching `.glb` / `.gltf` file (including embedded PNG/JPEG `baseColorTexture`) into the real-time FP-ARPG combat loop:

| Filename | Slot | Auto-Normalized Size |
|---|---|---|
| `enemy_claw.glb` | Imperial Claw Assassins / Scouts | `1.85 m` tall |
| `boss_commander.glb` | Wave 3 Boss (`Claw Commander`) | `2.25 m` tall |
| `ally_mage.glb` | Allied fighters / Quick Ben | `1.82 m` tall |
| `weapon_blade.glb` | First-person held Darujhistan blade | `0.82 m` long |

When a slot file is absent, the engine renders a role-differentiated sculpted dark-fantasy fallback silhouette (hooded cloak, glowing Warren staff for ranged mages, twin curved blades for melee).

## Recommended Realistic Dark-Fantasy Open-Source Sources (glTF/GLB)
1. **Sketchfab Dark Fantasy Collection** (download as glTF/GLB, check per-model CC-BY / CC0 license):
   - `https://sketchfab.com/koldfire/collections/dark-fantasy-d6eccca8c8094f6e94c74afb02535d5a`
2. **Poly Haven** (CC0 PBR sculptures & medieval props, export as `.glb`):
   - `https://polyhaven.com/a/gothic_statue`
3. **The Dark Mod** (CC-BY-NC-SA realistic gothic/dark-fantasy guards, mages & assassins — export from Blender to `.glb`):
   - `https://forums.thedarkmod.com/index.php?/topic/18439-anthro-characters/`
