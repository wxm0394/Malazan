#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace Malazan {

// 统一解析资源与存档相对路径：支持从仓库根目录、malazan-engine/ 或 build*/ 子目录直接启动
inline std::string resolve_asset_path(const std::string& rel_path) {
    namespace fs = std::filesystem;
    if (rel_path.empty()) return rel_path;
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

// 解析可写存档路径：若当前目录无 assets/ 但存在 malazan-engine/assets/，自动定位到后者
inline std::string resolve_writable_path(const std::string& rel_path) {
    namespace fs = std::filesystem;
    if (rel_path.empty()) return rel_path;
    fs::path p(rel_path);
    if (p.is_absolute()) return rel_path;
    if (fs::exists("assets") || !fs::exists("malazan-engine/assets")) {
        return rel_path;
    }
    return (fs::path("malazan-engine") / p).string();
}

} // namespace Malazan
