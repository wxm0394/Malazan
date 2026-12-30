# Malazan 3D — Lightweight Cross-Platform C++20 / Vulkan 1.2 Real-Time Renderer & Magic Particle Engine

`malazan-3d/` is a standalone custom 3D engine module for *The Malazan Book of the Fallen: Darujhistan* (coexisting cleanly alongside the 2D tactical engine in `malazan-engine/`), built on **Vulkan 1.2 + MoltenVK Portability + SDL3** with native support for **Linux (Debian/Kali), macOS (Apple Silicon / MoltenVK), and Windows**.

## Phase 1 Implemented Capabilities
- **Cross-Platform Vulkan 1.2 Core**: Automatically enables `VK_KHR_portability_enumeration` / `VK_KHR_portability_subset` for seamless macOS MoltenVK compatibility, prioritizing discrete GPUs (e.g., NVIDIA GTX 1660 Super).
- **Real-Time Multi-Light PBR + Volumetric Fog Scattering**: Cook-Torrance GGX PBR + procedural wet Darujhistan cobblestone normals and puddle roughness + real-time dynamic point lights (4 flickering blue-fire streetlamps + Warren rift core + orbiting arcane orbs + spell detonation flashes) + exponential height night fog with single-scattering halos.
- **128K (131,072) Full-GPU Compute Shader Magic Particles**: Zero Geometry Shaders (100% Metal/MoltenVK compatible), pure GPU 3D Curl Noise turbulence + Warren vortex attraction + ground-bounce sparks + SSBO vertex-pulling velocity-stretched trails.
- **HDR Pipeline + Physical Bloom + ACES Filmic Tone Mapping**: `RGBA16F` offscreen rendering → soft-knee highlight extraction → half-resolution separable dual-pass Gaussian blur → ACES filmic tone mapping to the sRGB swapchain.

## Build & Run

### 1. Debian / Kali Linux
```bash
sudo apt update && sudo apt install -y \
  libvulkan-dev vulkan-validationlayers glslang-tools spirv-tools libglm-dev

cmake -S malazan-3d -B malazan-3d/build -DCMAKE_BUILD_TYPE=Release
cmake --build malazan-3d/build -j"$(nproc)"
ctest --test-dir malazan-3d/build --output-on-failure
./malazan-3d/build/malazan3d_demo
```

### 2. macOS (Apple Silicon / Intel + MoltenVK)
```bash
brew install cmake sdl3 molten-vk vulkan-headers vulkan-loader glslang glm
cmake -S malazan-3d -B malazan-3d/build -DCMAKE_BUILD_TYPE=Release
cmake --build malazan-3d/build -j"$(sysctl -n hw.ncpu)"
./malazan-3d/build/malazan3d_demo
```

### 3. Windows (Vulkan SDK + SDL3)
Install the [Vulkan SDK](https://vulkan.lunarg.com/), then configure via vcpkg or `CMAKE_PREFIX_PATH` pointing to SDL3 and GLM:
```powershell
cmake -S malazan-3d -B malazan-3d/build -DCMAKE_BUILD_TYPE=Release
cmake --build malazan-3d/build --config Release
.\malazan-3d\build\Release\malazan3d_demo.exe
```

## Controls
- `W A S D` / `Q E`: Free camera movement (`Shift` to boost, scroll wheel to adjust speed)
- Hold **Right Mouse Button** + drag: Rotate camera
- `1`: Darujhistan Blue-Fire gas effect
- `2`: Meanas Shadow Warren rift
- `3`: Telas Firestorm
- `Space`: Trigger a Warren magic shockwave in front of the camera (dynamic flash + 32K spark burst)
- `ESC`: Exit
