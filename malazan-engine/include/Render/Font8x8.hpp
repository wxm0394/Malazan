#pragma once
#include <SDL3/SDL.h>
#ifdef MALAZAN_HAS_SDL3_TTF
#include <SDL3_ttf/SDL_ttf.h>
#endif

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Malazan {

// UTF-8 安全按字节上限截断，避免切破多字节中文字符导致乱码
inline std::string utf8_truncate(std::string_view text, size_t max_bytes) {
    if (text.size() <= max_bytes) {
        return std::string(text);
    }
    size_t len = max_bytes;
    while (len > 0 && (static_cast<unsigned char>(text[len]) & 0xC0) == 0x80) {
        --len;
    }
    return std::string(text.substr(0, len));
}

// 双后端字体渲染器：
// 1. 优先使用 SDL3_ttf 加载系统/项目内中文字体，实现原生 UTF-8 中文抗锯齿渲染与纹理缓存；
// 2. 无 SDL3_ttf 或未找到系统字体时，自动降级为内置全套 ASCII 8x8 点阵字体。
class FontRenderer {
public:
    static bool init_ttf(const std::string& custom_font_path = "") {
#ifdef MALAZAN_HAS_SDL3_TTF
        if (s_ttf_ready) return true;
        if (!TTF_Init()) {
            SDL_Log("TTF_Init failed: %s (falling back to 8x8 bitmap font)", SDL_GetError());
            return false;
        }

        std::vector<std::string> candidates;
        if (!custom_font_path.empty()) {
            candidates.push_back(custom_font_path);
        }
        // 项目内置轻量开源中文字体优先（零宿主机字体依赖）
        candidates.push_back("assets/fonts/NotoSansSC-Malazan.otf");
        candidates.push_back("../assets/fonts/NotoSansSC-Malazan.otf");
        candidates.push_back("malazan-engine/assets/fonts/NotoSansSC-Malazan.otf");
        candidates.push_back("assets/fonts/NotoSansCJK-Regular.ttc");
        candidates.push_back("assets/fonts/SourceHanSansSC-Regular.otf");
        candidates.push_back("assets/fonts/font.ttf");
        // Linux 常见中文字体（Debian / Kali / Ubuntu / Arch / Fedora）
        candidates.push_back("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc");
        candidates.push_back("/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc");
        candidates.push_back("/usr/share/fonts/truetype/noto/NotoSansSC-Regular.otf");
        candidates.push_back("/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc");
        candidates.push_back("/usr/share/fonts/truetype/wqy/wqy-microhei.ttc");
        candidates.push_back("/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf");
        candidates.push_back("/usr/share/fonts/truetype/arphic/uming.ttc");
        candidates.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
        // macOS & Windows 常见中文字体
        candidates.push_back("/System/Library/Fonts/PingFang.ttc");
        candidates.push_back("/System/Library/Fonts/STHeiti Medium.ttc");
        candidates.push_back("C:/Windows/Fonts/msyh.ttc");
        candidates.push_back("C:/Windows/Fonts/simhei.ttf");

        for (const auto& path : candidates) {
            if (std::filesystem::exists(path)) {
                TTF_Font* probe = TTF_OpenFont(path.c_str(), 16.0f);
                if (probe) {
                    s_font_path = path;
                    s_fonts[16] = probe;
                    s_ttf_ready = true;
                    SDL_Log("Native CJK TTF font loaded: %s", path.c_str());
                    return true;
                }
            }
        }

        SDL_Log("No CJK TTF font found on system; falling back to 8x8 bitmap font.");
        TTF_Quit();
        return false;
#else
        (void)custom_font_path;
        return false;
#endif
    }

    static void shutdown_ttf() {
#ifdef MALAZAN_HAS_SDL3_TTF
        for (auto& [key, entry] : s_tex_cache) {
            if (entry.texture) {
                SDL_DestroyTexture(entry.texture);
            }
        }
        s_tex_cache.clear();

        for (auto& [sz, font] : s_fonts) {
            if (font) {
                TTF_CloseFont(font);
            }
        }
        s_fonts.clear();

        if (s_ttf_ready) {
            TTF_Quit();
            s_ttf_ready = false;
        }
        s_font_path.clear();
#endif
    }

    [[nodiscard]] static bool is_ttf_active() {
#ifdef MALAZAN_HAS_SDL3_TTF
        return s_ttf_ready;
#else
        return false;
#endif
    }

    [[nodiscard]] static const std::string& active_font_path() {
        return s_font_path;
    }

    static void draw_char(SDL_Renderer* renderer, char c, float x, float y, float scale, SDL_Color color) {
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);

        uint8_t glyph[8] = {0};
        get_glyph_data(c, glyph);

        for (int r = 0; r < 8; ++r) {
            uint8_t row = glyph[r];
            for (int col = 0; col < 8; ++col) {
                if ((row >> (7 - col)) & 1) {
                    SDL_FRect pixel_rect{x + static_cast<float>(col) * scale, y + static_cast<float>(r) * scale, scale, scale};
                    SDL_RenderFillRect(renderer, &pixel_rect);
                }
            }
        }
    }

    // 将 UTF-8 字符串转换为可在 8x8 ASCII 降级字体中紧凑清晰显示的文本
    static std::string normalize_for_bitmap(std::string_view text) {
        std::string out;
        out.reserve(text.size());
        bool last_was_space = false;

        auto push_ascii = [&](char ch) {
            if (ch == ' ') {
                if (!out.empty() && !last_was_space) {
                    out.push_back(' ');
                    last_was_space = true;
                }
            } else {
                out.push_back(ch);
                last_was_space = false;
            }
        };

        for (size_t i = 0; i < text.size(); ) {
            unsigned char b = static_cast<unsigned char>(text[i]);
            if (b < 0x80) {
                push_ascii(static_cast<char>(b));
                ++i;
                continue;
            }

            uint32_t cp = 0;
            size_t seq_len = 1;
            if ((b & 0xE0) == 0xC0 && i + 1 < text.size()) {
                cp = ((b & 0x1F) << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3F);
                seq_len = 2;
            } else if ((b & 0xF0) == 0xE0 && i + 2 < text.size()) {
                cp = ((b & 0x0F) << 12) |
                     ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 6) |
                     (static_cast<unsigned char>(text[i + 2]) & 0x3F);
                seq_len = 3;
            } else if ((b & 0xF8) == 0xF0 && i + 3 < text.size()) {
                cp = ((b & 0x07) << 18) |
                     ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 12) |
                     ((static_cast<unsigned char>(text[i + 2]) & 0x3F) << 6) |
                     (static_cast<unsigned char>(text[i + 3]) & 0x3F);
                seq_len = 4;
            }
            i += seq_len;

            switch (cp) {
                case 0x3010: push_ascii('['); break;
                case 0x3011: push_ascii(']'); break;
                case 0xFF08: push_ascii('('); break;
                case 0xFF09: push_ascii(')'); break;
                case 0xFF1A: push_ascii(':'); break;
                case 0xFF0C: push_ascii(','); break;
                case 0x3002: push_ascii('.'); break;
                case 0xFF01: push_ascii('!'); break;
                case 0xFF1F: push_ascii('?'); break;
                case 0x00B7: push_ascii('.'); break;
                case 0x2014: push_ascii('-'); break;
                case 0x201C: case 0x201D: push_ascii('"'); break;
                case 0x3000: push_ascii(' '); break;
                default: push_ascii(' '); break;
            }
        }

        while (!out.empty() && out.back() == ' ') out.pop_back();
        if (out.empty() && !text.empty()) {
            return "[LOG - SEE CONSOLE]";
        }
        return out;
    }

    static void draw_text(SDL_Renderer* renderer, std::string_view text, float x, float y, float scale, SDL_Color color) {
        if (text.empty()) return;

#ifdef MALAZAN_HAS_SDL3_TTF
        if (s_ttf_ready) {
            draw_text_ttf(renderer, text, x, y, scale, color);
            return;
        }
#endif
        std::string normalized = normalize_for_bitmap(text);
        float cur_x = x;
        float cur_y = y;
        for (char c : normalized) {
            if (c == '\n') {
                cur_x = x;
                cur_y += 10.0f * scale;
                continue;
            }
            draw_char(renderer, c, cur_x, cur_y, scale, color);
            cur_x += 8.0f * scale;
        }
    }

