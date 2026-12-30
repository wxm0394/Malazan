# The Malazan Book of the Fallen — Tactical Core Engine

> Tactical core engine for the Darujhistan campaign from *The Malazan Book of the Fallen*, Book 1: *Gardens of the Moon*.
> Architecture: custom modern C++20 strongly typed generational Sparse-Set ECS + 2.5D isometric 3D graphics rendering (SDL3 + optional SDL3_ttf native CJK/UTF-8 text rendering) + energy time-slice simulation + JSON data-driven definitions (`actors.json` / `spells.json` / `recipes.json`).

## Core Systems

1. **Five-Zone Seamless World Transitions (`WorldManager`)**:
   - **Phoenix Inn Quarter**: Slate-tiled rooftops, noble terraces, and blue-fire gaslit streets.
   - **Darujhistan Catacombs**: High-pressure gas mains, volatile gas clouds, and Azath root nodes.
   - **Gadrobi Hills Barrow**: Unsealed wasteland of the Jaghut Tyrant Raest and ancient subterranean seal chamber.
   - **Majesty Hall Estate**: High Alchemist Baruk and Adjunct Lorn.
   - **Lake Azur Shore**: Paran, Rallick, Apsalar, and the Hounds of Shadow beneath Moon's Spawn.
   - Approach a golden portal pillar and press `[P]` to transition seamlessly with your squad, automatically updating elevation layers, fog of war (FOV), and autosaves.
2. **Native UTF-8 GUI Text Rendering (`SDL3_ttf` + Automatic Fallback)**:
   - CMake automatically detects `sdl3-ttf` and loads system or `assets/fonts/` fonts (Noto Sans CJK / WenQuanYi / PingFang / Microsoft YaHei) with texture caching for logs, dialogue, and HUD rendering.
   - When `libsdl3-ttf-dev` is unavailable, automatically falls back to the built-in 8x8 ASCII bitmap font while mirroring full UTF-8 logs to the terminal.
3. **3-Layer Vertical Elevation, Unified Damage Pipeline, Warren Spellbar & Hazard Systems**:
   - 3D A* pathfinding across street, rooftop, and subterranean levels (connected by sewer grate ladders), FOV fog of war, aerial plunge assassinations, timed stealth & reveal, Otataral anti-magic, cascading blue-fire and pressurized gas explosions, and Warren rifts / demon incursions.
   - All damage flows through `CombatSystem::apply_damage` (ice-armor absorption, reputation updates, and hostile loot drops); spells are driven by `assets/data/spells.json` and selectable via the `[1]` Warren spellbar.
4. **Sandbox Ecology, Alchemy Crafting & Transactional Save/Load**:
   - Branching NPC dialogues across the Phoenix Inn and other zones, faction reputation matrix, Dragnipur soul-wagon mechanics, Deck of Dragons divination, three-act main questline, Moranth munition crafting, 3-character squad switching and synergy, and transactional JSON save/load (automatically rolls back entities, world state, and map state on failure).

## Dependencies & Build

### Prerequisites
- C++20 compiler (GCC 12+ / Clang 17+ / MSVC)
- CMake 3.20+
- SDL3 (`libsdl3-dev`)
- Optional: `libsdl3-ttf-dev` + UTF-8/CJK fonts (e.g., `fonts-noto-cjk`) for in-window TrueType rendering

### Build & Run

```bash
# Full SDL3 graphical viewport build (auto-detects SDL3_ttf)
cmake -B build -S malazan-engine
cmake --build build
./build/darujhistan_slice

# Headless build & full regression suite (no SDL3 required)
cmake -B build-headless -S malazan-engine -DMALAZAN_HEADLESS_ONLY=ON
cmake --build build-headless
ctest --test-dir build-headless --output-on-failure
(cd build-headless && ./darujhistan_slice --headless)

# Strict ASan / UBSan verification (-Werror and -Wconversion enabled)
cmake -B build-asan -S malazan-engine -DMALAZAN_HEADLESS_ONLY=ON \
  -DCMAKE_CXX_FLAGS="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Werror"
cmake --build build-asan
ctest --test-dir build-asan --output-on-failure
(cd build-asan && ./darujhistan_slice --headless)
```

