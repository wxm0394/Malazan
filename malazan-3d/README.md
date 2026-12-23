# Malazan 3D — 轻量化跨平台 C++20 / Vulkan 1.2 实时渲染与魔法粒子引擎

`malazan-3d/` 是《玛拉赞落魄之书：达鲁基斯坦》的独立自研 3D 引擎模块（与 2D 战术引擎 `malazan-engine/` 并存，互不干扰），基于 **Vulkan 1.2 + MoltenVK Portability + SDL3**，原生兼容 **Linux（Debian/Kali）、macOS（Apple Silicon / MoltenVK）与 Windows**。

## Phase 1 已落地能力
- **跨平台 Vulkan 1.2 渲染底座**：自动启用 `VK_KHR_portability_enumeration` / `VK_KHR_portability_subset`（macOS MoltenVK 无缝兼容），物理设备优先锁定独立显卡（如 NVIDIA GTX 1660 Super）。
- **实时多光源 PBR + 体积雾散射**：Cook-Torrance GGX PBR + 程序化湿润达鲁基斯坦石板路法线/水洼粗糙度 + 实时动态点光源（4 盏闪烁蓝火路灯 + 沃伦裂隙核心 + 环绕魔光球 + 施法爆燃闪光）+ 高度指数夜雾与单次散射光晕。
- **128K（131,072）全 GPU Compute Shader 魔法粒子**：零 Geometry Shader（100% 兼容 Metal/MoltenVK），纯 GPU 3D Curl Noise 湍流 + 沃伦旋涡吸引 + 地面碰撞弹跳火花 + SSBO 顶点拉取速度拉伸拖尾。
- **HDR 渲染管线 + 物理泛光 + ACES Filmic 色调映射**：`RGBA16F` 离屏渲染 → Soft-Knee 高光提取 → 半分辨率分离高斯双轮模糊 → ACES 电影级色调映射输出至 SRGB 交换链。

## 构建与运行

### 1. Debian / Kali Linux
```bash
sudo apt update && sudo apt install -y \
  libvulkan-dev vulkan-validationlayers glslang-tools spirv-tools libglm-dev

cmake -S malazan-3d -B malazan-3d/build -DCMAKE_BUILD_TYPE=Release
cmake --build malazan-3d/build -j"$(nproc)"
ctest --test-dir malazan-3d/build --output-on-failure
./malazan-3d/build/malazan3d_demo
```

### 2. macOS（Apple Silicon / Intel + MoltenVK）
```bash
brew install cmake sdl3 molten-vk vulkan-headers vulkan-loader glslang glm
cmake -S malazan-3d -B malazan-3d/build -DCMAKE_BUILD_TYPE=Release
cmake --build malazan-3d/build -j"$(sysctl -n hw.ncpu)"
./malazan-3d/build/malazan3d_demo
```

### 3. Windows（Vulkan SDK + SDL3）
安装 [Vulkan SDK](https://vulkan.lunarg.com/) 后，使用 vcpkg 或预设 `CMAKE_PREFIX_PATH` 指向 SDL3 与 GLM：
```powershell
cmake -S malazan-3d -B malazan-3d/build -DCMAKE_BUILD_TYPE=Release
cmake --build malazan-3d/build --config Release
.\malazan-3d\build\Release\malazan3d_demo.exe
```

## 交互键位
- `W A S D` / `Q E`：自由漫游（`Shift` 加速，滚轮调速）
- 按住 **鼠标右键** 拖动：旋转视角
- `1`：达鲁基斯坦蓝火煤气（Blue-Fire）
- `2`：暗影沃伦裂隙（Meanas）
- `3`：泰卢斯烈焰风暴（Telas）
- `Space`：在镜头前方释放沃伦魔法爆燃冲击波（实时动态闪光 + 32K 火星喷发）
- `ESC`：退出