private:
#ifdef MALAZAN_HAS_SDL3_TTF
    struct CachedTexture {
        SDL_Texture* texture{nullptr};
        float w{0.0f};
        float h{0.0f};
    };

    static TTF_Font* get_font_for_size(int pt_size) {
        auto it = s_fonts.find(pt_size);
        if (it != s_fonts.end()) return it->second;
        TTF_Font* font = TTF_OpenFont(s_font_path.c_str(), static_cast<float>(pt_size));
        if (font) {
            s_fonts[pt_size] = font;
        }
        return font;
    }

    static void draw_text_ttf(SDL_Renderer* renderer, std::string_view text, float x, float y, float scale, SDL_Color color) {
        int pt_size = std::clamp(static_cast<int>(scale * 11.0f), 11, 36);
        TTF_Font* font = get_font_for_size(pt_size);
        if (!font) return;

        float cur_y = y;
        size_t start = 0;
        while (start < text.size()) {
            size_t end = text.find('\n', start);
            if (end == std::string_view::npos) end = text.size();
            std::string_view line = text.substr(start, end - start);

            if (!line.empty()) {
                std::string key;
                key.reserve(line.size() + 24);
                key.append(std::to_string(pt_size)).push_back('|');
                key.append(std::to_string(color.r)).push_back(',');
                key.append(std::to_string(color.g)).push_back(',');
                key.append(std::to_string(color.b)).push_back(',');
                key.append(std::to_string(color.a)).push_back('|');
                key.append(line);

                auto it = s_tex_cache.find(key);
                if (it == s_tex_cache.end()) {
                    // 控制缓存上限，避免长局游戏显存膨胀
                    if (s_tex_cache.size() >= 512) {
                        for (auto& [k, e] : s_tex_cache) {
                            if (e.texture) SDL_DestroyTexture(e.texture);
                        }
                        s_tex_cache.clear();
                    }

                    SDL_Surface* surf = TTF_RenderText_Blended(font, line.data(), line.size(), color);
                    if (surf) {
                        SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
                        CachedTexture entry{tex, static_cast<float>(surf->w), static_cast<float>(surf->h)};
                        SDL_DestroySurface(surf);
                        it = s_tex_cache.emplace(std::move(key), entry).first;
                    }
                }

                if (it != s_tex_cache.end() && it->second.texture) {
                    SDL_FRect dst{x, cur_y, it->second.w, it->second.h};
                    SDL_RenderTexture(renderer, it->second.texture, nullptr, &dst);
                }
            }

            cur_y += static_cast<float>(pt_size) + 4.0f;
            if (end == text.size()) break;
            start = end + 1;
        }
    }

    static inline bool s_ttf_ready{false};
    static inline std::unordered_map<int, TTF_Font*> s_fonts;
    static inline std::unordered_map<std::string, CachedTexture> s_tex_cache;
