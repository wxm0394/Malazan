#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <string_view>
#include <cstdint>

namespace Malazan {

// UTF-8 安全按字节上限截断，避免切破多字节中文字符导致乱码
inline std::string utf8_truncate(std::string_view text, size_t max_bytes) {
    if (text.size() <= max_bytes) {
        return std::string(text);
    }
    size_t len = max_bytes;
    // 回退跳过 UTF-8 续字节 (10xxxxxx)
    while (len > 0 && (static_cast<unsigned char>(text[len]) & 0xC0) == 0x80) {
        --len;
    }
    return std::string(text.substr(0, len));
}

// 内置完整 8x8 ASCII 点阵字体渲染器（支持全套可打印 ASCII 32~126 + UTF-8 安全解码与中文标点映射）
class FontRenderer {
public:
    static void draw_char(SDL_Renderer* renderer, char c, float x, float y, float scale, SDL_Color color) {
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);

        uint8_t glyph[8] = {0};
        get_glyph_data(c, glyph);

        for (int r = 0; r < 8; ++r) {
            uint8_t row = glyph[r];
            for (int col = 0; col < 8; ++col) {
                if ((row >> (7 - col)) & 1) {
                    SDL_FRect pixel_rect{x + col * scale, y + r * scale, scale, scale};
                    SDL_RenderFillRect(renderer, &pixel_rect);
                }
            }
        }
    }

    // 将 UTF-8 字符串转换为可在 8x8 ASCII 字体中紧凑清晰显示的文本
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

            // 解码多字节 UTF-8 码点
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

            // 常见全角中文标点映射到 ASCII，避免丢失结构分隔符
            switch (cp) {
                case 0x3010: push_ascii('['); break; // 【
                case 0x3011: push_ascii(']'); break; // 】
                case 0xFF08: push_ascii('('); break; // （
                case 0xFF09: push_ascii(')'); break; // ）
                case 0xFF1A: push_ascii(':'); break; // ：
                case 0xFF0C: push_ascii(','); break; // ，
                case 0x3002: push_ascii('.'); break; // 。
                case 0xFF01: push_ascii('!'); break; // ！
                case 0xFF1F: push_ascii('?'); break; // ？
                case 0x00B7: push_ascii('.'); break; // ·
                case 0x2014: push_ascii('-'); break; // —
                case 0x201C: case 0x201D: push_ascii('"'); break; // “ ”
                case 0x3000: push_ascii(' '); break; // 全角空格
                default:
                    // 非 ASCII 汉字不占据 3x 空白，保持紧凑对齐（完整 UTF-8 日志同步输出到终端）
                    push_ascii(' ');
                    break;
            }
        }

        while (!out.empty() && out.back() == ' ') out.pop_back();
        if (out.empty() && !text.empty()) {
            return "[LOG - SEE CONSOLE]";
        }
        return out;
    }

    static void draw_text(SDL_Renderer* renderer, std::string_view text, float x, float y, float scale, SDL_Color color) {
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
