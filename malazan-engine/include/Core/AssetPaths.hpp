#pragma once
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#ifndef MALAZAN_HEADLESS_ONLY
#include <SDL3/SDL.h>
#endif

namespace Malazan {

// 正式 GUI 构建下优先将默认存档放到系统用户数据目录 (SDL_GetPrefPath)，避免污染源码树
inline const std::string& default_gui_save_dir() {
    static std::string cached = []() -> std::string {
#ifndef MALAZAN_HEADLESS_ONLY
        if (char* pref = SDL_GetPrefPath("MalazanEngine", "Darujhistan")) {
            std::filesystem::path dir = std::filesystem::path(pref) / "saves";
            SDL_free(pref);
            return dir.string();
        }
#endif
        return {};
    }();
    return cached;
}

// 内部辅助：优先按 MALAZAN_SAVE_DIR 环境变量重定向；GUI 模式回退到 SDL_GetPrefPath
inline std::string redirect_save_if_env(const std::string& rel_path) {
    constexpr const char* kSavePrefix = "assets/saves/";
    if (rel_path.rfind(kSavePrefix, 0) != 0) return {};
    std::string filename = rel_path.substr(std::char_traits<char>::length(kSavePrefix));

    const char* env_dir = std::getenv("MALAZAN_SAVE_DIR");
    if (env_dir && env_dir[0] != '\0') {
        return (std::filesystem::path(env_dir) / filename).string();
    }
    const std::string& gui_dir = default_gui_save_dir();
    if (!gui_dir.empty()) {
        return (std::filesystem::path(gui_dir) / filename).string();
    }
    return {};
}

// 统一解析资源与存档相对路径：支持从仓库根目录、malazan-engine/ 或 build*/ 子目录直接启动
inline std::string resolve_asset_path(const std::string& rel_path) {
    namespace fs = std::filesystem;
    if (rel_path.empty()) return rel_path;
    if (std::string redirected = redirect_save_if_env(rel_path); !redirected.empty()) {
        return redirected;
    }
    fs::path p(rel_path);
    if (p.is_absolute() || fs::exists(p)) {
        return rel_path;
    }

    const std::vector<std::string> prefixes = {
        "../",
        "malazan-engine/",
        "../malazan-engine/",
        "../../malazan-engine/"
    };
    for (const auto& pre : prefixes) {
        fs::path cand = fs::path(pre) / p;
        if (fs::exists(cand)) {
            return cand.string();
        }
    }
    return rel_path;
}

// 解析可写存档路径：支持 MALAZAN_SAVE_DIR / SDL_GetPrefPath；否则兼容根目录与子目录
inline std::string resolve_writable_path(const std::string& rel_path) {
    namespace fs = std::filesystem;
    if (rel_path.empty()) return rel_path;
    if (std::string redirected = redirect_save_if_env(rel_path); !redirected.empty()) {
        return redirected;
    }
    fs::path p(rel_path);
    if (p.is_absolute()) return rel_path;
    if (fs::exists("assets") || !fs::exists("malazan-engine/assets")) {
        return rel_path;
    }
    return (fs::path("malazan-engine") / p).string();
}

} // namespace Malazan