#endif
    static inline std::string s_font_path;

    static void get_glyph_data(char c, uint8_t glyph[8]) {
        switch (c) {
            case 'A': case 'a': glyph[0]=0x18; glyph[1]=0x24; glyph[2]=0x42; glyph[3]=0x7E; glyph[4]=0x42; glyph[5]=0x42; glyph[6]=0x42; break;
            case 'B': case 'b': glyph[0]=0x7C; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x7C; glyph[4]=0x42; glyph[5]=0x42; glyph[6]=0x7C; break;
            case 'C': case 'c': glyph[0]=0x3C; glyph[1]=0x42; glyph[2]=0x40; glyph[3]=0x40; glyph[4]=0x40; glyph[5]=0x42; glyph[6]=0x3C; break;
            case 'D': case 'd': glyph[0]=0x78; glyph[1]=0x44; glyph[2]=0x42; glyph[3]=0x42; glyph[4]=0x42; glyph[5]=0x44; glyph[6]=0x78; break;
            case 'E': case 'e': glyph[0]=0x7E; glyph[1]=0x40; glyph[2]=0x40; glyph[3]=0x78; glyph[4]=0x40; glyph[5]=0x40; glyph[6]=0x7E; break;
            case 'F': case 'f': glyph[0]=0x7E; glyph[1]=0x40; glyph[2]=0x40; glyph[3]=0x78; glyph[4]=0x40; glyph[5]=0x40; glyph[6]=0x40; break;
            case 'G': case 'g': glyph[0]=0x3C; glyph[1]=0x42; glyph[2]=0x40; glyph[3]=0x4E; glyph[4]=0x42; glyph[5]=0x42; glyph[6]=0x3C; break;
            case 'H': case 'h': glyph[0]=0x42; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x7E; glyph[4]=0x42; glyph[5]=0x42; glyph[6]=0x42; break;
            case 'I': case 'i': glyph[0]=0x3C; glyph[1]=0x18; glyph[2]=0x18; glyph[3]=0x18; glyph[4]=0x18; glyph[5]=0x18; glyph[6]=0x3C; break;
            case 'J': case 'j': glyph[0]=0x1E; glyph[1]=0x06; glyph[2]=0x06; glyph[3]=0x06; glyph[4]=0x06; glyph[5]=0x46; glyph[6]=0x3C; break;
            case 'K': case 'k': glyph[0]=0x42; glyph[1]=0x44; glyph[2]=0x48; glyph[3]=0x70; glyph[4]=0x48; glyph[5]=0x44; glyph[6]=0x42; break;
            case 'L': case 'l': glyph[0]=0x40; glyph[1]=0x40; glyph[2]=0x40; glyph[3]=0x40; glyph[4]=0x40; glyph[5]=0x40; glyph[6]=0x7E; break;
            case 'M': case 'm': glyph[0]=0x42; glyph[1]=0x66; glyph[2]=0x5A; glyph[3]=0x42; glyph[4]=0x42; glyph[5]=0x42; glyph[6]=0x42; break;
            case 'N': case 'n': glyph[0]=0x42; glyph[1]=0x62; glyph[2]=0x52; glyph[3]=0x4A; glyph[4]=0x46; glyph[5]=0x42; glyph[6]=0x42; break;
            case 'O': case 'o': glyph[0]=0x3C; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x42; glyph[4]=0x42; glyph[5]=0x42; glyph[6]=0x3C; break;
            case 'P': case 'p': glyph[0]=0x7C; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x7C; glyph[4]=0x40; glyph[5]=0x40; glyph[6]=0x40; break;
            case 'Q': case 'q': glyph[0]=0x3C; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x42; glyph[4]=0x4A; glyph[5]=0x44; glyph[6]=0x3A; break;
            case 'R': case 'r': glyph[0]=0x7C; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x7C; glyph[4]=0x48; glyph[5]=0x44; glyph[6]=0x42; break;
            case 'S': case 's': glyph[0]=0x3C; glyph[1]=0x42; glyph[2]=0x40; glyph[3]=0x3C; glyph[4]=0x02; glyph[5]=0x42; glyph[6]=0x3C; break;
            case 'T': case 't': glyph[0]=0x7E; glyph[1]=0x18; glyph[2]=0x18; glyph[3]=0x18; glyph[4]=0x18; glyph[5]=0x18; glyph[6]=0x18; break;
            case 'U': case 'u': glyph[0]=0x42; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x42; glyph[4]=0x42; glyph[5]=0x42; glyph[6]=0x3C; break;
            case 'V': case 'v': glyph[0]=0x42; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x42; glyph[4]=0x24; glyph[5]=0x24; glyph[6]=0x18; break;
            case 'W': case 'w': glyph[0]=0x42; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x5A; glyph[4]=0x5A; glyph[5]=0x66; glyph[6]=0x42; break;
            case 'X': case 'x': glyph[0]=0x42; glyph[1]=0x24; glyph[2]=0x18; glyph[3]=0x18; glyph[4]=0x24; glyph[5]=0x42; glyph[6]=0x42; break;
            case 'Y': case 'y': glyph[0]=0x42; glyph[1]=0x42; glyph[2]=0x24; glyph[3]=0x18; glyph[4]=0x18; glyph[5]=0x18; glyph[6]=0x18; break;
            case 'Z': case 'z': glyph[0]=0x7E; glyph[1]=0x04; glyph[2]=0x08; glyph[3]=0x10; glyph[4]=0x20; glyph[5]=0x40; glyph[6]=0x7E; break;
            case '0': glyph[0]=0x3C; glyph[1]=0x46; glyph[2]=0x4A; glyph[3]=0x52; glyph[4]=0x62; glyph[5]=0x42; glyph[6]=0x3C; break;
            case '1': glyph[0]=0x18; glyph[1]=0x28; glyph[2]=0x08; glyph[3]=0x08; glyph[4]=0x08; glyph[5]=0x08; glyph[6]=0x3E; break;
            case '2': glyph[0]=0x3C; glyph[1]=0x42; glyph[2]=0x04; glyph[3]=0x18; glyph[4]=0x20; glyph[5]=0x40; glyph[6]=0x7E; break;
            case '3': glyph[0]=0x3C; glyph[1]=0x42; glyph[2]=0x04; glyph[3]=0x18; glyph[4]=0x02; glyph[5]=0x42; glyph[6]=0x3C; break;
            case '4': glyph[0]=0x08; glyph[1]=0x18; glyph[2]=0x28; glyph[3]=0x48; glyph[4]=0x7E; glyph[5]=0x08; glyph[6]=0x08; break;
            case '5': glyph[0]=0x7E; glyph[1]=0x40; glyph[2]=0x7C; glyph[3]=0x02; glyph[4]=0x02; glyph[5]=0x42; glyph[6]=0x3C; break;
            case '6': glyph[0]=0x3C; glyph[1]=0x40; glyph[2]=0x7C; glyph[3]=0x42; glyph[4]=0x42; glyph[5]=0x42; glyph[6]=0x3C; break;
            case '7': glyph[0]=0x7E; glyph[1]=0x02; glyph[2]=0x04; glyph[3]=0x08; glyph[4]=0x10; glyph[5]=0x10; glyph[6]=0x10; break;
            case '8': glyph[0]=0x3C; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x3C; glyph[4]=0x42; glyph[5]=0x42; glyph[6]=0x3C; break;
            case '9': glyph[0]=0x3C; glyph[1]=0x42; glyph[2]=0x42; glyph[3]=0x3E; glyph[4]=0x02; glyph[5]=0x02; glyph[6]=0x3C; break;
            case '.': glyph[5]=0x18; glyph[6]=0x18; break;
            case ',': glyph[5]=0x18; glyph[6]=0x18; glyph[7]=0x30; break;
            case '!': glyph[0]=0x18; glyph[1]=0x18; glyph[2]=0x18; glyph[3]=0x18; glyph[4]=0x18; glyph[6]=0x18; break;
            case '?': glyph[0]=0x3C; glyph[1]=0x42; glyph[2]=0x04; glyph[3]=0x18; glyph[4]=0x18; glyph[6]=0x18; break;
            case '(': glyph[0]=0x0C; glyph[1]=0x18; glyph[2]=0x30; glyph[3]=0x30; glyph[4]=0x30; glyph[5]=0x18; glyph[6]=0x0C; break;
            case ')': glyph[0]=0x30; glyph[1]=0x18; glyph[2]=0x0C; glyph[3]=0x0C; glyph[4]=0x0C; glyph[5]=0x18; glyph[6]=0x30; break;
            case '|': glyph[0]=0x18; glyph[1]=0x18; glyph[2]=0x18; glyph[3]=0x18; glyph[4]=0x18; glyph[5]=0x18; glyph[6]=0x18; break;
            case '=': glyph[2]=0x7E; glyph[4]=0x7E; break;
            case '_': glyph[6]=0x7E; break;
            case '\'': glyph[0]=0x18; glyph[1]=0x18; glyph[2]=0x30; break;
            case '"': glyph[0]=0x66; glyph[1]=0x66; glyph[2]=0x66; break;
            case ';': glyph[2]=0x18; glyph[5]=0x18; glyph[6]=0x30; break;
            case '<': glyph[1]=0x04; glyph[2]=0x08; glyph[3]=0x10; glyph[4]=0x20; glyph[5]=0x10; glyph[6]=0x08; glyph[7]=0x04; break;
            case '*': glyph[1]=0x42; glyph[2]=0x24; glyph[3]=0x7E; glyph[4]=0x24; glyph[5]=0x42; break;
            case '#': glyph[1]=0x24; glyph[2]=0x7E; glyph[3]=0x24; glyph[4]=0x7E; glyph[5]=0x24; break;
            case '&': glyph[0]=0x38; glyph[1]=0x44; glyph[2]=0x38; glyph[3]=0x4C; glyph[4]=0x44; glyph[5]=0x48; glyph[6]=0x36; break;
            case ':': glyph[2]=0x18; glyph[4]=0x18; break;
            case '-': glyph[3]=0x7E; break;
            case '+': glyph[1]=0x18; glyph[2]=0x18; glyph[3]=0x7E; glyph[4]=0x18; glyph[5]=0x18; break;
            case '[': glyph[0]=0x3C; glyph[1]=0x20; glyph[2]=0x20; glyph[3]=0x20; glyph[4]=0x20; glyph[5]=0x20; glyph[6]=0x3C; break;
            case ']': glyph[0]=0x3C; glyph[1]=0x04; glyph[2]=0x04; glyph[3]=0x04; glyph[4]=0x04; glyph[5]=0x04; glyph[6]=0x3C; break;
            case '/': glyph[1]=0x02; glyph[2]=0x04; glyph[3]=0x08; glyph[4]=0x10; glyph[5]=0x20; glyph[6]=0x40; break;
            case '\\': glyph[1]=0x40; glyph[2]=0x20; glyph[3]=0x10; glyph[4]=0x08; glyph[5]=0x04; glyph[6]=0x02; break;
            case '%': glyph[0]=0x62; glyph[1]=0x64; glyph[2]=0x08; glyph[3]=0x10; glyph[4]=0x20; glyph[5]=0x4C; glyph[6]=0x46; break;
            case '>': glyph[1]=0x40; glyph[2]=0x20; glyph[3]=0x10; glyph[4]=0x08; glyph[5]=0x10; glyph[6]=0x20; glyph[7]=0x40; break;
            case ' ': default: break;
        }
    }
};

} // namespace Malazan
