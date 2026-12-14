# The Malazan Book of the Fallen — Tactical Core Engine

> 《玛拉赞落魄之书》（*The Malazan Book of the Fallen*）第一卷《月之花园》（*Gardens of the Moon*）达鲁基斯坦（Darujhistan）战役核心引擎。
> 架构：自研现代 C++20 Sparse-Set ECS + 2.5D Isometric 3D 等距立体图形渲染（SDL3 + 可选 SDL3_ttf 原生中文渲染） + 能量时间片驱动 + JSON 数据驱动。

## 核心系统（Phase 1–5）

1. **三区块无缝大世界切换（`WorldManager`）**：
   - **凤凰客栈城区（Phoenix Inn Quarter）**：青石瓦顶、富商露台、蓝火路灯街区。
   - **达鲁基斯坦古墓（Darujhistan Catacombs）**：高压煤气主干管网、易爆瓦斯云、阿扎斯灵根节点。
   - **加德罗比丘陵墓冢（Gadrobi Hills Barrow）**：暴君雷斯特破封荒原与远古地底封印墓室。
   - 靠近金色传送门光柱按 `[P]` 即可携带随行小队（快班）无缝切图，并同步切换高程与战争迷雾（FOV），存档自动记录当前区块。
2. **原生 UTF-8 中文 GUI 渲染（`SDL3_ttf` + 自动降级）**：
   - CMake 自动探测 `sdl3-ttf`，启用后自动加载系统或 `assets/fonts/` 下的中文字体（Noto Sans CJK / 文泉驿 / PingFang / 微软雅黑）并通过纹理缓存高效渲染中文日志、对话与 HUD。
   - 未安装 `libsdl3-ttf-dev` 时自动降级为内置全套 ASCII 8x8 点阵字体，完整中文日志同步输出至终端。
3. **三层立体高程、沃伦反噬与灾害系统**：
   - 3D A\* 立体寻路（下水道铁栅梯直连街面与地下）、FOV 战争迷雾、高空俯冲暗杀、奥塔拉尔反魔、蓝火与高压瓦斯连环云爆、沃伦裂隙与恶魔入侵。
4. **沙盒生态、炼金锻造与小队协同**：
   - 凤凰客栈 NPC 对话分支、阵营声望矩阵、德拉格尼普尔黑剑摄魂大车、龙之塔罗牌、三幕主线、莫兰斯炼金锻造、工兵布雷与快班火力掩护/米纳斯帷幕、JSON 无损存取档。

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

# 无 SDL3 环境下的无头回归测试构建
cmake -B build-headless -S malazan-engine -DMALAZAN_HEADLESS_ONLY=ON
cmake --build build-headless
(cd build-headless && ./darujhistan_slice --headless)
```

## 视口操作快捷键

| 按键 | 功能说明 |
| :--- | :--- |
| `[W, A, S, D]` | 移动 / 屋顶轻功飞跃 / 地下墓穴探索 |
| `[P]` | 穿过附近金色传送门光柱，跨区块无缝切换地图 |
| `[TAB]` / `[G]` | 循环切换 街面 / 屋顶 / 地下墓穴 视角；沿下水道铁栅梯上下穿行 |
| `[1]` / `[2]` / `[3]` | 暗影灼热风暴 / 莫兰斯燃烧弹 / 高空俯冲暗杀 |
| `[4]` / `[5]` | 占卜龙之塔罗牌 / 触发阿扎斯终局封印 |
| `[6]` / `[7]` / `[8/X]` | 德努尔愈合合剂 / 莫兰斯·卡瑟巨弹 / 凝视德拉格尼普尔大车 |
| `[C]` / `[M]` / `[R]` | 莫兰斯炼金工坊 / 工兵布雷 / 呼叫快班小队协同 |
| `[E]` / `[I]` / `[F]` | 与周边 NPC 交谈 / 打开行囊 / 切换战争迷雾 |
| `[F5]` / `[F9]` | 快速存档 / 快速读档（含当前所在区块） |
| `[SPACE]` / `[ESC]` | 推进世界时间片 / 关闭弹窗或退出 |
