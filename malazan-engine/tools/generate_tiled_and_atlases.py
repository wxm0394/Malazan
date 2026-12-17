#!/usr/bin/env python3
"""
Generate 32-bit BGRA BMP sprite atlases (SDL3 native SDL_LoadBMP with alpha)
and standard Tiled 1.10 JSON maps (.tmj + .tsj) for Malazan: Darujhistan.
Zero third-party Python dependencies (pure stdlib).
"""
import json
import math
import os
import struct


class Canvas:
    def __init__(self, w: int, h: int):
        self.w = w
        self.h = h
        self.buf = bytearray(w * h * 4)  # RGBA

    def blend_px(self, x: int, y: int, r: int, g: int, b: int, a: int = 255):
        if x < 0 or y < 0 or x >= self.w or y >= self.h or a <= 0:
            return
        idx = (y * self.w + x) * 4
        if a >= 255 or self.buf[idx + 3] == 0:
            self.buf[idx] = r
            self.buf[idx + 1] = g
            self.buf[idx + 2] = b
            self.buf[idx + 3] = a
            return
        sa = a / 255.0
        da = self.buf[idx + 3] / 255.0
        out_a = sa + da * (1.0 - sa)
        if out_a <= 0.0:
            return
        self.buf[idx] = int((r * sa + self.buf[idx] * da * (1.0 - sa)) / out_a)
        self.buf[idx + 1] = int((g * sa + self.buf[idx + 1] * da * (1.0 - sa)) / out_a)
        self.buf[idx + 2] = int((b * sa + self.buf[idx + 2] * da * (1.0 - sa)) / out_a)
        self.buf[idx + 3] = min(255, int(out_a * 255.0))

    def fill_rect(self, x0: int, y0: int, w: int, h: int, col):
        r, g, b, a = col
        for y in range(y0, y0 + h):
            for x in range(x0, x0 + w):
                self.blend_px(x, y, r, g, b, a)

    def fill_ellipse(self, cx: float, cy: float, rx: float, ry: float, col):
        if rx <= 0 or ry <= 0:
            return
        r, g, b, a = col
        for y in range(int(cy - ry - 1), int(cy + ry + 2)):
            for x in range(int(cx - rx - 1), int(cx + rx + 2)):
                dx = (x + 0.5 - cx) / rx
                dy = (y + 0.5 - cy) / ry
                if dx * dx + dy * dy <= 1.0:
                    self.blend_px(x, y, r, g, b, a)

    def draw_line(self, x0: int, y0: int, x1: int, y1: int, col):
        r, g, b, a = col
        dx = abs(x1 - x0)
        dy = -abs(y1 - y0)
        sx = 1 if x0 < x1 else -1
        sy = 1 if y0 < y1 else -1
        err = dx + dy
        x, y = x0, y0
        while True:
            self.blend_px(x, y, r, g, b, a)
            if x == x1 and y == y1:
                break
            e2 = 2 * err
            if e2 >= dy:
                err += dy
                x += sx
            if e2 <= dx:
                err += dx
                y += sy

    def fill_poly(self, pts, col):
        r, g, b, a = col
        ys = [p[1] for p in pts]
        min_y = max(0, int(math.floor(min(ys))))
        max_y = min(self.h - 1, int(math.ceil(max(ys))))
        n = len(pts)
        for y in range(min_y, max_y + 1):
            yf = y + 0.5
            xs = []
            for i in range(n):
                x1, y1 = pts[i]
                x2, y2 = pts[(i + 1) % n]
                if (y1 <= yf < y2) or (y2 <= yf < y1):
                    t = (yf - y1) / (y2 - y1)
                    xs.append(x1 + t * (x2 - x1))
            xs.sort()
            for i in range(0, len(xs) - 1, 2):
                x_start = max(0, int(math.floor(xs[i])))
                x_end = min(self.w - 1, int(math.ceil(xs[i + 1])))
                for x in range(x_start, x_end + 1):
                    self.blend_px(x, y, r, g, b, a)

    def add_dark_outline(self, x0: int, y0: int, cw: int, ch: int, col=(10, 12, 18, 235)):
        # 1px outline around opaque pixels inside a cell
        to_draw = []
        for y in range(y0 + 1, y0 + ch - 1):
            for x in range(x0 + 1, x0 + cw - 1):
                if self.buf[(y * self.w + x) * 4 + 3] < 40:
                    has_neighbor = False
                    for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
                        if self.buf[(ny * self.w + nx) * 4 + 3] >= 160:
                            has_neighbor = True
                            break
                    if has_neighbor:
                        to_draw.append((x, y))
        for x, y in to_draw:
            self.blend_px(x, y, col[0], col[1], col[2], col[3])

    def save_bmp32(self, path: str):
        """Write 32-bit BGRA BMP with BITMAPV4HEADER (full alpha in SDL3 SDL_LoadBMP)."""
        os.makedirs(os.path.dirname(path), exist_ok=True)
        pixel_bytes = self.w * self.h * 4
        header_size = 14 + 108  # File header + BITMAPV4HEADER
        file_size = header_size + pixel_bytes

        # File header (14 bytes)
        fh = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, header_size)
        # BITMAPV4HEADER (108 bytes), top-down via negative height, BI_BITFIELDS = 3
        v4 = struct.pack(
            "<IiiHHIIiiIIIIIII36sIII",
            108,              # biSize
            self.w,           # biWidth
            -self.h,          # biHeight (top-down)
            1,                # biPlanes
            32,               # biBitCount
            3,                # BI_BITFIELDS
            pixel_bytes,      # biSizeImage
            2835,             # XPelsPerMeter
            2835,             # YPelsPerMeter
            0,                # ClrUsed
            0,                # ClrImportant
            0x00FF0000,       # Red mask
            0x0000FF00,       # Green mask
            0x000000FF,       # Blue mask
            0xFF000000,       # Alpha mask
            0x73524742,       # 'sRGB'
            b"\x00" * 36,     # Endpoints
            0, 0, 0           # Gamma
        )
        # Convert RGBA -> BGRA
        bgra = bytearray(pixel_bytes)
        for i in range(0, pixel_bytes, 4):
            bgra[i] = self.buf[i + 2]      # B
            bgra[i + 1] = self.buf[i + 1]  # G
            bgra[i + 2] = self.buf[i]      # R
            bgra[i + 3] = self.buf[i + 3]  # A

        with open(path, "wb") as f:
            f.write(fh)
            f.write(v4)
            f.write(bgra)


