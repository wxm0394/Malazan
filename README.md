# The Malazan Book of the Fallen — Tactical Core Engine

> 《玛拉赞落魄之书》（*The Malazan Book of the Fallen*）第一卷《月之花园》（*Gardens of the Moon*）达鲁基斯坦（Darujhistan）战役核心引擎。
> 架构：自研现代 C++20 强类型代际 Sparse-Set ECS + 2.5D Isometric 3D 等距立体图形渲染（SDL3 + 可选 SDL3_ttf 原生中文渲染） + 能量时间片驱动 + JSON 数据驱动（`actors.json` / `spells.json` / `recipes.json`）。

## 核心系统

1. **五区块无缝大世界切换（`WorldManager`）**：
   - **凤凰客栈城区（Phoenix Inn Quarter）**：青石瓦顶、富商露台、蓝火路灯街区。
   - **达鲁基斯坦古墓（Darujhistan Catacombs）**：高压煤气主干管网、易爆瓦斯云、阿扎斯灵根节点。
   - **加德罗比丘陵墓冢（Gadrobi Hills Barrow）**：暴君雷斯特破封荒原与远古地底封印墓室。
   - **西蒙迪贵族庄园（Majesty Hall Estate）**：高阶炼金师巴鲁克与帝国副官洛恩。
   - **蓝湖畔·漂浮城影（Lake Azur Shore）**：帕兰、拉利克、阿普萨拉与暗影猎犬。
   - 靠近金色传送门光柱按 `[P]` 即可携带随行小队无缝切图，并同步切换高程与战争迷雾（FOV），存档自动记录当前区块与自动存档。
2. **原生 UTF-8 中文 GUI 渲染（`SDL3_ttf` + 自动降级）**：
   - CMake 自动探测 `sdl3-ttf`，启用后自动加载系统或 `assets/fonts/` 下的中文字体（Noto Sans CJK / 文泉驿 / PingFang / 微软雅黑）并通过纹理缓存高效渲染中文日志、对话与 HUD。
   - 未安装 `libsdl3-ttf-dev` 时自动降级为内置全套 ASCII 8x8 点阵字体，完整中文日志同步输出至终端。
3. **三层立体高程、统一伤害管线、沃伦法术栏与灾害系统**：
   - 3D A\* 立体寻路（下水道铁栅梯直连街面与地下）、FOV 战争迷雾、高空俯冲暗杀、限时隐匿与破隐、奥塔拉尔反魔、蓝火与高压瓦斯连环云爆、沃伦裂隙与恶魔入侵。
   - 全部伤害路径统一经由 `CombatSystem::apply_damage` 结算冰甲吸收、声望与敌对掉落；法术由 `assets/data/spells.json` 驱动并支持 `[1]` 法术栏选择。
4. **沙盒生态、炼金锻造与事务性存取档**：
   - 凤凰客栈与跨区 NPC 对话分支、阵营声望矩阵、德拉格尼普尔黑剑摄魂大车、龙之塔罗牌、三幕主线、莫兰斯炼金锻造、三人小队主控切换与协同、JSON 事务性无损存取档（失败自动回滚实体、世界状态与地图）。

## 依赖与构建

### 依赖环境
- C++20 编译器（GCC 12+ / Clang 17+ / MSVC）
- CMake 3.20+
- SDL3（`libsdl3-dev`）
- 可选：`libsdl3-ttf-dev` + 中文字体（如 `fonts-noto-cjk`，开启窗口内原生中文渲染）

### 编译与运行

```bash
# 完整 SDL3 图形视口构建（自动探测 SDL3_ttf）
cmake -B build -S malazan-engine
cmake --build build
./build/darujhistan_slice

# 无 SDL3 环境下的无头构建与全量回归测试
cmake -B build-headless -S malazan-engine -DMALAZAN_HEADLESS_ONLY=ON
cmake --build build-headless
ctest --test-dir build-headless --output-on-failure
(cd build-headless && ./darujhistan_slice --headless)

# ASan / UBSan 严格检查（开启 -Werror 与 -Wconversion）
cmake -B build-asan -S malazan-engine -DMALAZAN_HEADLESS_ONLY=ON \
  -DCMAKE_CXX_FLAGS="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Werror"
cmake --build build-asan
ctest --test-dir build-asan --output-on-failure
(cd build-asan && ./darujhistan_slice --headless)
```