### Save Directory Environment Variable (`MALAZAN_SAVE_DIR`)
- By default, graphical mode writes quick saves and autosaves to `assets/saves/` under the working directory.
- Set `MALAZAN_SAVE_DIR=/path/to/saves` to redirect all save/load I/O:
  ```bash
  MALAZAN_SAVE_DIR=/tmp/malazan_saves ./build/darujhistan_slice
  ```
- When running `--headless` regression tests on Linux/macOS without `MALAZAN_SAVE_DIR` set, the engine automatically redirects test saves to the system temp directory to avoid overwriting local graphical quick saves.

## Viewport Controls

| Key | Action |
| :--- | :--- |
| `[W, A, S, D]` | Move / rooftop leap / catacomb traversal |
| `[P]` | Step through a nearby golden portal pillar to travel between zones |
| `[TAB]` / `[G]` | Cycle Street / Rooftop / Catacomb elevation view; climb sewer grate ladders |
| `[1]` / `[2]` / `[3]` | Open Warren spellbar (number keys to cast) / Moranth incendiary / aerial plunge assassination |
| `[4]` / `[5]` | Deck of Dragons divination / trigger Azath endgame seal |
| `[6]` / `[7]` / `[8/X]` | Denul healing elixir / Moranth cusser / gaze into or summon Dragnipur's wagon |
| `[C]` / `[M]` / `[R]` | Moranth alchemy bench / sapper mines / call Quick Ben squad synergy (or reload autosave on death) |
| `[Y]` / `[T]` / `[K]` / `[H]` | Switch active squad member / cycle squad formation / coordinated strike / ambush overwatch |
| `[E]` / `[I]` / `[F]` / `[V]` | Talk to nearby NPC / open inventory / toggle fog of war / mute audio |
| `[F5]` / `[F9]` | Quick save / quick load (preserves current zone) |
| `[SPACE]` / `[ESC]` | Advance world time-slice / close modal or exit |

## Lore Terminology Reference

All character logic binds to canonical `actor_id` keys; the following terminology table documents the canonical names used across quests, items, and localized assets:

| Canonical English Term | Localized Reference | Notes |
| :--- | :--- | :--- |
| Malazan | 玛拉赞 | Empire and series title |
| Darujhistan | 达鲁基斯坦 | Free City |
| Bridgeburners (9th Squad) | 焚桥者（第九小队） | Whiskeyjack's veteran squad |
| Quick Ben | 快本 | Bridgeburners High Mage |
| T'lan Imass | 泰兰·伊玛斯 | Ancient undead race and barrow warriors |
| Tellann | 提兰 | Elder Warren of Fire |
| Tiste Andii | 提斯·安迪尔 | Children of Darkness led by Anomander Rake |
| Finnest | 精魄 | Vessel containing the Jaghut Tyrant's stored power |
| Moon's Spawn | 漂浮城 | Floating obsidian fortress above Lake Azur |
| Dragnipur | 德拉格尼普尔 | Anomander Rake's soul-binding black sword |
| Warren / Otataral / Azath | 沃伦 / 奥塔拉尔 / 阿扎斯 | Magic system / anti-magic ore / houses binding rogue power |

## License & Fan Project Notice

- **Unofficial Fan Project**: This repository is a non-commercial, unofficial technical fan experiment inspired by Steven Erikson's *The Malazan Book of the Fallen: Gardens of the Moon*, with no official affiliation with the author or publishers.
- **Engine Source License**: Original C++20 engine code in this repository is licensed under the [MIT License](LICENSE).
- **Bundled Font License**: `malazan-engine/assets/fonts/NotoSansSC-Malazan.otf` is distributed under the SIL Open Font License 1.1; see [malazan-engine/assets/fonts/OFL.txt](malazan-engine/assets/fonts/OFL.txt).