def draw_iso_diamond(c: Canvas, cx: float, cy: float, hw: float, hh: float, col):
    pts = [(cx, cy - hh), (cx + hw, cy), (cx, cy + hh), (cx - hw, cy)]
    c.fill_poly(pts, col)
    return pts


def lerp(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)


def generate_tile_atlas(out_path: str):
    cw, ch = 64, 72
    cols, rows = 8, 2
    c = Canvas(cw * cols, ch * rows)
    hw, hh = 27.0, 13.5  # Matches TILE_W=54, TILE_H=27
    elev_h = 36.0        # Matches ELEVATION_STEP=36

    def cell_anchor(idx: int):
        col = idx % cols
        row = idx // cols
        return col * cw + 32.0, row * ch + 57.0

    # 0: Cobblestone A
    cx, cy = cell_anchor(0)
    pts = draw_iso_diamond(c, cx, cy, hw, hh, (38, 44, 56, 255))
    # Subtle stone brick grid + moonlit speckling
    for k in (0.25, 0.5, 0.75):
        p1, p2 = lerp(pts[0], pts[3], k), lerp(pts[1], pts[2], k)
        c.draw_line(int(p1[0]), int(p1[1]), int(p2[0]), int(p2[1]), (26, 30, 40, 190))
        p3, p4 = lerp(pts[0], pts[1], k), lerp(pts[3], pts[2], k)
        c.draw_line(int(p3[0]), int(p3[1]), int(p4[0]), int(p4[1]), (28, 34, 46, 175))
    c.fill_rect(int(cx - 6), int(cy - 3), 5, 2, (58, 70, 88, 170))
    c.fill_rect(int(cx + 4), int(cy + 1), 6, 2, (52, 64, 80, 160))

    # 1: Cobblestone B
    cx, cy = cell_anchor(1)
    pts = draw_iso_diamond(c, cx, cy, hw, hh, (31, 36, 46, 255))
    for k in (0.33, 0.66):
        p1, p2 = lerp(pts[0], pts[3], k), lerp(pts[1], pts[2], k)
        c.draw_line(int(p1[0]), int(p1[1]), int(p2[0]), int(p2[1]), (22, 26, 34, 190))
        p3, p4 = lerp(pts[0], pts[1], k), lerp(pts[3], pts[2], k)
        c.draw_line(int(p3[0]), int(p3[1]), int(p4[0]), int(p4[1]), (24, 28, 38, 175))
    c.fill_rect(int(cx - 2), int(cy - 4), 5, 2, (48, 56, 70, 160))

    # 2: Narrow Shadowy Alley
    cx, cy = cell_anchor(2)
    pts = draw_iso_diamond(c, cx, cy, hw, hh, (44, 34, 30, 255))
    c.fill_ellipse(cx + 2, cy + 1, 9, 4, (22, 46, 62, 165))
    c.draw_line(int(cx - 10), int(cy - 2), int(cx + 8), int(cy + 4), (24, 18, 16, 180))

    # 3: Destroyed Rubble
    cx, cy = cell_anchor(3)
    draw_iso_diamond(c, cx, cy, hw, hh, (58, 46, 38, 255))
    for dx, dy, rw, rh, col in [
        (-10, -2, 6, 4, (96, 86, 78, 255)),
        (2, -4, 7, 4, (112, 98, 84, 255)),
        (-4, 2, 8, 4, (80, 72, 66, 255)),
        (7, 1, 5, 3, (128, 108, 90, 255)),
    ]:
        c.fill_rect(int(cx + dx), int(cy + dy), rw, rh, col)
    c.draw_line(int(cx - 9), int(cy + 3), int(cx + 8), int(cy - 4), (62, 42, 24, 255))

    # 4: Sewer Grate Stairs
    cx, cy = cell_anchor(4)
    draw_iso_diamond(c, cx, cy, hw, hh, (36, 42, 52, 255))
    c.fill_rect(int(cx - 13), int(cy - 6), 26, 12, (10, 12, 16, 255))
    for ox in range(-10, 12, 4):
        c.draw_line(int(cx + ox), int(cy - 6), int(cx + ox), int(cy + 6), (118, 114, 104, 255))
    c.draw_line(int(cx - 13), int(cy), int(cx + 13), int(cy), (118, 114, 104, 255))
    c.draw_line(int(cx - 13), int(cy - 6), int(cx + 13), int(cy - 6), (145, 138, 124, 255))
    c.draw_line(int(cx - 13), int(cy + 6), int(cx + 13), int(cy + 6), (145, 138, 124, 255))

    # 5: Catacomb Tunnel Floor
    cx, cy = cell_anchor(5)
    pts = draw_iso_diamond(c, cx, cy, hw, hh, (34, 37, 44, 255))
    for k in (0.33, 0.66):
        p1, p2 = lerp(pts[0], pts[3], k), lerp(pts[1], pts[2], k)
        c.draw_line(int(p1[0]), int(p1[1]), int(p2[0]), int(p2[1]), (20, 22, 28, 200))

    # 6: Underground Blue-Gas Main Pipe
    cx, cy = cell_anchor(6)
    draw_iso_diamond(c, cx, cy, hw, hh, (36, 46, 58, 255))
    c.fill_poly([(cx - 18, cy - 3), (cx + 14, cy + 5), (cx + 18, cy + 1), (cx - 14, cy - 7)], (92, 108, 126, 255))
    c.draw_line(int(cx - 14), int(cy - 5), int(cx + 14), int(cy + 3), (45, 220, 255, 220))

    # 7: Catacomb Subterranean Wall
    cx, cy = cell_anchor(7)
    wh = 24.0
    b_e, b_s, b_w = (cx + hw, cy), (cx, cy + hh), (cx - hw, cy)
    t_n, t_e, t_s, t_w = (cx, cy - wh - hh), (cx + hw, cy - wh), (cx, cy - wh + hh), (cx - hw, cy - wh)
    c.fill_poly([t_w, t_s, b_s, b_w], (20, 23, 30, 255))
    c.fill_poly([t_s, t_e, b_e, b_s], (30, 35, 44, 255))
    c.fill_poly([t_n, t_e, t_s, t_w], (42, 48, 60, 255))
    c.draw_line(int(t_w[0]), int(t_w[1]), int(t_s[0]), int(t_s[1]), (75, 88, 108, 200))
    c.draw_line(int(t_s[0]), int(t_s[1]), int(t_e[0]), int(t_e[1]), (75, 88, 108, 200))

    # Helper for 2.5D extruded Darujhistan building blocks (8, 9, 10)
    def draw_building(idx: int, mode: str):
        cx, cy = cell_anchor(idx)
        b_e, b_s, b_w = (cx + hw, cy), (cx, cy + hh), (cx - hw, cy)
        t_n, t_e, t_s, t_w = (cx, cy - elev_h - hh), (cx + hw, cy - elev_h), (cx, cy - elev_h + hh), (cx - hw, cy - elev_h)

        # Ground AO shadow
        c.fill_poly([b_w, b_s, (b_s[0] + 4, b_s[1] + 3), (b_w[0] + 2, b_w[1] + 3)], (6, 8, 12, 120))
        c.fill_poly([b_s, b_e, (b_e[0] + 4, b_e[1] + 2), (b_s[0] + 4, b_s[1] + 3)], (6, 8, 12, 120))

        # Left & right stone facades
        c.fill_poly([t_w, t_s, b_s, b_w], (46, 40, 36, 255))
        c.fill_poly([t_s, t_e, b_e, b_s], (72, 62, 54, 255))

        # Stone masonry courses
        for f in (0.25, 0.50, 0.75):
            lw0, lw1, rw1 = lerp(t_w, b_w, f), lerp(t_s, b_s, f), lerp(t_e, b_e, f)
            c.draw_line(int(lw0[0]), int(lw0[1]), int(lw1[0]), int(lw1[1]), (28, 24, 22, 160))
            c.draw_line(int(lw1[0]), int(lw1[1]), int(rw1[0]), int(rw1[1]), (36, 30, 26, 150))
        c.draw_line(int(t_s[0]), int(t_s[1]), int(b_s[0]), int(b_s[1]), (110, 102, 92, 160))

        # Glowing medieval mullioned windows on facades
        if mode != "collapsed":
            def wall_win(ta, tb, ba, bb, col):
                def sw(u, v):
                    return lerp(lerp(ta, tb, u), lerp(ba, bb, u), v)
                w0, w1, w2, w3 = sw(0.32, 0.28), sw(0.68, 0.28), sw(0.68, 0.68), sw(0.32, 0.68)
                c.fill_poly([w0, w1, w2, w3], col)
                mt, mb = lerp(w0, w1, 0.5), lerp(w3, w2, 0.5)
                ml, mr = lerp(w0, w3, 0.5), lerp(w1, w2, 0.5)
                c.draw_line(int(mt[0]), int(mt[1]), int(mb[0]), int(mb[1]), (32, 24, 20, 230))
                c.draw_line(int(ml[0]), int(ml[1]), int(mr[0]), int(mr[1]), (32, 24, 20, 230))

            win_r_col = (248, 190, 74, 235) if mode == "slate" else (62, 212, 245, 230)
            wall_win(t_s, t_e, b_s, b_e, win_r_col)
            wall_win(t_w, t_s, b_w, b_s, (220, 160, 62, 205))

        # Roof top
        if mode == "slate":
            c.fill_poly([t_n, t_e, t_s, t_w], (58, 84, 118, 255))
            c.fill_poly([t_n, t_e, t_s], (72, 104, 144, 255))
            for k in (0.25, 0.5, 0.75):
                a, b = lerp(t_n, t_w, k), lerp(t_e, t_s, k)
                c.draw_line(int(a[0]), int(a[1]), int(b[0]), int(b[1]), (38, 56, 84, 185))
            c.draw_line(int(t_n[0]), int(t_n[1]), int(t_s[0]), int(t_s[1]), (158, 198, 238, 210))
            rim = (120, 162, 208, 235)
        elif mode == "terrace":
            c.fill_poly([t_n, t_e, t_s, t_w], (118, 100, 78, 255))
            in_pts = [lerp((cx, cy - elev_h), p, 0.76) for p in (t_n, t_e, t_s, t_w)]
            c.fill_poly(in_pts, (94, 80, 62, 255))
            rim = (182, 158, 118, 235)
        else:
            c.fill_poly([t_n, t_e, t_s, t_w], (76, 48, 34, 255))
            in_pts = [lerp((cx, cy - elev_h), p, 0.58) for p in (t_n, t_e, t_s, t_w)]
            c.fill_poly(in_pts, (22, 16, 14, 240))
            c.draw_line(int(in_pts[0][0]), int(in_pts[0][1]), int(in_pts[2][0]), int(in_pts[2][1]), (138, 96, 60, 235))
            rim = (135, 92, 68, 220)

        for i in range(4):
            p0 = (t_n, t_e, t_s, t_w)[i]
            p1 = (t_n, t_e, t_s, t_w)[(i + 1) % 4]
            c.draw_line(int(p0[0]), int(p0[1]), int(p1[0]), int(p1[1]), rim)

    draw_building(8, "slate")
    draw_building(9, "terrace")
    draw_building(10, "collapsed")

    # 11: Azath Monolith
    cx, cy = cell_anchor(11)
    ah = 42.0
    b_e, b_s, b_w = (cx + hw, cy), (cx, cy + hh), (cx - hw, cy)
    t_n, t_e, t_s, t_w = (cx, cy - ah - hh), (cx + hw, cy - ah), (cx, cy - ah + hh), (cx - hw, cy - ah)
    c.fill_poly([t_w, t_s, b_s, b_w], (24, 52, 36, 255))
    c.fill_poly([t_s, t_e, b_e, b_s], (40, 78, 54, 255))
    c.fill_poly([t_n, t_e, t_s, t_w], (52, 112, 74, 255))
    c.draw_line(int(b_w[0]), int(b_w[1]), int(t_s[0]), int(t_s[1]), (110, 240, 150, 235))
    c.draw_line(int(b_s[0]), int(b_s[1]), int(t_e[0]), int(t_e[1]), (110, 240, 150, 235))

    # 12: Blue-Fire Gas Streetlamp
    cx, cy = cell_anchor(12)
    c.fill_ellipse(cx, cy, 24, 12, (0, 210, 255, 58))
    c.fill_ellipse(cx, cy, 13, 6.5, (40, 235, 255, 92))
    c.fill_ellipse(cx, cy, 6, 3, (28, 34, 44, 255))
    c.fill_rect(int(cx - 1), int(cy - 36), 3, 36, (48, 56, 68, 255))
    c.fill_rect(int(cx - 5), int(cy - 34), 11, 2, (74, 86, 102, 255))
    c.fill_poly([(cx, cy - 46), (cx + 6, cy - 40), (cx - 6, cy - 40)], (36, 44, 58, 255))
    c.fill_ellipse(cx, cy - 37, 8, 8, (0, 215, 255, 95))
    c.fill_rect(int(cx - 3), int(cy - 40), 7, 7, (0, 235, 255, 255))
    c.fill_rect(int(cx - 1), int(cy - 39), 3, 5, (235, 255, 255, 255))

    # 13: Golden Portal Pillar
    cx, cy = cell_anchor(13)
    c.fill_ellipse(cx, cy, 14, 7, (0, 235, 255, 110))
    c.fill_rect(int(cx - 5), int(cy - 36), 10, 36, (245, 200, 68, 235))
    c.fill_rect(int(cx - 2), int(cy - 34), 4, 32, (255, 242, 170, 245))

    # 14: Unexplored Fog Tile
    cx, cy = cell_anchor(14)
    draw_iso_diamond(c, cx, cy, hw, hh, (8, 10, 14, 255))

    # 15: Sapper Moranth Mine
    cx, cy = cell_anchor(15)
    c.fill_ellipse(cx, cy, 9, 5, (30, 34, 42, 255))
    c.fill_rect(int(cx - 2), int(cy - 2), 4, 4, (255, 50, 50, 255))

    c.save_bmp32(out_path)


