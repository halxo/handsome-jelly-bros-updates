#!/usr/bin/env python3
"""
Sprite generator for Handsome Jelly Bros (Empathy 2D Engine).
Generates all 2D game sprites as 32-bit uncompressed BGRA .tga files
plus an .ico file for the Windows executables and NSIS installer.
"""
import os
import struct
import math
from PIL import Image, ImageDraw, ImageFont, ImageOps, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "assets", "sprites")
SOURCE_PHOTO = "/home/antigravity/images.jpg"

os.makedirs(OUT_DIR, exist_ok=True)


def save_tga(img: Image.Image, name: str):
    """Save an RGBA PIL Image as an uncompressed 32-bit top-left BGRA .tga file."""
    rgba = img.convert("RGBA")
    w, h = rgba.size
    header = struct.pack(
        "<BBBHHBHHHHBB",
        0,     # ID length
        0,     # Color map type
        2,     # Uncompressed true-color
        0, 0, 0,  # Color map spec
        0, 0,  # X/Y origin
        w, h,
        32,    # 32 bpp
        0x28,  # Top-left origin + 8 alpha bits
    )
    raw = rgba.tobytes("raw", "BGRA")
    path = os.path.join(OUT_DIR, name)
    with open(path, "wb") as f:
        f.write(header)
        f.write(raw)
    return path


def load_handsome_face(size: int) -> Image.Image:
    """Crop the handsome man's smiling face into a glossy circular cartoony sprite."""
    photo = Image.open(SOURCE_PHOTO).convert("RGBA")
    pw, ph = photo.size
    # Tight portrait crop centered on his face
    crop_box = (int(pw * 0.12), int(ph * 0.03), int(pw * 0.88), int(ph * 0.79))
    face = photo.crop(crop_box).resize((size, size), Image.Resampling.LANCZOS)

    # Slight saturation/contrast pop for cartoony look
    mask = Image.new("L", (size, size), 0)
    mdraw = ImageDraw.Draw(mask)
    mdraw.ellipse((2, 2, size - 3, size - 3), fill=255)

    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    out.paste(face, (0, 0), mask)

    # Glossy jelly highlight + thick dark outline
    d = ImageDraw.Draw(out)
    d.ellipse((int(size * 0.22), int(size * 0.06), int(size * 0.48), int(size * 0.17)),
              fill=(255, 255, 255, 55))
    d.ellipse((1, 1, size - 2, size - 2), outline=(30, 27, 75, 255), width=3)
    return out


def make_hero_sprites():
    face = load_handsome_face(44)

    def build_frame(left_foot, right_foot, left_hand, right_hand, head_y, star=False, flip_hat=False):
        img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)

        if star:
            # Rainbow/golden glowing jelly aura
            d.ellipse((2, 2, 62, 62), fill=(253, 224, 71, 120), outline=(250, 204, 21, 220), width=3)

        # Bouncy Mario-style red jelly shoes
        for (fx, fy) in (left_foot, right_foot):
            d.ellipse((fx - 10, fy - 6, fx + 10, fy + 6), fill=(225, 29, 72, 255), outline=(76, 5, 25, 255), width=2)
            d.ellipse((fx - 5, fy - 4, fx + 2, fy - 1), fill=(255, 160, 185, 200))

        # Paste handsome face bubble
        img.alpha_composite(face, (10, head_y))

        # Cartoon white gloves
        for (hx, hy) in (left_hand, right_hand):
            d.ellipse((hx - 6, hy - 6, hx + 6, hy + 6), fill=(255, 255, 255, 255), outline=(30, 41, 59, 255), width=2)

        return img

    idle = build_frame((22, 56), (42, 56), (9, 36), (55, 36), 8)
    run1 = build_frame((17, 55), (46, 57), (8, 30), (56, 40), 7)
    run2 = build_frame((26, 57), (38, 54), (10, 40), (54, 30), 9)
    jump = build_frame((20, 56), (44, 53), (8, 22), (56, 22), 5)
    star = build_frame((21, 56), (43, 56), (8, 28), (56, 28), 7, star=True)

    save_tga(idle, "hero_idle.tga")
    save_tga(run1, "hero_run1.tga")
    save_tga(run2, "hero_run2.tga")
    save_tga(jump, "hero_jump.tga")
    save_tga(star, "hero_star.tga")

    # Also save app_icon.ico
    ico_face = load_handsome_face(128)
    ico_path = os.path.join(OUT_DIR, "app_icon.ico")
    ico_face.save(ico_path, format="ICO", sizes=[(16, 16), (32, 32), (48, 48), (64, 64), (128, 128)])
    print("Generated hero sprites + app_icon.ico")


