"""Generate crisp 512x512 PS5 Trophy Unlocker logo (icon0.png) and C header (app_icon.h)."""
import math
import os
from PIL import Image, ImageDraw, ImageFilter

S = 1024  # 2x supersample for crisp anti-aliasing
OUT_SIZE = 512
HERE = os.path.dirname(os.path.abspath(__file__))

def make_bg():
    img = Image.new("RGBA", (S, S), (6, 18, 36, 255))
    px = img.load()
    cx, cy = S * 0.5, S * 0.44
    max_r = S * 0.78
    for y in range(S):
        for x in range(S):
            dx = (x - cx) / max_r
            dy = (y - cy) / max_r
            d = math.sqrt(dx * dx + dy * dy)
            t = min(1.0, d)
            t2 = t * t
            # Royal blue center -> deep midnight navy edge
            r = int(28 * (1 - t2) + 6 * t2)
            g = int(84 * (1 - t2) + 18 * t2)
            b = int(172 * (1 - t2) + 42 * t2)
            # Subtle top-left sheen
            sheen = max(0.0, 1.0 - abs((x + y) / S - 0.55) * 3.0) * 14
            r = min(255, int(r + sheen * 0.5))
            g = min(255, int(g + sheen * 0.8))
            b = min(255, int(b + sheen * 1.2))
            px[x, y] = (r, g, b, 255)
    return img

def draw_ring_glow(base):
    cx, cy = S // 2, S // 2
    rad = int(S * 0.375)
    glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse((cx - rad, cy - rad, cx + rad, cy + rad), outline=(59, 130, 246, 210), width=26)
    glow_soft = glow.filter(ImageFilter.GaussianBlur(28))
    base = Image.alpha_composite(base, glow_soft)

    ring = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    rd = ImageDraw.Draw(ring)
    rd.ellipse((cx - rad, cy - rad, cx + rad, cy + rad), outline=(96, 165, 250, 215), width=8)
    rd.ellipse((cx - rad + 22, cy - rad + 22, cx + rad - 22, cy + rad - 22), outline=(147, 197, 253, 75), width=3)
    return Image.alpha_composite(base, ring)

def build_trophy_mask():
    m = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(m)
    cx = S // 2

    # Handles (left & right graceful arcs)
    hl_box = (cx - 282, 272, cx - 105, 515)
    hr_box = (cx + 105, 272, cx + 282, 515)
    d.arc(hl_box, start=82, end=278, fill=255, width=38)
    d.arc(hr_box, start=-98, end=98, fill=255, width=38)
    # Connect handle tips seamlessly into cup body
    d.rounded_rectangle((cx - 208, 272, cx - 120, 308), radius=14, fill=255)
    d.rounded_rectangle((cx + 120, 272, cx + 208, 308), radius=14, fill=255)
    d.rounded_rectangle((cx - 202, 478, cx - 80, 514), radius=14, fill=255)
    d.rounded_rectangle((cx + 80, 478, cx + 202, 514), radius=14, fill=255)

    # Cup bowl polygon (smoothly tapered curve)
    pts = []
    # Top lip
    pts.append((cx - 178, 250))
    pts.append((cx + 178, 250))
    # Right side curve down to stem top
    for i in range(0, 41):
        u = i / 40.0
        x = cx + 178 * (1 - u ** 1.65) + 38 * (u ** 1.65)
        y = 250 + 295 * math.sin(u * math.pi * 0.5) ** 0.92
        pts.append((x, y))
    # Left side curve back up
    for i in range(40, -1, -1):
        u = i / 40.0
        x = cx - (178 * (1 - u ** 1.65) + 38 * (u ** 1.65))
        y = 250 + 295 * math.sin(u * math.pi * 0.5) ** 0.92
        pts.append((x, y))
    d.polygon(pts, fill=255)

    # Rim cap
    d.rounded_rectangle((cx - 194, 224, cx + 194, 264), radius=18, fill=255)

    # Stem
    d.polygon([
        (cx - 34, 535), (cx + 34, 535),
        (cx + 50, 668), (cx - 50, 668),
    ], fill=255)
    # Stem collar
    d.rounded_rectangle((cx - 72, 650, cx + 72, 686), radius=16, fill=255)

    # Pedestal base (two clean tiers)
    d.rounded_rectangle((cx - 134, 690, cx + 134, 738), radius=14, fill=255)
    d.rounded_rectangle((cx - 166, 742, cx + 166, 792), radius=16, fill=255)

    return m

