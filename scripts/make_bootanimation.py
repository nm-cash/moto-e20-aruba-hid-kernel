#!/usr/bin/env python3
"""
Generate a 720x1600 Android bootanimation.zip matching the Aruba Vault aesthetic
(pitch-black OLED, hexagonal circuit frame, cyan+emerald padlock locking shut,
pulsing circuit traces, minimalist typography).

Usage:
  make_bootanimation.py [--out bootanimation.zip] [--work-dir ./bootanim-build]
"""
import argparse
import math
import os
import zipfile
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

W, H = 720, 1600
CX, CY = W // 2, 760

FONT_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf"
FONT_REG = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"

CYAN = (56, 189, 248)     # #38BDF8
EMERALD = (52, 211, 153)  # #34D399
SLATE = (45, 58, 78)
SLATE_HI = (78, 100, 130)
WHITE = (226, 232, 240)
DIM = (100, 116, 139)

TRACES = [
    [(CX - 168, CY - 34), (CX - 216, CY - 34), (CX - 238, CY - 58)],
    [(CX - 170, CY + 26), (CX - 220, CY + 26)],
    [(CX + 168, CY - 34), (CX + 216, CY - 34), (CX + 238, CY - 58)],
    [(CX + 170, CY + 26), (CX + 220, CY + 26)],
    [(CX - 26, CY + 170), (CX - 26, CY + 216)],
    [(CX, CY + 170), (CX, CY + 238)],
    [(CX + 26, CY + 170), (CX + 26, CY + 216)],
]


def lerp(a, b, t):
    return a + (b - a) * max(0.0, min(1.0, t))


def ease_out_cubic(t):
    t = max(0.0, min(1.0, t))
    return 1.0 - (1.0 - t) ** 3


def ease_in_out(t):
    t = max(0.0, min(1.0, t))
    return 0.5 - 0.5 * math.cos(math.pi * t)


def hex_points(cx, cy, r):
    return [
        (cx + r * math.cos(math.radians(60 * i)),
         cy + r * math.sin(math.radians(60 * i)))
        for i in range(6)
    ]


def scale_color(rgb, alpha):
    a = max(0.0, min(1.0, alpha))
    return tuple(int(c * a) for c in rgb)