def generate_actor_atlas(out_path: str):
    cw, ch = 48, 64
    cols, rows = 6, 2
    c = Canvas(cw * cols, ch * rows)

    def draw_hero(idx: int, spec: dict):
        col = idx % cols
        row = idx // cols
        x0, y0 = col * cw, row * ch
        cx, foot_y = x0 + 24, y0 + 55

        # Ground contact shadow
        c.fill_ellipse(cx, foot_y + 1, 13, 6, (6, 8, 14, 155))

        dark = spec["dark"]
        mid = spec["mid"]
        hi = spec["hi"]
        skin = spec["skin"]
        tall = spec.get("tall", 0)
        wide = spec.get("wide", 0)

        hip_y = foot_y - 12 - tall // 3
        sh_y = foot_y - 26 - tall
        head_y = sh_y - 7

        # Back prop (Rake's Dragnipur)
        if spec.get("dragnipur"):
            for dx in (-1, 0, 1):
                c.draw_line(cx - 13 + dx, head_y - 11, cx + 12 + dx, foot_y - 2, (22, 18, 32, 255))
            c.draw_line(cx - 12, head_y - 11, cx - 4, sh_y - 2, (175, 130, 245, 230))
        if spec.get("wings"):
            c.fill_poly([(cx - 5, sh_y + 2), (cx - 19, head_y - 6), (cx - 14, hip_y + 2)], (145, 32, 175, 230))
            c.fill_poly([(cx + 5, sh_y + 2), (cx + 19, head_y - 6), (cx + 14, hip_y + 2)], (145, 32, 175, 230))

        # Legs / lower cloak
        c.fill_poly([(cx - 7 - wide, hip_y), (cx, hip_y + 2), (cx, foot_y), (cx - 9 - wide, foot_y - 1)], dark)
        c.fill_poly([(cx, hip_y + 2), (cx + 7 + wide, hip_y), (cx + 9 + wide, foot_y - 1), (cx, foot_y)], mid)

        # Torso & cloak shoulders
        c.fill_poly([(cx - 9 - wide, sh_y), (cx, sh_y - 2), (cx, hip_y + 2), (cx - 7 - wide, hip_y)], dark)
        c.fill_poly([(cx, sh_y - 2), (cx + 9 + wide, sh_y), (cx + 7 + wide, hip_y), (cx, hip_y + 2)], hi)

        # Belt / sash
        belt_col = spec.get("belt", (225, 198, 130, 255))
        c.fill_rect(cx - 7 - wide, hip_y - 1, 14 + 2 * wide, 2, belt_col)

        # Head & headgear
        if spec.get("hood"):
            c.fill_poly([(cx, head_y - 8), (cx + 8, head_y + 4), (cx - 8, head_y + 4)], mid)
            c.fill_ellipse(cx, head_y + 1, 4.5, 4.5, (14, 16, 22, 255))
            ec = spec.get("eyes", (180, 245, 210, 255))
            c.fill_rect(cx - 3, head_y, 2, 2, ec)
            c.fill_rect(cx + 1, head_y, 2, 2, ec)
        elif spec.get("crown"):
            c.fill_ellipse(cx, head_y, 6, 6, skin)
            c.fill_poly([(cx - 6, head_y - 2), (cx - 9, head_y - 12), (cx - 2, head_y - 4)], (190, 248, 255, 255))
            c.fill_poly([(cx + 6, head_y - 2), (cx + 9, head_y - 12), (cx + 2, head_y - 4)], (190, 248, 255, 255))
            c.fill_poly([(cx, head_y - 13), (cx + 3, head_y - 4), (cx - 3, head_y - 4)], (220, 255, 255, 255))
            c.fill_rect(cx - 3, head_y - 1, 2, 2, (235, 255, 255, 255))
            c.fill_rect(cx + 1, head_y - 1, 2, 2, (235, 255, 255, 255))
        elif spec.get("silver_hair"):
            c.fill_poly([(cx, head_y - 6), (cx + 9, sh_y + 6), (cx - 9, sh_y + 6)], (215, 224, 238, 245))
            c.fill_ellipse(cx, head_y, 5.5, 5.5, skin)
            c.fill_rect(cx - 2, head_y, 2, 1, (220, 200, 255, 255))
            c.fill_rect(cx + 1, head_y, 2, 1, (220, 200, 255, 255))
        elif spec.get("helm"):
            c.fill_ellipse(cx, head_y + 1, 5, 5, skin)
            c.fill_poly([(cx - 6, head_y - 1), (cx + 6, head_y - 1), (cx + 5, head_y - 7), (cx - 5, head_y - 7)], (158, 168, 182, 255))
        elif spec.get("horns"):
            c.fill_ellipse(cx, head_y, 5.5, 5.5, skin)
            c.fill_poly([(cx - 3, head_y - 3), (cx - 10, head_y - 11), (cx - 1, head_y - 5)], (245, 95, 250, 255))
            c.fill_poly([(cx + 3, head_y - 3), (cx + 10, head_y - 11), (cx + 1, head_y - 5)], (245, 95, 250, 255))
            c.fill_rect(cx - 3, head_y, 2, 2, (255, 190, 255, 255))
            c.fill_rect(cx + 1, head_y, 2, 2, (255, 190, 255, 255))
        else:
            c.fill_ellipse(cx, head_y, 5.5, 5.5, skin)
            if spec.get("cap"):
                c.fill_ellipse(cx, head_y - 4, 6.5, 2.5, (215, 55, 55, 255))

        # Signature weapons / props
        wp = spec.get("weapon")
        if wp == "otataral_daggers":
            c.draw_line(cx + 8, hip_y, cx + 17, sh_y + 2, (240, 112, 46, 255))
            c.draw_line(cx + 8, hip_y + 1, cx + 17, sh_y + 3, (255, 155, 80, 255))
            c.draw_line(cx - 8, hip_y, cx - 16, hip_y + 5, (205, 220, 236, 255))
        elif wp == "warren_staff":
            c.draw_line(cx + 10, foot_y - 1, cx + 12, head_y - 8, (158, 120, 74, 255))
            c.fill_ellipse(cx + 12, head_y - 10, 5, 5, (165, 82, 255, 150))
            c.fill_ellipse(cx + 12, head_y - 10, 2.8, 2.8, (150, 245, 255, 255))
        elif wp == "satchel":
            c.draw_line(cx - 7, sh_y, cx + 7, hip_y, (95, 62, 32, 255))
            c.fill_rect(cx + 4, hip_y - 2, 7, 7, (150, 96, 44, 255))
            c.fill_rect(cx + 6, hip_y, 3, 2, (245, 190, 70, 255))
        elif wp == "claw_blades":
            c.draw_line(cx + 8, hip_y, cx + 17, sh_y + 3, (248, 88, 88, 255))
            c.draw_line(cx - 8, hip_y, cx - 16, sh_y + 4, (248, 88, 88, 255))
        elif wp == "spear_shield":
            c.draw_line(cx + 10, foot_y, cx + 10, head_y - 10, (195, 205, 220, 255))
            c.fill_ellipse(cx - 9, hip_y - 3, 5, 6, (125, 145, 170, 255))
        elif wp == "flint_sword":
            c.draw_line(cx + 8, hip_y, cx + 19, sh_y - 4, (230, 224, 202, 255))
            c.draw_line(cx + 8, hip_y + 1, cx + 19, sh_y - 3, (190, 182, 160, 255))

        c.add_dark_outline(x0, y0, cw, ch)

    specs = [
        # 0: Kalam Mekhar
        {"dark": (24, 96, 44, 255), "mid": (38, 142, 66, 255), "hi": (56, 184, 88, 255),
         "skin": (88, 60, 44, 255), "hood": True, "weapon": "otataral_daggers"},
        # 1: Quick Ben
        {"dark": (84, 34, 134, 255), "mid": (126, 52, 198, 255), "hi": (162, 86, 235, 255),
         "skin": (96, 66, 52, 255), "belt": (245, 205, 92, 255), "weapon": "warren_staff"},
        # 2: Fiddler
        {"dark": (132, 84, 32, 255), "mid": (188, 124, 48, 255), "hi": (235, 162, 68, 255),
         "skin": (214, 174, 144, 255), "helm": True, "weapon": "satchel"},
        # 3: Imperial Claw
        {"dark": (118, 22, 26, 255), "mid": (176, 36, 42, 255), "hi": (222, 56, 62, 255),
         "skin": (190, 155, 135, 255), "hood": True, "eyes": (255, 95, 95, 255), "weapon": "claw_blades"},
        # 4: Jaghut Tyrant Raest
        {"dark": (14, 128, 160, 255), "mid": (24, 188, 225, 255), "hi": (90, 232, 255, 255),
         "skin": (120, 228, 248, 255), "crown": True, "tall": 8, "wide": 3},
        # 5: Anomander Rake
        {"dark": (34, 26, 56, 255), "mid": (54, 42, 92, 255), "hi": (82, 66, 132, 255),
         "skin": (28, 24, 38, 255), "silver_hair": True, "dragnipur": True, "tall": 7, "wide": 2},
        # 6: Kruppe
        {"dark": (152, 98, 24, 255), "mid": (214, 152, 42, 255), "hi": (248, 198, 72, 255),
         "skin": (232, 194, 162, 255), "cap": True, "wide": 4, "belt": (255, 220, 90, 255)},
        # 7: Crokus Younghand
        {"dark": (122, 68, 28, 255), "mid": (178, 102, 44, 255), "hi": (218, 136, 66, 255),
         "skin": (220, 182, 150, 255), "hood": True, "eyes": (255, 220, 110, 255)},
        # 8: City Watch Guard
        {"dark": (78, 92, 112, 255), "mid": (118, 136, 160, 255), "hi": (154, 174, 198, 255),
         "skin": (218, 182, 152, 255), "helm": True, "weapon": "spear_shield"},
        # 9: T'lan Imass
        {"dark": (132, 124, 102, 255), "mid": (184, 174, 146, 255), "hi": (224, 214, 184, 255),
         "skin": (226, 218, 190, 255), "weapon": "flint_sword", "tall": 4},
        # 10: Chaos Void Demon
        {"dark": (118, 26, 142, 255), "mid": (176, 44, 206, 255), "hi": (222, 86, 248, 255),
         "skin": (72, 20, 96, 255), "horns": True, "wings": True, "tall": 5, "wide": 2},
    ]
    for i, sp in enumerate(specs):
        draw_hero(i, sp)

    # 11: Fallen Corpse marker
    cx, cy = 5 * cw + 24, 1 * ch + 52
    c.fill_ellipse(cx, cy + 2, 12, 5, (38, 34, 40, 220))
    c.draw_line(cx - 8, cy - 6, cx + 8, cy + 6, (180, 185, 195, 240))
    c.draw_line(cx + 8, cy - 6, cx - 8, cy + 6, (180, 185, 195, 240))

    c.save_bmp32(out_path)


