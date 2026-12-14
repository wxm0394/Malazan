# The Malazan Book of the Fallen — Tactical Core Engine & Reader Tools

> 《玛拉赞落魄之书》（*The Malazan Book of the Fallen*）第一卷《月之花园》（*Gardens of the Moon*）达鲁基斯坦（Darujhistan）战役核心引擎与配套阅读注音工具。

## 仓库结构

- `malazan-engine/`：自研现代 C++20 Sparse-Set ECS + 2.5D Isometric 3D 等距立体战术引擎（SDL3 视口 + 无头回归模式）
- `reader-saas/`：英文原版 EPUB 自动难度分级与 `<ruby>` 生词注音导出工具（FastAPI + React/Vite）

## `malazan-engine` 核心系统（Phase 1–4）

1. **三层立体高程与 3D A\* 寻路**：地下墓穴（Underground）、街面层（Street）、屋顶层（Rooftop）互联，支持下水道铁栅梯垂直通行、战争迷雾（FOV）与高空俯冲暗杀。
2. **多重沃伦法门、奥塔拉尔反魔与次元裂隙**：快班多法门编织、奥塔拉尔反魔压制、施法过载触发阿扎斯警觉与混沌沃伦裂隙（含深渊恶魔入侵）。
3. **达鲁基斯坦蓝火管网与高压瓦斯灾害**：街道路灯与地下高压煤气管网连环引爆，可轰塌立体屋顶。
4. **活化沙盒生态与神器机制**：凤凰客栈 NPC 对话分支（克鲁普、克罗库斯、安诺曼德·雷克）、阵营声望矩阵、德拉格尼普尔黑剑摄魂大车、多阵营街市混战。
5. **莫兰斯炼金锻造、小队协同与 JSON 存档**：莫兰斯地雷/卡瑟巨弹配方合成、工兵布雷与快班火力掩护/米纳斯幻象帷幕、`F5`/`F9` 快速存取档。

### 构建与运行

```bash
# 完整 SDL3 图形视口构建（需安装 libsdl3-dev）
cmake -B build -S malazan-engine
cmake --build build
./build/darujhistan_slice

# 无 SDL3 环境下的无头逻辑回归构建与校验
cmake -B build-headless -S malazan-engine -DMALAZAN_HEADLESS_ONLY=ON
cmake --build build-headless
(cd build-headless && ./darujhistan_slice --headless)
```

### 视口常用快捷键

| 按键 | 功能说明 |
| :--- | :--- |
| `[W, A, S, D]` | 移动 / 屋顶轻功飞跃 / 地下墓穴探索 |
| `[TAB]` / `[G]` | 循环切换 街面 / 屋顶 / 地下墓穴 视角；沿下水道铁栅梯上下穿行 |
| `[1]` / `[2]` / `[3]` | 暗影灼热风暴 / 莫兰斯燃烧弹 / 高空俯冲暗杀 |
| `[4]` / `[5]` | 占卜龙之塔罗牌 / 触发阿扎斯终局封印 |
| `[6]` / `[7]` / `[8/X]` | 德努尔愈合合剂 / 莫兰斯·卡瑟巨弹 / 凝视德拉格尼普尔大车 |
| `[C]` / `[M]` / `[R]` | 莫兰斯炼金工坊 / 工兵布雷 / 呼叫快班小队协同 |
| `[E]` / `[I]` / `[F]` | 与周边 NPC 交谈 / 打开行囊 / 切换战争迷雾 |
| `[F5]` / `[F9]` | 快速存档 / 快速读档 |
| `[SPACE]` / `[ESC]` | 推进世界时间片 / 关闭弹窗或退出 |

## `reader-saas` 快速启动

```bash
# 后端（Python 3.10+）
cd reader-saas/backend
pip install -r requirements.txt
python -m spacy download en_core_web_sm
python setup_db.py
uvicorn main:app --reload --port 8000

# 前端（Node 18+）
cd reader-saas/frontend
npm install
npm run dev
```