def draw_padlock(glow_layer, sharp_layer, cx, cy, shackle_lift, alpha, glow_strength):
    if alpha <= 0.01:
        return
    gd = ImageDraw.Draw(glow_layer)
    sd = ImageDraw.Draw(sharp_layer)

    cyan_a = scale_color(CYAN, alpha)
    em_a = scale_color(EMERALD, alpha)
    cyan_g = scale_color(CYAN, alpha * glow_strength)
    em_g = scale_color(EMERALD, alpha * glow_strength)

    sw = 66
    sh_top = cy - 72 - shackle_lift
    body_top = cy - 10
    body_w, body_h = 112, 86
    bx0, by0 = cx - body_w // 2, body_top
    bx1, by1 = cx + body_w // 2, body_top + body_h

    arc_box = [cx - sw // 2, sh_top, cx + sw // 2, sh_top + sw]
    leg_y0 = sh_top + sw // 2
    leg_y1_left = body_top + 2
    leg_y1_right = body_top + 2 - int(shackle_lift * 0.45)

    for draw_obj, col, w in [(gd, cyan_g, 11), (sd, cyan_a, 7)]:
        draw_obj.arc(arc_box, start=180, end=360, fill=col, width=w)
        draw_obj.line([(cx - sw // 2 + 3, leg_y0), (cx - sw // 2 + 3, leg_y1_left)], fill=col, width=w)
        draw_obj.line([(cx + sw // 2 - 3, leg_y0), (cx + sw // 2 - 3, leg_y1_right)], fill=col, width=w)

    for draw_obj, col, w in [(gd, em_g, 10), (sd, em_a, 6)]:
        draw_obj.rounded_rectangle([bx0, by0, bx1, by1], radius=16, outline=col, width=w)

    kh_cy = by0 + 36
    for draw_obj, col in [(gd, em_g), (sd, em_a)]:
        draw_obj.ellipse([cx - 10, kh_cy - 10, cx + 10, kh_cy + 10], fill=col)
        draw_obj.polygon([(cx - 5, kh_cy + 5), (cx + 5, kh_cy + 5), (cx + 7, kh_cy + 26), (cx - 7, kh_cy + 26)], fill=col)


def draw_polyline_partial(draw, pts, frac, color, width):
    if frac <= 0:
        return
    segs = []
    total = 0.0
    for i in range(len(pts) - 1):
        L = math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1])
        segs.append((pts[i], pts[i + 1], L))
        total += L
    rem = total * min(1.0, frac)
    for p0, p1, L in segs:
        if rem <= 0:
            break
        if rem >= L:
            draw.line([p0, p1], fill=color, width=width)
            rem -= L
        else:
            t = rem / L if L > 0 else 0
            pm = (lerp(p0[0], p1[0], t), lerp(p0[1], p1[1], t))
            draw.line([p0, pm], fill=color, width=width)
            rem = 0


def point_on_polyline(pts, frac):
    segs = []
    total = 0.0
    for i in range(len(pts) - 1):
        L = math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1])
        segs.append((pts[i], pts[i + 1], L))
        total += L
    dist = total * max(0.0, min(1.0, frac))
    for p0, p1, L in segs:
        if dist <= L or L == 0:
            t = dist / L if L > 0 else 0
            return (lerp(p0[0], p1[0], t), lerp(p0[1], p1[1], t))
        dist -= L
    return pts[-1]


def render_frame(hex_prog, trace_prog, lock_alpha, shackle_lift, glow_str, text_alpha, pulse_phase, loop_mode=False):
    base = Image.new("RGB", (W, H), (0, 0, 0))
    glow = Image.new("RGB", (W, H), (0, 0, 0))
    sharp = Image.new("RGB", (W, H), (0, 0, 0))

    sd = ImageDraw.Draw(sharp)
    gd = ImageDraw.Draw(glow)

    if hex_prog > 0:
        h_out = hex_points(CX, CY, 196)
        h_in = hex_points(CX, CY, 168)
        col_out = scale_color(SLATE_HI, min(1.0, hex_prog * 1.2))
        col_in = scale_color(SLATE, min(1.0, hex_prog * 1.2))
        draw_polyline_partial(sd, h_out + [h_out[0]], hex_prog, col_out, 2)
        draw_polyline_partial(sd, h_in + [h_in[0]], max(0.0, (hex_prog - 0.15) / 0.85), col_in, 2)

        if loop_mode:
            loop_pts = h_out + [h_out[0]]
            for k in range(8):
                f = (pulse_phase - k * 0.012) % 1.0
                px, py = point_on_polyline(loop_pts, f)
                fade = (1.0 - k / 8.0) * 0.75
                c_hi = scale_color(EMERALD, fade)
                r = 3 if k == 0 else 2
                gd.ellipse([px - r - 2, py - r - 2, px + r + 2, py + r + 2], fill=c_hi)
                sd.ellipse([px - r, py - r, px + r, py + r], fill=c_hi)

    if trace_prog > 0:
        for idx, tr in enumerate(TRACES):
            draw_polyline_partial(sd, tr, trace_prog, SLATE_HI, 2)
            if trace_prog >= 0.95:
                ex, ey = tr[-1]
                node_pulse = 0.65 + 0.35 * math.sin(pulse_phase * 2 * math.pi + idx * 0.9) if loop_mode else trace_prog
                nc = scale_color(EMERALD, node_pulse)
                gd.ellipse([ex - 7, ey - 7, ex + 7, ey + 7], fill=scale_color(EMERALD, node_pulse * 0.6))
                sd.ellipse([ex - 5, ey - 5, ex + 5, ey + 5], outline=nc, width=2, fill=(0, 0, 0))
                if loop_mode:
                    tp = (pulse_phase * 1.5 + idx * 0.17) % 1.0
                    if tp < 0.65:
                        sx, sy = point_on_polyline(tr, tp / 0.65)
                        sc = scale_color(CYAN if idx % 2 == 0 else EMERALD, 0.75 * math.sin(math.pi * tp / 0.65))
                        gd.ellipse([sx - 4, sy - 4, sx + 4, sy + 4], fill=sc)
                        sd.ellipse([sx - 2, sy - 2, sx + 2, sy + 2], fill=sc)

    draw_padlock(glow, sharp, CX, CY, shackle_lift, lock_alpha, glow_str)

    glow_blur = glow.filter(ImageFilter.GaussianBlur(radius=9))
    img = ImageChops.add(base, glow_blur)
    img = ImageChops.add(img, sharp)

    if text_alpha > 0.01:
        td = ImageDraw.Draw(img)
        f_title = ImageFont.truetype(FONT_BOLD, 28)
        f_sub = ImageFont.truetype(FONT_REG, 17)
        f_foot = ImageFont.truetype(FONT_REG, 14)

        title = "A R U B A   V A U L T"
        sub = "OFF-GRID  ·  USB HID  ·  AIR-GAP"
        foot = "DM-VERITY ENFORCING  ·  KERNEL v3"

        for txt, font, y, col in [
            (title, f_title, CY + 295, scale_color(WHITE, text_alpha)),
            (sub, f_sub, CY + 340, scale_color(EMERALD, text_alpha * 0.9)),
            (foot, f_foot, H - 110, scale_color(DIM, text_alpha * 0.85)),
        ]:
            bbox = td.textbbox((0, 0), txt, font=font)
            tw = bbox[2] - bbox[0]
            td.text(((W - tw) // 2, y), txt, font=font, fill=col)

        if loop_mode:
            dot_a = 0.45 + 0.55 * (0.5 + 0.5 * math.sin(pulse_phase * 2 * math.pi))
            bbox = td.textbbox((0, 0), foot, font=f_foot)
            tw = bbox[2] - bbox[0]
            dx = (W - tw) // 2 - 18
            dy = H - 102
            td.ellipse([dx - 4, dy - 4, dx + 4, dy + 4], fill=scale_color(EMERALD, dot_a))

    return img


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="bootanimation.zip")
    ap.add_argument("--work-dir", default="bootanim-build")
    args = ap.parse_args()

    p0 = os.path.join(args.work_dir, "part0")
    p1 = os.path.join(args.work_dir, "part1")
    os.makedirs(p0, exist_ok=True)
    os.makedirs(p1, exist_ok=True)

    n0 = 36
    for i in range(n0):
        t = i / (n0 - 1)
        hex_p = ease_out_cubic(min(1.0, t / 0.45))
        trace_p = ease_out_cubic(max(0.0, (t - 0.30) / 0.35))
        lock_a = ease_out_cubic(max(0.0, (t - 0.20) / 0.30))
        lock_close = ease_in_out(max(0.0, (t - 0.45) / 0.27))
        shackle_lift = int(round(18 * (1.0 - lock_close)))
        flash = math.exp(-((t - 0.72) / 0.08) ** 2) * 0.55
        glow_s = 0.55 + flash
        text_a = ease_out_cubic(max(0.0, (t - 0.58) / 0.35))
        im = render_frame(hex_p, trace_p, lock_a, shackle_lift, glow_s, text_a, 0.0, loop_mode=False)
        im.save(os.path.join(p0, f"{i:05d}.png"), optimize=True)

    n1 = 48
    for i in range(n1):
        phase = i / n1
        glow_s = 0.50 + 0.22 * (0.5 + 0.5 * math.sin(phase * 2 * math.pi))
        im = render_frame(1.0, 1.0, 1.0, 0, glow_s, 1.0, phase, loop_mode=True)
        im.save(os.path.join(p1, f"{i:05d}.png"), optimize=True)

    desc_path = os.path.join(args.work_dir, "desc.txt")
    with open(desc_path, "w", newline="\n") as f:
        f.write(f"{W} {H} 30\np 1 0 part0\np 0 0 part1\n")

    with zipfile.ZipFile(args.out, "w", compression=zipfile.ZIP_STORED) as zf:
        zf.write(desc_path, "desc.txt")
        for part in ("part0", "part1"):
            d = os.path.join(args.work_dir, part)
            for fn in sorted(os.listdir(d)):
                zf.write(os.path.join(d, fn), f"{part}/{fn}")

    print(f"[+] Built {args.out} ({os.path.getsize(args.out) / 1024:.1f} KiB, {n0}+{n1} frames)")


if __name__ == "__main__":
    main()
