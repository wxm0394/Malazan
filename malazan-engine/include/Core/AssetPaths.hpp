#pragma once
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace Malazan {

// 内部辅助：若设置了 MALAZAN_SAVE_DIR，将 assets/saves/<name> 重定向到独立测试/用户存档目录
inline std::string redirect_save_if_env(const std::string& rel_path) {
    const char* env_dir = std::getenv("MALAZAN_SAVE_DIR");
    if (!env_dir || env_dir[0] == '\0') return {};
    constexpr const char* kSavePrefix = "assets/saves/";
    if (rel_path.rfind(kSavePrefix, 0) == 0) {
        std::filesystem::path base(env_dir);
        std::string filename = rel_path.substr(std::char_traits<char>::length(kSavePrefix));
        return (base / filename).string();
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

// 解析可写存档路径：支持 MALAZAN_SAVE_DIR 隔离测试存档；否则兼容根目录与子目录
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