def make_empathy_sprites():
    def draw_blob(w, h, fill, dark, light, squish=False, boss=False, frame=0):
        img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        pad = 3
        top_off = 3 if frame == 1 else 0
        if boss:
            top_off += 12

        if squish:
            d.rounded_rectangle((2, 4, w - 3, h - 2), radius=8, fill=fill, outline=dark, width=3)
            d.rounded_rectangle((10, 7, w - 12, 11), radius=3, fill=light)
            # X_X eyes
            d.line((16, 9, 22, 14), fill=(30, 27, 75, 255), width=2)
            d.line((22, 9, 16, 14), fill=(30, 27, 75, 255), width=2)
            d.line((w - 22, 9, w - 16, 14), fill=(30, 27, 75, 255), width=2)
            d.line((w - 16, 9, w - 22, 14), fill=(30, 27, 75, 255), width=2)
            return img

        # Body
        d.rounded_rectangle((pad, pad + top_off, w - pad - 1, h - pad - 1),
                            radius=int(w * 0.36), fill=fill, outline=dark, width=3)
        # Specular shine
        d.ellipse((int(w * 0.16), pad + top_off + int(h * 0.1),
                   int(w * 0.42), pad + top_off + int(h * 0.24)), fill=light)

        # Boss crown
        if boss:
            cx = w // 2
            cy = pad + top_off + 2
            crown = [
                (cx - 20, cy), (cx - 24, cy - 16), (cx - 10, cy - 8),
                (cx, cy - 20), (cx + 10, cy - 8), (cx + 24, cy - 16), (cx + 20, cy)
            ]
            d.polygon(crown, fill=(250, 204, 21, 255), outline=(146, 64, 14, 255))

        # Eyes
        cy_eye = pad + top_off + int((h - top_off) * 0.45)
        eye_r = 9 if boss else 6
        off_x = int(w * 0.18)
        cx = w // 2
        for sx in (-1, 1):
            ex = cx + sx * off_x
            d.ellipse((ex - eye_r, cy_eye - eye_r, ex + eye_r, cy_eye + eye_r),
                      fill=(255, 255, 255, 255), outline=dark, width=2)
            pr = max(2, eye_r // 2)
            px = ex + (2 if frame == 0 else -1)
            d.ellipse((px - pr, cy_eye - pr, px + pr, cy_eye + pr), fill=(30, 27, 75, 255))

        # Angry dramatic brows
        bw = 11 if boss else 7
        d.line((cx - off_x - bw, cy_eye - eye_r - 5, cx - off_x + bw - 2, cy_eye - eye_r), fill=dark, width=3)
        d.line((cx + off_x + bw, cy_eye - eye_r - 5, cx + off_x - bw + 2, cy_eye - eye_r), fill=dark, width=3)

        # Mouth
        my = cy_eye + (16 if boss else 10)
        mw = 12 if boss else 7
        d.arc((cx - mw, my - 5, cx + mw, my + 7), start=0, end=180, fill=dark, width=3)

        return img

    save_tga(draw_blob(48, 48, (147, 51, 234, 255), (88, 28, 135, 255), (216, 180, 254, 170), frame=0), "empathy_patrol1.tga")
    save_tga(draw_blob(48, 48, (147, 51, 234, 255), (88, 28, 135, 255), (216, 180, 254, 170), frame=1), "empathy_patrol2.tga")
    save_tga(draw_blob(56, 20, (168, 85, 247, 255), (88, 28, 135, 255), (233, 213, 255, 170), squish=True), "empathy_squished.tga")

    save_tga(draw_blob(48, 48, (244, 63, 94, 255), (159, 18, 57, 255), (253, 164, 175, 170), frame=0), "empathy_hopper1.tga")
    save_tga(draw_blob(48, 48, (244, 63, 94, 255), (159, 18, 57, 255), (253, 164, 175, 170), frame=1), "empathy_hopper2.tga")

    save_tga(draw_blob(96, 96, (219, 39, 119, 255), (131, 24, 67, 255), (249, 168, 212, 180), boss=True, frame=0), "empathy_boss1.tga")
    save_tga(draw_blob(96, 96, (219, 39, 119, 255), (131, 24, 67, 255), (249, 168, 212, 180), boss=True, frame=1), "empathy_boss2.tga")
    print("Generated Empathy enemy sprites")


def make_coins():
    widths = [24, 18, 8, 18]
    for idx, cw in enumerate(widths, 1):
        img = Image.new("RGBA", (28, 28), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        x0 = (28 - cw) // 2
        x1 = x0 + cw
        d.ellipse((x0, 2, x1, 26), fill=(251, 191, 36, 255), outline=(180, 83, 9, 255), width=2)
        if cw >= 16:
            d.ellipse((x0 + 4, 6, x1 - 4, 22), outline=(245, 158, 11, 255), width=2)
            d.rectangle((12, 8, 15, 20), fill=(254, 240, 138, 255))
        save_tga(img, f"coin_{idx}.tga")
    print("Generated coin sprites")


def make_tiles():
    styles = {
        "tile_lime.tga":       ((82, 214, 129, 255), (33, 150, 83, 255),  (168, 245, 194, 220)),
        "tile_strawberry.tga": ((255, 92, 138, 255), (201, 24, 74, 255),  (255, 179, 200, 220)),
        "tile_blueberry.tga":  ((94, 139, 255, 255), (43, 89, 195, 255),  (175, 200, 255, 220)),
        "tile_mango.tga":      ((255, 183, 3, 255),  (217, 119, 6, 255),  (255, 232, 145, 220)),
        "tile_used.tga":       ((156, 163, 175, 255), (75, 85, 99, 255),  (209, 213, 219, 220)),
    }
    for fname, (fill, dark, light) in styles.items():
        img = Image.new("RGBA", (48, 48), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        d.rounded_rectangle((1, 1, 46, 46), radius=10, fill=fill, outline=dark, width=3)
        d.rounded_rectangle((6, 5, 41, 14), radius=4, fill=light)
        d.ellipse((9, 7, 17, 12), fill=(255, 255, 255, 200))
        if fname == "tile_used.tga":
            for rx, ry in [(8, 8), (38, 8), (8, 38), (38, 38)]:
                d.ellipse((rx - 2, ry - 2, rx + 2, ry + 2), fill=dark)
        save_tga(img, fname)

    # Bounce pad (48x32)
    b = Image.new("RGBA", (48, 32), (0, 0, 0, 0))
    d = ImageDraw.Draw(b)
    d.rounded_rectangle((1, 1, 46, 30), radius=10, fill=(255, 42, 133, 255), outline=(157, 2, 87, 255), width=3)
    d.rounded_rectangle((6, 4, 41, 10), radius=3, fill=(255, 160, 210, 230))
    # Up chevrons
    for ox in (14, 24, 34):
        d.line((ox - 5, 22, ox, 15, ox + 5, 22), fill=(255, 255, 255, 255), width=3)
    save_tga(b, "tile_bounce.tga")

    # Question block (48x48)
    q = Image.new("RGBA", (48, 48), (0, 0, 0, 0))
    d = ImageDraw.Draw(q)
    d.rounded_rectangle((1, 1, 46, 46), radius=9, fill=(251, 191, 36, 255), outline=(180, 83, 9, 255), width=3)
    d.rounded_rectangle((6, 5, 41, 13), radius=4, fill=(254, 240, 138, 220))
    for rx, ry in [(8, 8), (39, 8), (8, 39), (39, 39)]:
        d.ellipse((rx - 2, ry - 2, rx + 2, ry + 2), fill=(180, 83, 9, 255))
    # Bold pixel ?
    d.arc((15, 11, 33, 25), start=180, end=45, fill=(120, 53, 15, 255), width=5)
    d.line((24, 22, 24, 30), fill=(120, 53, 15, 255), width=5)
    d.ellipse((21, 33, 27, 39), fill=(120, 53, 15, 255))
    save_tga(q, "tile_qblock.tga")
    print("Generated jelly tile sprites")


def make_world_and_hud_sprites():
    # Cloud (128x64)
    c = Image.new("RGBA", (128, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(c)
    d.ellipse((10, 24, 54, 58), fill=(255, 255, 255, 235), outline=(148, 163, 184, 180), width=2)
    d.ellipse((34, 8, 92, 58), fill=(255, 255, 255, 245), outline=(148, 163, 184, 180), width=2)
    d.ellipse((74, 24, 118, 58), fill=(255, 255, 255, 235), outline=(148, 163, 184, 180), width=2)
    d.rectangle((26, 26, 102, 56), fill=(255, 255, 255, 245))
    save_tga(c, "cloud.tga")

    # Pastel jelly hill with cute Mario-style eyes (256x140)
    h = Image.new("RGBA", (256, 140), (0, 0, 0, 0))
    d = ImageDraw.Draw(h)
    d.pieslice((6, 10, 250, 270), start=180, end=360, fill=(134, 239, 172, 210), outline=(34, 197, 94, 220), width=4)
    d.ellipse((55, 34, 110, 58), fill=(220, 252, 231, 150))
    # Cute hill eyes
    d.ellipse((105, 58, 117, 78), fill=(21, 128, 61, 220))
    d.ellipse((139, 58, 151, 78), fill=(21, 128, 61, 220))
    d.ellipse((108, 61, 112, 66), fill=(255, 255, 255, 230))
    d.ellipse((142, 61, 146, 66), fill=(255, 255, 255, 230))
    save_tga(h, "hill.tga")

    # Flag pole (24x180)
    fp = Image.new("RGBA", (24, 180), (0, 0, 0, 0))
    d = ImageDraw.Draw(fp)
    d.rounded_rectangle((8, 16, 16, 179), radius=4, fill=(248, 250, 252, 255), outline=(51, 65, 85, 255), width=2)
    d.ellipse((2, 2, 22, 22), fill=(251, 191, 36, 255), outline=(146, 64, 14, 255), width=2)
    save_tga(fp, "flag_pole.tga")

    # Flag banners (68x44)
    for idx, dy in enumerate((0, 4), 1):
        fb = Image.new("RGBA", (68, 44), (0, 0, 0, 0))
        d = ImageDraw.Draw(fb)
        poly = [(2, 4), (64, 16 + dy), (2, 38)]
        d.polygon(poly, fill=(236, 72, 153, 255), outline=(131, 24, 67, 255))
        d.line(poly + [poly[0]], fill=(131, 24, 67, 255), width=3)
        save_tga(fb, f"flag_banner{idx}.tga")

    # Hearts (24x24)
    for filled, name in [(True, "heart_full.tga"), (False, "heart_empty.tga")]:
        ht = Image.new("RGBA", (24, 24), (0, 0, 0, 0))
        d = ImageDraw.Draw(ht)
        col = (244, 63, 94, 255) if filled else (100, 116, 139, 130)
        out = (136, 19, 55, 255) if filled else (71, 85, 105, 190)
        d.ellipse((2, 4, 13, 15), fill=col, outline=out, width=2)
        d.ellipse((11, 4, 22, 15), fill=col, outline=out, width=2)
        d.polygon([(3, 11), (12, 22), (21, 11)], fill=col)
        d.line([(3, 12), (12, 22), (21, 12)], fill=out, width=2)
        if filled:
            d.ellipse((5, 7, 8, 10), fill=(255, 228, 230, 220))
        save_tga(ht, name)

    # Glossy jelly droplet particles (16x16)
    pcols = {
        "particle_gold.tga":   ((251, 191, 36, 255), (180, 83, 9, 255)),
        "particle_purple.tga": ((192, 132, 252, 255), (107, 33, 168, 255)),
        "particle_pink.tga":   ((244, 114, 182, 255), (157, 23, 77, 255)),
        "particle_white.tga":  ((255, 255, 255, 240), (148, 163, 184, 200)),
    }
    for fname, (fill, dark) in pcols.items():
        pt = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
        d = ImageDraw.Draw(pt)
        d.ellipse((2, 2, 14, 14), fill=fill, outline=dark, width=2)
        d.ellipse((4, 4, 8, 7), fill=(255, 255, 255, 200))
        save_tga(pt, fname)

    # Badges & bitmap font atlas
    def make_badge(text, w, h, bg, border):
        img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        d.rounded_rectangle((1, 1, w - 2, h - 2), radius=h // 2, fill=bg, outline=border, width=2)
        try:
            font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 11)
        except Exception:
            font = ImageFont.load_default()
        bbox = d.textbbox((0, 0), text, font=font)
        tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
        d.text(((w - tw) // 2, (h - th) // 2 - 1), text, fill=(255, 255, 255, 255), font=font)
        return img

    save_tga(make_badge("EMPATHY", 74, 20, (76, 29, 149, 240), (216, 180, 254, 255)), "badge_empathy.tga")
    save_tga(make_badge("BOSS EMPATHY", 112, 22, (157, 23, 77, 245), (253, 224, 71, 255)), "badge_boss.tga")

    # 2D Sprite Font Atlas (ASCII 32..95, 16 cols x 4 rows, 16x16 per cell = 256x64)
    atlas = Image.new("RGBA", (256, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(atlas)
    try:
        font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 13)
    except Exception:
        font = ImageFont.load_default()
    for code in range(32, 96):
        idx = code - 32
        col = idx % 16
        row = idx // 16
        ch = chr(code)
        cx = col * 16 + 3
        cy = row * 16 + 1
        # Crisp dark outline
        for ox, oy in [(-1, 0), (1, 0), (0, -1), (0, 1)]:
            d.text((cx + ox, cy + oy), ch, fill=(30, 27, 75, 255), font=font)
        d.text((cx, cy), ch, fill=(255, 255, 255, 255), font=font)
    save_tga(atlas, "font_atlas.tga")

    # Title Banner Sprite (520x120)
    banner = Image.new("RGBA", (520, 120), (0, 0, 0, 0))
    d = ImageDraw.Draw(banner)
    d.rounded_rectangle((4, 4, 516, 116), radius=28, fill=(236, 72, 153, 240), outline=(131, 24, 67, 255), width=5)
    d.rounded_rectangle((14, 10, 506, 36), radius=14, fill=(255, 180, 220, 120))
    try:
        f_big = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 34)
        f_sub = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 15)
    except Exception:
        f_big = f_sub = ImageFont.load_default()
    title = "HANDSOME JELLY BROS"
    tb = d.textbbox((0, 0), title, font=f_big)
    tx = (520 - (tb[2] - tb[0])) // 2
    for ox, oy in [(-2, 2), (2, 2), (0, 3), (-2, -2), (2, -2)]:
        d.text((tx + ox, 22 + oy), title, fill=(76, 5, 25, 255), font=f_big)
    d.text((tx, 22), title, fill=(254, 240, 138, 255), font=f_big)

    sub = "POWERED BY EMPATHY 2D ENGINE  •  STOMP EMPATHY!"
    sb = d.textbbox((0, 0), sub, font=f_sub)
    sx = (520 - (sb[2] - sb[0])) // 2
    d.text((sx + 1, 78 + 1), sub, fill=(76, 5, 25, 255), font=f_sub)
    d.text((sx, 78), sub, fill=(255, 255, 255, 255), font=f_sub)
    save_tga(banner, "title_banner.tga")
    print("Generated world, HUD, font atlas, and title sprites")


def make_extra_sprites():
    # 1. Sunglasses Handsome (64x64)
    face = load_handsome_face(44)
    sh = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(sh)
    for (fx, fy) in ((21, 56), (43, 56)):
        d.ellipse((fx - 10, fy - 6, fx + 10, fy + 6), fill=(225, 29, 72, 255), outline=(76, 5, 25, 255), width=2)
    sh.alpha_composite(face, (10, 7))
    # Cool pixel sunglasses across eyes
    d.rectangle((18, 22, 31, 29), fill=(15, 23, 42, 255), outline=(250, 204, 21, 255), width=1)
    d.rectangle((33, 22, 46, 29), fill=(15, 23, 42, 255), outline=(250, 204, 21, 255), width=1)
    d.rectangle((30, 23, 34, 26), fill=(250, 204, 21, 255))
    d.line((20, 24, 24, 24), fill=(255, 255, 255, 200), width=1)
    d.line((35, 24, 39, 24), fill=(255, 255, 255, 200), width=1)
    for (hx, hy) in ((8, 28), (56, 28)):
        d.ellipse((hx - 6, hy - 6, hx + 6, hy + 6), fill=(255, 255, 255, 255), outline=(30, 41, 59, 255), width=2)
    save_tga(sh, "hero_shades.tga")

    # 2. Spiky Empathy (48x52)
    for frame in (0, 1):
        sp = Image.new("RGBA", (48, 52), (0, 0, 0, 0))
        d = ImageDraw.Draw(sp)
        top_off = 3 if frame == 1 else 0
        # 3 sharp silver/yellow spikes on top
        for sx in (12, 24, 36):
            d.polygon([(sx - 6, 14 + top_off), (sx, 1 + top_off), (sx + 6, 14 + top_off)],
                      fill=(253, 224, 71, 255), outline=(120, 53, 15, 255))
        d.rounded_rectangle((3, 10 + top_off, 44, 49), radius=15,
                            fill=(14, 165, 233, 255), outline=(7, 89, 133, 255), width=3)
        d.ellipse((9, 14 + top_off, 20, 22 + top_off), fill=(186, 230, 253, 180))
        for ex in (16, 32):
            d.ellipse((ex - 5, 24 + top_off, ex + 5, 34 + top_off), fill=(255, 255, 255, 255), outline=(7, 89, 133, 255), width=2)
            d.ellipse((ex - 2, 27 + top_off, ex + 2, 31 + top_off), fill=(15, 23, 42, 255))
        d.line((10, 20 + top_off, 20, 24 + top_off), fill=(7, 89, 133, 255), width=3)
        d.line((38, 20 + top_off, 28, 24 + top_off), fill=(7, 89, 133, 255), width=3)
        save_tga(sp, f"empathy_spiky{frame + 1}.tga")

    # 3. Boss Jelly Shockwave (28x28)
    sw = Image.new("RGBA", (28, 28), (0, 0, 0, 0))
    d = ImageDraw.Draw(sw)
    d.ellipse((2, 2, 26, 26), fill=(244, 63, 94, 240), outline=(253, 224, 71, 255), width=3)
    d.ellipse((8, 8, 20, 20), fill=(254, 240, 138, 255))
    save_tga(sw, "jelly_shockwave.tga")

    # 4. Double-Jump Jelly Boots Power-Up (32x32)
    bt = Image.new("RGBA", (32, 32), (0, 0, 0, 0))
    d = ImageDraw.Draw(bt)
    d.rounded_rectangle((4, 6, 16, 22), radius=4, fill=(56, 189, 248, 255), outline=(12, 74, 110, 255), width=2)
    d.rounded_rectangle((4, 18, 28, 28), radius=6, fill=(56, 189, 248, 255), outline=(12, 74, 110, 255), width=2)
    d.polygon([(18, 12), (28, 6), (24, 16)], fill=(253, 224, 71, 255), outline=(161, 98, 7, 255))
    save_tga(bt, "boot_powerup.tga")

    # 5. Checkpoint Flags (32x64)
    for active, name in [(False, "checkpoint_off.tga"), (True, "checkpoint_on.tga")]:
        cp = Image.new("RGBA", (32, 64), (0, 0, 0, 0))
        d = ImageDraw.Draw(cp)
        d.rounded_rectangle((6, 8, 12, 62), radius=3, fill=(241, 245, 249, 255), outline=(51, 65, 85, 255), width=2)
        d.ellipse((4, 4, 14, 14), fill=(251, 191, 36, 255), outline=(146, 64, 14, 255), width=2)
        fcol = (34, 197, 94, 255) if active else (148, 163, 184, 230)
        fout = (20, 83, 45, 255) if active else (71, 85, 105, 255)
        d.polygon([(12, 12), (30, 20), (12, 28)], fill=fcol, outline=fout)
        save_tga(cp, name)
    print("Generated extra DLC, Spiky Empathy, Boot, Shockwave, and Checkpoint sprites")


if __name__ == "__main__":
    make_hero_sprites()
    make_empathy_sprites()
    make_coins()
    make_tiles()
    make_world_and_hud_sprites()
    make_extra_sprites()
    print(f"Done! All 2D sprites written to {OUT_DIR}")