def paint_metallic(mask):
    grad = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    px = grad.load()
    for y in range(S):
        for x in range(S):
            # Horizontal metallic sweep (bright specular left-center -> warm deep gold right)
            hx = (x - S * 0.38) / (S * 0.42)
            hy = (y - 220) / 580.0
            hy = max(0.0, min(1.0, hy))
            spec = math.exp(-((hx + 0.18) ** 2) * 5.0)
            mid = math.exp(-((hx - 0.15) ** 2) * 1.4)
            # Platinum-tinted upper gold -> richer warm gold pedestal
            r = 195 + 60 * spec + 25 * mid - 20 * hy
            g = 152 + 88 * spec + 22 * mid - 32 * hy
            b = 62  + 155 * spec + 18 * mid - 18 * hy
            if hy > 0.72:
                # Cool platinum-slate base accent
                bt = min(1.0, (hy - 0.72) / 0.25)
                r = r * (1 - bt * 0.38) + 140 * (bt * 0.38)
                g = g * (1 - bt * 0.38) + 175 * (bt * 0.38)
                b = b * (1 - bt * 0.38) + 225 * (bt * 0.38)
            px[x, y] = (
                max(0, min(255, int(r))),
                max(0, min(255, int(g))),
                max(0, min(255, int(b))),
                255,
            )
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    out.paste(grad, (0, 0), mask)
    return out

def draw_star(draw, cx, cy, r_out, r_in, color):
    pts = []
    for i in range(10):
        ang = -math.pi / 2 + i * math.pi / 5
        r = r_out if i % 2 == 0 else r_in
        pts.append((cx + math.cos(ang) * r, cy + math.sin(ang) * r))
    draw.polygon(pts, fill=color)

def draw_sparkle(base, cx, cy, size):
    sp = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(sp)
    pts = [
        (cx, cy - size), (cx + size * 0.22, cy - size * 0.22),
        (cx + size, cy), (cx + size * 0.22, cy + size * 0.22),
        (cx, cy + size), (cx - size * 0.22, cy + size * 0.22),
        (cx - size, cy), (cx - size * 0.22, cy - size * 0.22),
    ]
    d.polygon(pts, fill=(224, 248, 255, 255))
    glow = sp.filter(ImageFilter.GaussianBlur(14))
    return Image.alpha_composite(Image.alpha_composite(base, glow), sp)

def main():
    img = make_bg()
    img = draw_ring_glow(img)

    mask = build_trophy_mask()

    # Soft drop shadow under trophy
    shadow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    shadow.paste((2, 8, 22, 185), (0, 22), mask)
    shadow = shadow.filter(ImageFilter.GaussianBlur(22))
    img = Image.alpha_composite(img, shadow)

    # Golden halo behind cup
    t_glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    t_glow.paste((252, 211, 77, 110), (0, 0), mask)
    t_glow = t_glow.filter(ImageFilter.GaussianBlur(34))
    img = Image.alpha_composite(img, t_glow)

    trophy = paint_metallic(mask)
    img = Image.alpha_composite(img, trophy)

    # Crisp dark star engraved on the cup center + subtle inner highlight line
    ov = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    draw_star(od, S // 2, 392, 62, 26, (255, 250, 225, 235))
    draw_star(od, S // 2, 392, 48, 20, (12, 34, 72, 130))
    img = Image.alpha_composite(img, ov)

    # Specular sparkles
    img = draw_sparkle(img, S // 2 + 188, 214, 48)
    img = draw_sparkle(img, S // 2 - 238, 240, 26)

    final = img.resize((OUT_SIZE, OUT_SIZE), Image.Resampling.LANCZOS).convert("RGB")
    png_path = os.path.join(HERE, "icon0.png")
    final.save(png_path, format="PNG", optimize=True)

    data = open(png_path, "rb").read()
    hdr_path = os.path.join(HERE, "app_icon.h")
    with open(hdr_path, "w", encoding="ascii") as f:
        f.write("#ifndef APP_ICON_H\n#define APP_ICON_H\n\n")
        f.write("#include <stddef.h>\n#include <stdint.h>\n\n")
        f.write("static const uint8_t APP_ICON_PNG[] = {\n")
        for i in range(0, len(data), 16):
            chunk = ", ".join(f"0x{b:02x}" for b in data[i:i+16])
            f.write(f"    {chunk},\n")
        f.write("};\n")
        f.write(f"static const size_t APP_ICON_PNG_LEN = {len(data)};\n\n")
        f.write("#endif\n")

    print(f"Generated {png_path} ({len(data)} bytes) and {hdr_path}")

if __name__ == "__main__":
    main()