def generate_tiled_maps(maps_dir: str):
    os.makedirs(maps_dir, exist_ok=True)
    # GID mapping matching TiledMapLoader.hpp
    GID_OPEN = 1
    GID_ALLEY = 2
    GID_WALL = 3
    GID_SLATE = 4
    GID_TERRACE = 5
    GID_AIR = 6
    GID_PIPE = 7
    GID_TUNNEL = 8
    GID_CATA_WALL = 9
    GID_AZATH = 10
    GID_GRATE = 11

    tileset = {
        "columns": 8,
        "image": "../sprites/darujhistan_tiles.bmp",
        "imageheight": 144,
        "imagewidth": 512,
        "margin": 0,
        "name": "darujhistan_tileset",
        "spacing": 0,
        "tilecount": 16,
        "tileheight": 72,
        "tilewidth": 64,
        "tiledversion": "1.10.2",
        "type": "tileset",
        "version": "1.10"
    }
    with open(os.path.join(maps_dir, "darujhistan_tileset.tsj"), "w", encoding="utf-8") as f:
        json.dump(tileset, f, ensure_ascii=False, indent=2)

    def make_base_layers(w=20, h=20):
        under = [GID_CATA_WALL] * (w * h)
        street = [GID_OPEN] * (w * h)
        roof = [GID_AIR] * (w * h)

        def idx(x, y):
            return y * w + x

        def carve(a, b):
            x0, x1 = min(a[0], b[0]), max(a[0], b[0])
            y0, y1 = min(a[1], b[1]), max(a[1], b[1])
            for x in range(x0, x1 + 1):
                under[idx(x, a[1])] = GID_TUNNEL
            for y in range(y0, y1 + 1):
                under[idx(b[0], y)] = GID_TUNNEL

        carve((2, 4), (10, 4))
        carve((2, 4), (2, 10))
        carve((4, 6), (16, 6))
        carve((10, 4), (10, 14))
        carve((2, 10), (16, 10))

        for gx, gy in ((2, 4), (10, 14), (10, 6)):
            street[idx(gx, gy)] = GID_GRATE
            under[idx(gx, gy)] = GID_GRATE

        for x in range(4, 17):
            under[idx(x, 7)] = GID_PIPE

        under[idx(10, 10)] = GID_AZATH
        return under, street, roof, carve

    def add_building(street, roof, x0, y0, bw, bh, roof_gid, w=20):
        for y in range(y0, y0 + bh):
            for x in range(x0, x0 + bw):
                street[y * w + x] = GID_WALL
                roof[y * w + x] = roof_gid

    def write_tmj(filename: str, sector_id: str, under, street, roof, portals):
        obj_list = []
        for pid, p in enumerate(portals, start=1):
            obj_list.append({
                "id": pid,
                "name": p["portal_name"],
                "type": "portal",
                "x": p["tx"] * 54,
                "y": p["ty"] * 27,
                "width": 54,
                "height": 27,
                "properties": [
                    {"name": "grid_x", "type": "int", "value": p["tx"]},
                    {"name": "grid_y", "type": "int", "value": p["ty"]},
                    {"name": "trigger_elev", "type": "string", "value": p["trigger_elev"]},
                    {"name": "dest_sector", "type": "string", "value": p["dest_sector"]},
                    {"name": "dest_x", "type": "int", "value": p["dx"]},
                    {"name": "dest_y", "type": "int", "value": p["dy"]},
                    {"name": "dest_elev", "type": "string", "value": p["dest_elev"]},
                    {"name": "portal_name", "type": "string", "value": p["portal_name"]},
                ],
            })
        tmj = {
            "compressionlevel": -1,
            "height": 20,
            "width": 20,
            "infinite": False,
            "orientation": "isometric",
            "renderorder": "right-down",
            "tiledversion": "1.10.2",
            "tileheight": 27,
            "tilewidth": 54,
            "type": "map",
            "version": "1.10",
            "properties": [{"name": "sector_id", "type": "string", "value": sector_id}],
            "tilesets": [{"firstgid": 1, "source": "darujhistan_tileset.tsj"}],
            "layers": [
                {"id": 1, "name": "underground", "type": "tilelayer", "width": 20, "height": 20, "x": 0, "y": 0, "visible": True, "opacity": 1, "data": under},
                {"id": 2, "name": "street", "type": "tilelayer", "width": 20, "height": 20, "x": 0, "y": 0, "visible": True, "opacity": 1, "data": street},
                {"id": 3, "name": "rooftop", "type": "tilelayer", "width": 20, "height": 20, "x": 0, "y": 0, "visible": True, "opacity": 1, "data": roof},
                {"id": 4, "name": "portals", "type": "objectgroup", "visible": True, "opacity": 1, "draworder": "topdown", "objects": obj_list},
            ],
        }
        with open(os.path.join(maps_dir, filename), "w", encoding="utf-8") as f:
            json.dump(tmj, f, ensure_ascii=False, indent=2)

    # 1. Phoenix Inn Quarter
    u, s, r, _ = make_base_layers()
    add_building(s, r, 4, 4, 6, 6, GID_SLATE)
    add_building(s, r, 12, 4, 5, 6, GID_TERRACE)
    # Atmospheric narrow alleys between the two rooftops (preserves walkability!)
    for y in (4, 5, 7, 8, 9):
        s[y * 20 + 10] = GID_ALLEY
        s[y * 20 + 11] = GID_ALLEY
    write_tmj("phoenix_inn.tmj", "PhoenixInnQuarter", u, s, r, [
        {"tx": 2, "ty": 4, "trigger_elev": "Street", "dest_sector": "DarujhistanCatacombs", "dx": 2, "dy": 4, "dest_elev": "Underground", "portal_name": "西区下水道深层墓穴入口 (To Catacombs)"},
        {"tx": 18, "ty": 2, "trigger_elev": "Street", "dest_sector": "GadrobiHillsBarrow", "dx": 2, "dy": 10, "dest_elev": "Street", "portal_name": "北门大道 · 通往加德罗比丘陵 (To Gadrobi Hills)"},
        {"tx": 18, "ty": 12, "trigger_elev": "Street", "dest_sector": "MajestyHallEstate", "dx": 2, "dy": 10, "dest_elev": "Street", "portal_name": "东区贵族拱门 · 通往西蒙迪庄园 (To Simtal Estate)"},
        {"tx": 10, "ty": 18, "trigger_elev": "Street", "dest_sector": "LakeAzurShore", "dx": 10, "dy": 2, "dest_elev": "Street", "portal_name": "南岸码头阶梯 · 通往蓝湖畔 (To Lake Azur)"},
    ])

    # 2. Darujhistan Catacombs
    u, s, r, carve = make_base_layers()
    carve((2, 4), (16, 10))
    carve((10, 2), (10, 17))
    write_tmj("catacombs.tmj", "DarujhistanCatacombs", u, s, r, [
        {"tx": 2, "ty": 4, "trigger_elev": "Underground", "dest_sector": "PhoenixInnQuarter", "dx": 2, "dy": 4, "dest_elev": "Street", "portal_name": "西区铁栅阶梯 · 返回凤凰客栈 (To Phoenix Inn)"},
        {"tx": 16, "ty": 10, "trigger_elev": "Underground", "dest_sector": "GadrobiHillsBarrow", "dx": 10, "dy": 14, "dest_elev": "Underground", "portal_name": "太古地脉暗道 · 直通暴君墓冢地底 (To Barrow Depths)"},
        {"tx": 16, "ty": 4, "trigger_elev": "Underground", "dest_sector": "MajestyHallEstate", "dx": 14, "dy": 14, "dest_elev": "Underground", "portal_name": "庄园酒窖暗门 · 潜入西蒙迪庄园 (To Estate Cellar)"},
    ])

    # 3. Gadrobi Hills Barrow
    u, s, r, carve = make_base_layers()
    add_building(s, r, 8, 6, 5, 5, GID_TERRACE)
    add_building(s, r, 3, 3, 2, 2, GID_TERRACE)
    add_building(s, r, 15, 12, 2, 2, GID_TERRACE)
    carve((10, 8), (10, 14))
    write_tmj("gadrobi_hills.tmj", "GadrobiHillsBarrow", u, s, r, [
        {"tx": 2, "ty": 10, "trigger_elev": "Street", "dest_sector": "PhoenixInnQuarter", "dx": 18, "dy": 2, "dest_elev": "Street", "portal_name": "南返达鲁基斯坦北城门 (To Phoenix Inn)"},
        {"tx": 10, "ty": 14, "trigger_elev": "Underground", "dest_sector": "DarujhistanCatacombs", "dx": 16, "dy": 10, "dest_elev": "Underground", "portal_name": "太古地脉暗道 · 返回城市古墓 (To Catacombs)"},
        {"tx": 18, "ty": 10, "trigger_elev": "Street", "dest_sector": "LakeAzurShore", "dx": 18, "dy": 10, "dest_elev": "Street", "portal_name": "湖畔古道 · 前往蓝湖岸 (To Lake Azur)"},
    ])

    # 4. Simtal Estate & Council
    u, s, r, carve = make_base_layers()
    add_building(s, r, 4, 3, 6, 5, GID_SLATE)
    add_building(s, r, 11, 3, 6, 5, GID_TERRACE)
    add_building(s, r, 5, 13, 5, 4, GID_SLATE)
    carve((10, 14), (16, 14))
    write_tmj("simtal_estate.tmj", "MajestyHallEstate", u, s, r, [
        {"tx": 2, "ty": 10, "trigger_elev": "Street", "dest_sector": "PhoenixInnQuarter", "dx": 18, "dy": 12, "dest_elev": "Street", "portal_name": "庄园西门 · 返回凤凰客栈城区 (To Phoenix Inn)"},
        {"tx": 14, "ty": 14, "trigger_elev": "Underground", "dest_sector": "DarujhistanCatacombs", "dx": 16, "dy": 4, "dest_elev": "Underground", "portal_name": "酒窖地窖密道 · 返回达鲁基斯坦古墓 (To Catacombs)"},
    ])

    # 5. Lake Azur Shore
    u, s, r, carve = make_base_layers()
    add_building(s, r, 3, 4, 4, 4, GID_TERRACE)
    add_building(s, r, 13, 4, 4, 4, GID_SLATE)
    carve((6, 12), (15, 12))
    write_tmj("lake_azur.tmj", "LakeAzurShore", u, s, r, [
        {"tx": 10, "ty": 2, "trigger_elev": "Street", "dest_sector": "PhoenixInnQuarter", "dx": 10, "dy": 18, "dest_elev": "Street", "portal_name": "蓝湖石阶 · 返回凤凰客栈城区 (To Phoenix Inn)"},
        {"tx": 18, "ty": 10, "trigger_elev": "Street", "dest_sector": "GadrobiHillsBarrow", "dx": 18, "dy": 10, "dest_elev": "Street", "portal_name": "北岸荒野道 · 通往加德罗比丘陵 (To Gadrobi Hills)"},
    ])