### 存档目录环境变量（`MALAZAN_SAVE_DIR`）
- 默认情况下，图形模式将快速存档与自动存档写入运行目录下的 `assets/saves/`。
- 设置环境变量 `MALAZAN_SAVE_DIR=/path/to/saves` 可将所有读写档路径重定向至指定目录：
  ```bash
  MALAZAN_SAVE_DIR=/tmp/malazan_saves ./build/darujhistan_slice
  ```
- 在 Linux/macOS 上运行 `--headless` 回归测试且未显式设置 `MALAZAN_SAVE_DIR` 时，引擎会自动将测试存档重定向至系统临时目录，避免覆盖本地图形模式的快速存档。

## 视口操作快捷键

| 按键 | 功能说明 |
| :--- | :--- |
| `[W, A, S, D]` | 移动 / 屋顶轻功飞跃 / 地下墓穴探索 |
| `[P]` | 穿过附近金色传送门光柱，跨区块无缝切换地图 |
| `[TAB]` / `[G]` | 循环切换 街面 / 屋顶 / 地下墓穴 视角；沿下水道铁栅梯上下穿行 |
| `[1]` / `[2]` / `[3]` | 打开沃伦法术栏（数字键选法术） / 莫兰斯燃烧弹 / 高空俯冲暗杀 |
| `[4]` / `[5]` | 占卜龙之塔罗牌 / 触发阿扎斯终局封印 |
| `[6]` / `[7]` / `[8/X]` | 德努尔愈合合剂 / 莫兰斯·卡瑟巨弹 / 凝视或召唤德拉格尼普尔大车 |
| `[C]` / `[M]` / `[R]` | 莫兰斯炼金工坊 / 工兵布雷 / 呼叫快本小队协同（阵亡时重读自动存档） |
| `[Y]` / `[T]` / `[K]` / `[H]` | 切换小队主控 / 切换三人阵型 / 小队合击 / 警戒伏击 |
| `[E]` / `[I]` / `[F]` / `[V]` | 与周边 NPC 交谈 / 打开行囊 / 切换战争迷雾 / 静音开关 |
| `[F5]` / `[F9]` | 快速存档 / 快速读档（含当前所在区块） |
| `[SPACE]` / `[ESC]` | 推进世界时间片 / 关闭弹窗或退出 |

## 原著术语译名对照表

为避免后续新增剧情、道具或文本时出现译名混用，本项目统一采用以下对照约定（角色逻辑均已绑定 `actor_id`，译名调整不影响判定）：

| 英文原名 | 统一中文译名 | 说明 |
| :--- | :--- | :--- |
| Malazan | 玛拉赞 | 帝国与系列总称（不用“马兰赞”） |
| Darujhistan | 达鲁基斯坦 | 自由城邦名称（不用“达鲁吉斯坦”） |
| Bridgeburners (9th Squad) | 焚桥者（第九小队） | 威士忌杰克所率精锐老兵小队（不用“破桥军”“第九军团”） |
| Quick Ben | 快本 | 焚桥者高阶法师（不用“快班”） |
| T'lan Imass | 泰兰·伊玛斯 | 上古不死种族与古冢武士 |
| Tellann | 提兰 | 上古荒火沃伦（如“提兰太古火浪”，与种族“泰兰”区分） |
| Tiste Andii | 提斯·安迪尔 | 阿诺曼德·雷克统领的黑夜之子（不用“提斯特·安迪”） |
| Finnest | 精魄 | 贾格特暴君封存力量的橡果/容器（不用“精力果”） |
| Moon's Spawn | 漂浮城 | 悬浮于蓝湖之上的黑曜石要塞 |
| Dragnipur | 德拉格尼普尔 | 阿诺曼德·雷克所持摄魂黑剑 |
| Warren / Otataral / Azath | 沃伦 / 奥塔拉尔 / 阿扎斯 | 法门体系 / 反魔铁矿 / 吞噬失控神力的古屋 |

## 许可证与同人声明

- **非官方同人声明**：本项目为受 Steven Erikson《玛拉赞落魄之书：月之花园》（*The Malazan Book of the Fallen: Gardens of the Moon*）启发的非商业、非官方粉丝同人技术实验作品，与原作者及出版方无任何官方关联。
- **引擎代码许可**：本仓库自研 C++20 引擎源代码基于 [MIT License](LICENSE) 开源。
- **内置字体许可**：仓库随附字体 `malazan-engine/assets/fonts/NotoSansSC-Malazan.otf` 基于 SIL Open Font License 1.1 发布，完整许可文本见 [malazan-engine/assets/fonts/OFL.txt](malazan-engine/assets/fonts/OFL.txt)。