def main():
    base = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "assets"))
    sprites_dir = os.path.join(base, "sprites")
    maps_dir = os.path.join(base, "maps")
    os.makedirs(sprites_dir, exist_ok=True)
    os.makedirs(maps_dir, exist_ok=True)

    generate_tile_atlas(os.path.join(sprites_dir, "darujhistan_tiles.bmp"))
    generate_actor_atlas(os.path.join(sprites_dir, "darujhistan_actors.bmp"))

    manifest = {
        "version": 1,
        "tiles": {
            "sheet": "assets/sprites/darujhistan_tiles.bmp",
            "cell_w": 64, "cell_h": 72, "cols": 8, "rows": 2,
            "anchor_x": 32, "anchor_y": 57,
            "indices": {
                "cobble_a": 0, "cobble_b": 1, "alley": 2, "rubble": 3,
                "sewer_grate": 4, "catacomb_tunnel": 5, "gas_pipe": 6, "catacomb_wall": 7,
                "building_slate": 8, "building_terrace": 9, "building_collapsed": 10,
                "azath_monolith": 11, "blue_gas_lamp": 12, "portal_pillar": 13,
                "unexplored": 14, "sapper_mine": 15
            }
        },
        "actors": {
            "sheet": "assets/sprites/darujhistan_actors.bmp",
            "cell_w": 48, "cell_h": 64, "cols": 6, "rows": 2,
            "anchor_x": 24, "anchor_y": 55,
            "indices": {
                "kalam": 0, "quick_ben": 1, "fiddler": 2, "imperial_claw": 3,
                "raest": 4, "anomander_rake": 5, "kruppe": 6, "crokus": 7,
                "city_guard": 8, "tlan_imass": 9, "chaos_demon": 10, "corpse": 11
            }
        }
    }
    with open(os.path.join(sprites_dir, "atlas_manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)

    generate_tiled_maps(maps_dir)
    print("Generated sprite atlases and 5 Tiled (.tmj) maps successfully.")


if __name__ == "__main__":
    main()
