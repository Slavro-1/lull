#!/usr/bin/env python3
"""Midnight Sleeper — 2x-supersampled 2.5D PBR luxury Pullman compartment + seamless 3-layer alpine panorama."""
import sys
from math import atan2, cos, hypot, pi, sin, sqrt, tau
from pathlib import Path
from random import Random

import cairo
from PIL import Image

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'rainroom'))
from atelier import *  # noqa: E402,F403


# ── Seamless 3-Band Exterior Alpine Panorama Atlas (emissive.png: 3840 x 1440) ──
# Band 0 (y:  22..468, base 468): High snow-carved alpine peaks & organic ravines
# Band 1 (y: 500..946, base 946): Spruce foothills, 8-arch stone viaduct & two alpine villages
# Band 2 (y: 976..1418, base 1418): Detailed foreground pine & spruce treeline
def build_panorama_atlas(pw=3840, ph=1440):
    scale = 2
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, pw * scale, ph * scale)
    px = cairo.Context(surf)
    px.scale(scale, scale)
    px.set_line_cap(cairo.LINE_CAP_ROUND)
    px.set_line_join(cairo.LINE_JOIN_ROUND)
    prng = Random(4917)
    R = prng.uniform
    C = prng.choice

    def p_rgb(hx):
        return tuple(v / 255.0 for v in bytes.fromhex(hx))

    def p_src(col, a=1.0):
        if isinstance(col, str):
            px.set_source_rgba(*p_rgb(col), a)
        else:
            px.set_source(col)

    def p_vgrad(y0, y1, *stops_list):
        g = cairo.LinearGradient(0, y0, 0, y1)
        for i, item in enumerate(stops_list):
            if isinstance(item, str):
                g.add_color_stop_rgba(i / max(1, len(stops_list) - 1), *p_rgb(item), 1.0)
            else:
                f, hx, *al = item
                g.add_color_stop_rgba(f, *p_rgb(hx), al[0] if al else 1.0)
        return g

    def p_glow(x, y, r, hx, a=0.45):
        for off in wrap_offsets([x - r, x + r]):
            g = cairo.RadialGradient(x + off, y, 0.0, x + off, y, r)
            g.add_color_stop_rgba(0.0, *p_rgb(hx), a)
            g.add_color_stop_rgba(0.38, *p_rgb(hx), a * 0.42)
            g.add_color_stop_rgba(1.0, *p_rgb(hx), 0.0)
            px.set_source(g)
            px.arc(x + off, y, r, 0, tau)
            px.fill()

    def wrap_offsets(xs):
        mn, mx = min(xs), max(xs)
        offs = [0]
        if mn < 180:
            offs.append(pw)
        if mx > pw - 180:
            offs.append(-pw)
        return offs

    def p_poly(pts, col, w=0.0, a=1.0, close=True):
        xs = [pt[0] for pt in pts]
        for off in wrap_offsets(xs):
            p_src(col, a)
            px.new_path()
            px.move_to(pts[0][0] + off, pts[0][1])
            for pt in pts[1:]:
                if len(pt) == 6:
                    px.curve_to(pt[0] + off, pt[1], pt[2] + off, pt[3], pt[4] + off, pt[5])
                else:
                    px.line_to(pt[0] + off, pt[1])
            if w > 0.0:
                px.set_line_width(w)
                px.stroke()
            else:
                if close:
                    px.close_path()
                px.fill()

    def p_rect(x, y, w, h, col, a=1.0):
        for off in wrap_offsets([x, x + w]):
            p_src(col, a)
            px.rectangle(x + off, y, w, h)
            px.fill()

    def p_dot(x, y, r, col, a=1.0):
        for off in wrap_offsets([x - r, x + r]):
            p_src(col, a)
            px.arc(x + off, y, r, 0, tau)
            px.fill()

    def jagged_line(pts, scale_j):
        out_pts = [pts[0]]
        for x1, y1 in pts[1:]:
            x0, y0 = out_pts[-1]
            n = max(2, int(hypot(x1 - x0, y1 - y0) / 6.0))
            ph_j = R(0, tau)
            for i in range(1, n):
                f = i / n
                dv = (0.46 * sin(ph_j + i * 0.45) + 0.28 * sin(ph_j * 1.7 + i * 0.92) + R(-0.28, 0.28))
                env = sin(pi * f) ** 0.55
                out_pts.append((x0 + (x1 - x0) * f + scale_j * dv * env * 0.55,
                                y0 + (y1 - y0) * f + scale_j * dv * env))
            out_pts.append((x1, y1))
        return out_pts

    def periodic_ridge(anchors, amp, base_y, seed_off=0.0):
        pts = []
        for idx in range(len(anchors) - 1):
            x0, y0 = anchors[idx]
            x1, y1 = anchors[idx + 1]
            steps = max(2, int((x1 - x0) / 5))
            ph_s = R(0, tau) + seed_off
            for s in range(steps):
                f = s / steps
                xx = x0 + (x1 - x0) * f
                ang = xx * tau / pw
                chatter = (0.48 * sin(ang * 29 + ph_s)
                           + 0.26 * sin(ang * 67 - ph_s * 1.3)
                           + 0.16 * sin(ang * 139 + seed_off)
                           + R(-0.20, 0.20))
                yy = y0 + (y1 - y0) * f + amp * chatter * (sin(pi * f) ** 0.45)
                pts.append((xx, min(base_y - 4, yy)))
        pts.append((pw, pts[0][1]))
        return pts

    def paint_cedar(x, y, h, body_col, snow_col=None, detail=1.0):
        lean = R(-0.055, 0.055) * h
        p_poly([(x - 0.9 - h * 0.015, y), (x + lean, y - h), (x + 0.9 + h * 0.015, y)], body_col)
        step_k = 0.055 if detail > 0.8 else 0.095
        for side in (-1, 1):
            k = 0.06
            while k < 0.95:
                dx = h * side * (0.020 + 0.175 * (k ** 0.80)) * R(0.76, 1.32)
                ax = x + lean * (1.0 - k)
                ay = y - h * (1.0 - k)
                droop = (0.058 + 0.105 * k) * h * R(0.70, 1.26)
                branch = [(ax, ay), (ax + dx * 0.66, ay + droop * 0.78), (ax + dx, ay + droop)]
                n_serr = 6 if detail > 0.8 else 4
                for j in range(n_serr, -1, -1):
                    jf = j / max(1, n_serr)
                    branch.append((ax + dx * jf * 0.92, ay + droop * (R(0.96, 1.28) - 0.22 * (1.0 - jf))))
                p_poly(branch, body_col)
                if snow_col and R(0, 1) < 0.70:
                    cap = [(ax, ay + 0.04 * droop),
                           (ax + dx * 0.64, ay + droop * 0.72),
                           (ax + dx * 0.94, ay + droop * 0.94),
                           (ax + dx * 0.48, ay + droop * 0.80),
                           (ax + dx * 0.16, ay + droop * 0.64)]
                    p_poly(cap, snow_col, a=R(0.40, 0.78))
                k += R(step_k * 0.75, step_k * 1.35)

    # ── BAND 0: Painterly Snow-Carved Alpine Massif (y: 22..468, Yukimi-style organic ravines!) ──
    px.save()
    px.rectangle(0, 18, pw, 450)
    px.clip()
    b0_base = 468

    # Distant misty secondary alpine ridge behind the main peaks
    far_anchors = [
        (0, 232), (260, 152), (540, 224), (870, 124), (1180, 212),
        (1510, 140), (1850, 250), (2180, 114), (2500, 202), (2840, 148),
        (3180, 236), (3510, 134), (3840, 232)
    ]
    crest_back = periodic_ridge(far_anchors, 8.5, b0_base, 1.7)
    p_poly([(0, b0_base)] + crest_back + [(pw, b0_base)],
           p_vgrad(100, b0_base, '7892b5', '4b6487', '2a3d5a', '1b2a42'))
    # Soft backlit moonlit rim on distant ridge
    p_poly(crest_back, 'aec5e3', w=1.6, a=0.38, close=False)

    # Hero alpine massif — varied asymmetric alpine peaks, broad glacial shoulders & craggy arêtes!
    peaks = [
        # (peak_x, peak_y, left_foot_x, left_foot_y, right_foot_x, right_foot_y, spur_dx)
        (410, 78, -40, 276, 860, 294, -56),
        (1190, 126, 740, 294, 1520, 222, 44),
        (1580, 96, 1340, 222, 1980, 302, 62),
        (2380, 74, 1920, 302, 2860, 274, -48),
        (3220, 108, 2780, 274, 3560, 198, 36),
        (3550, 134, 3360, 198, 3960, 276, 52),
    ]
    main_anchors = [
        (0, 266), (170, 212), (300, 144), (410, 78), (520, 148), (645, 224), (835, 292),
        (1015, 218), (1190, 126), (1325, 198), (1440, 182), (1580, 96), (1745, 196), (1955, 298),
        (2140, 206), (2265, 122), (2380, 74), (2495, 132), (2655, 208), (2845, 276),
        (3035, 194), (3220, 108), (3385, 186), (3550, 134), (3705, 216), (3840, 266)
    ]
    crest_main = periodic_ridge(main_anchors, 8.5, b0_base, 4.2)

    px.save()
    px.new_path()
    px.move_to(0, b0_base)
    for xx, yy in crest_main:
        px.line_to(xx, yy)
    px.line_to(pw, b0_base)
    px.close_path()
    # Base alpine massif tone: deep atmospheric blue-indigo shadow rock
    p_src(p_vgrad(72, b0_base, '20314b', '17253b', '121d30', '0f1828'))
    px.fill_preserve()
    px.clip()

    # Paint each asymmetric peak's moonlit left face (curved jagged spur edge, NO vertical saddle seams!)
    for pk_x, pk_y, lf_x, lf_y, rf_x, rf_y, spur_dx in peaks:
        # Organic descending arête spine dividing moonlit snow flank from deep blue shadow flank
        spine = jagged_line([
            (pk_x, pk_y),
            (pk_x + spur_dx * 0.42, pk_y + 95),
            (pk_x + spur_dx * 1.05, pk_y + 215),
            (pk_x + spur_dx * 1.65, b0_base + 14),
        ], 11.0)
        # Left outer edge follows an organic diagonal ridge spur down to the valley floor (never vertical!)
        left_spur = jagged_line([
            (lf_x - 75, b0_base + 14),
            (lf_x + (pk_x - lf_x) * 0.18, lf_y + 58),
            (lf_x + (pk_x - lf_x) * 0.45, lf_y - 12),
            (pk_x, pk_y),
        ], 9.0)
        left_face = left_spur + spine
        p_poly(left_face, p_vgrad(pk_y, b0_base,
                                  (0.00, 'dce9f8', 0.90),
                                  (0.26, 'b1c9e6', 0.78),
                                  (0.58, '4f6b8f', 0.48),
                                  (1.00, '18263b', 0.06)))

        # Crisp dark crag shadow immediately east of the summit arête (adds sharp sculptural 3D relief!)
        east_shadow = spine + [
            (pk_x + spur_dx * 1.65 + 145, b0_base + 14),
            (pk_x + (rf_x - pk_x) * 0.55, pk_y + 135),
            (pk_x, pk_y),
        ]
        p_poly(east_shadow, p_vgrad(pk_y, b0_base,
                                    (0.00, '101a2c', 0.82),
                                    (0.55, '132035', 0.62),
                                    (1.00, '111c2e', 0.15)))

        # Secondary diagonal buttress ribs & fine snow couloirs fanning organically out from each massif!
        for _ in range(72):
            side = -1.0 if R(0, 1) < 0.58 else 1.0
            frac = R(0.0, 0.85)
            span_side = (rf_x - pk_x) if side > 0 else (pk_x - lf_x)
            sx = pk_x + side * frac * span_side * 0.78 + R(-18, 18)
            sy = pk_y + frac * 170 + R(-6, 20)
            if sy > 360:
                continue
            dx_run = side * R(55, 195) + R(-32, 32)
            end_x = sx + dx_run
            end_y = b0_base + 16
            rib_path = jagged_line([
                (sx, sy),
                (sx + dx_run * 0.36 + R(-9, 9), sy + (end_y - sy) * 0.36),
                (sx + dx_run * 0.72 + R(-11, 11), sy + (end_y - sy) * 0.72),
                (end_x, end_y),
            ], 6.0)
            w_bot = R(8, 34)
            poly_rib = rib_path + [(end_x - side * w_bot, end_y),
                                   (sx + dx_run * 0.40 - side * w_bot * 0.40, sy + (end_y - sy) * 0.44)]
            if side < 0:
                if R(0, 1) < 0.54:
                    g_col = p_vgrad(sy, b0_base, (0.0, C(['21344f', '2e4566', '1a2940']), R(0.24, 0.48)),
                                    (0.82, '162439', 0.04))
                else:
                    g_col = p_vgrad(sy, b0_base, (0.0, C(['e8f2fc', 'cddff4']), R(0.24, 0.52)),
                                    (0.72, '587499', 0.03))
            else:
                if R(0, 1) < 0.46:
                    g_col = p_vgrad(sy, b0_base, (0.0, C(['7d99bd', '9ab5d6']), R(0.16, 0.34)),
                                    (0.65, '1f304a', 0.03))
                else:
                    g_col = p_vgrad(sy, b0_base, (0.0, C(['0d1626', '131f33']), R(0.22, 0.44)),
                                    (0.82, '101a2c', 0.06))
            p_poly(poly_rib, g_col)

    # Smooth valley mist wash along the lower 45% of Band 0 so peaks melt effortlessly into valley fog!
    p_rect(0, 268, pw, b0_base - 268,
           p_vgrad(268, b0_base, (0.0, '243652', 0.0), (0.52, '243652', 0.38), (1.0, '1b2b42', 0.80)))
    # Delicate silver-snow summit ridge highlight
    p_poly(crest_main, 'e8f1fc', w=1.7, a=0.56, close=False)
    px.restore()
    px.restore()

    # ── BAND 1: Mid Foothills, 8-Arch Stone Viaduct & Two Alpine Chalet Villages (y: 500..946) ──
    px.save()
    px.rectangle(0, 496, pw, 450)
    px.clip()
    b1_base = 946

    hill_back = periodic_ridge([
        (0, 684), (340, 618), (690, 676), (1020, 748), (1340, 762),
        (1660, 668), (2040, 604), (2420, 682), (2790, 636), (3160, 706),
        (3510, 642), (3840, 684)
    ], 8.0, b1_base, 8.5)
    p_poly([(0, b1_base)] + hill_back + [(pw, b1_base)],
           p_vgrad(595, b1_base, '283d56', '1d2e44', '142133'))
    for _ in range(920):
        hx, hy = C(hill_back)
        if 990 < hx < 1430:
            continue
        paint_cedar(hx + R(-14, 14), hy + R(4, 58), R(16, 44),
                    C(['1d3044', '23384f', '172738']), '8fa9c4', detail=0.6)

    # Grand 8-Arch Stone Masonry Railway Viaduct spanning the gorge (x: 950..1470, deck y = 716)
    vx0, vx1, deck_y = 950, 1470, 716
    p_rect(vx0 - 24, deck_y, (vx1 - vx0) + 48, 13, '2a3648')
    p_rect(vx0 - 24, deck_y, (vx1 - vx0) + 48, 2.4, '9db4cf', a=0.75)
    p_rect(vx0 - 24, deck_y + 11, (vx1 - vx0) + 48, 2.2, '141c28')
    n_arches = 8
    arch_span = (vx1 - vx0) / n_arches
    for ai in range(n_arches):
        ax0 = vx0 + ai * arch_span
        ax_mid = ax0 + arch_span * 0.5
        pier_w = 13.0
        p_poly([
            (ax0 - pier_w * 0.5, deck_y + 12),
            (ax0 + pier_w * 0.5, deck_y + 12),
            (ax0 + pier_w * 0.88, b1_base),
            (ax0 - pier_w * 0.88, b1_base),
        ], p_vgrad(deck_y, b1_base, '344359', '212d3f', '141d2b'))
        p_rect(ax0 - pier_w * 0.5, deck_y + 12, 2.4, b1_base - deck_y, '829ab8', a=0.45)
        arch_r = (arch_span - pier_w) * 0.5
        px.save()
        p_src('253246')
        px.new_path()
        px.move_to(ax0 + pier_w * 0.45, deck_y + 12)
        px.line_to(ax0 + arch_span - pier_w * 0.45, deck_y + 12)
        px.line_to(ax0 + arch_span - pier_w * 0.45, deck_y + 18 + arch_r)
        px.arc_negative(ax_mid, deck_y + 18 + arch_r, arch_r, 0, pi)
        px.close_path()
        px.fill()
        p_src('869ebd', 0.48)
        px.arc(ax_mid, deck_y + 18 + arch_r, arch_r + 1.5, pi, tau)
        px.set_line_width(1.8)
        px.stroke()
        px.restore()
        lx = ax0
        p_rect(lx - 1.0, deck_y - 11, 2.0, 11, '18202c')
        p_glow(lx, deck_y - 12, 12.0, 'ff9e3d', 0.55)
        p_dot(lx, deck_y - 12, 2.2, 'ffe8ad', a=0.96)
    p_poly([
        (vx1 - 6.5, deck_y + 12), (vx1 + 8.5, deck_y + 12),
        (vx1 + 13.0, b1_base), (vx1 - 11.0, b1_base)
    ], '243044')

    # Foreground mid-valley rolling spruce hills flanking the gorge & cradling two alpine villages
    hill_front = periodic_ridge([
        (0, 774), (280, 738), (580, 792), (910, 728), (1120, 886),
        (1310, 888), (1530, 734), (1880, 786), (2260, 724), (2640, 796),
        (3040, 744), (3440, 794), (3840, 774)
    ], 7.5, b1_base, 12.1)
    p_poly([(0, b1_base)] + hill_front + [(pw, b1_base)],
           p_vgrad(720, b1_base, '1a2b3e', '142233', '0e1825'))

    for _ in range(1380):
        hx, hy = C(hill_front)
        yy = hy + R(4, max(12, b1_base - hy - 14))
        paint_cedar(hx + R(-18, 18), yy, R(22, 64),
                    C(['132233', '182a3e', '0f1c2b']), C(['8ca6c2', 'abc2da']), detail=0.8)

    def paint_chalet(cx, cy, w, h, roof_over=9, stories=2, is_church=False):
        if is_church:
            tw = w * 0.48
            p_rect(cx - w * 0.5, cy - h * 0.58, w, h * 0.58, '1a2434')
            p_poly([(cx - w * 0.58, cy - h * 0.58), (cx, cy - h * 0.88), (cx + w * 0.58, cy - h * 0.58)], '131c2a')
            p_poly([(cx - w * 0.58, cy - h * 0.59), (cx, cy - h * 0.90), (cx + w * 0.58, cy - h * 0.59)],
                   'c8daf0', w=2.8, a=0.82, close=False)
            bx = cx + w * 0.18
            p_rect(bx - tw * 0.5, cy - h * 1.32, tw, h * 1.32, '1e2a3c')
            p_poly([(bx - tw * 0.62, cy - h * 1.32), (bx, cy - h * 2.25), (bx + tw * 0.62, cy - h * 1.32)], '101826')
            p_poly([(bx - tw * 0.60, cy - h * 1.32), (bx, cy - h * 2.25)], 'bfd3ec', w=2.0, a=0.72, close=False)
            p_rect(bx - 0.7, cy - h * 2.42, 1.4, h * 0.20, '8fa5c2')
            p_glow(bx, cy - h * 1.14, 18.0, 'ff9b38', 0.52)
            p_rect(bx - 3.2, cy - h * 1.20, 6.4, 11.0, 'ffe49c')
            for wx_off in (-w * 0.26, -w * 0.06):
                p_glow(cx + wx_off, cy - h * 0.30, 14.0, 'ff9633', 0.44)
                p_rect(cx + wx_off - 2.6, cy - h * 0.38, 5.2, 13.0, 'ffcf70')
            return

        p_rect(cx - w * 0.5, cy - h, w, h, C(['1b2332', '222938', '17202e']))
        p_glow(cx, cy - h * 0.45, w * 0.95, 'ff9230', 0.28)
        ch_x = cx + R(-w * 0.28, w * 0.28)
        p_rect(ch_x - 2.5, cy - h - h * 0.56, 5.0, h * 0.36, '242e3f')
        p_rect(ch_x - 3.0, cy - h - h * 0.58, 6.0, 2.4, 'd2e2f5', a=0.8)
        peak_y = cy - h - h * 0.52
        eave_y = cy - h + 3.0
        p_poly([(cx - w * 0.5 - roof_over, eave_y), (cx, peak_y), (cx + w * 0.5 + roof_over, eave_y)], '111927')
        p_poly([
            (cx - w * 0.5 - roof_over, eave_y - 1.5),
            (cx, peak_y - 2.2),
            (cx + w * 0.5 + roof_over, eave_y - 1.5),
            (cx + w * 0.5 + roof_over - 3, eave_y + 2.0),
            (cx, peak_y + 3.2),
            (cx - w * 0.5 - roof_over + 3, eave_y + 2.0),
        ], C(['cfe0f5', 'bcd1ea']), a=0.86)
        cols = max(2, int(w / 13))
        for sy in range(stories):
            wy = cy - h + 7 + sy * (h * 0.44)
            for wx_i in range(cols):
                if R(0, 1) < 0.80:
                    wx = cx - w * 0.36 + wx_i * (w * 0.72 / max(1, cols - 1))
                    tone = C(['ffe39e', 'ffc86b', 'ffad47'])
                    p_glow(wx, wy + 3, 12.0, 'ff9430', 0.42)
                    p_rect(wx - 2.8, wy, 5.6, 6.6, tone)
                    p_rect(wx - 0.45, wy, 0.9, 6.6, '261914')
                    p_rect(wx - 2.8, wy + 3.0, 5.6, 0.8, '261914')

    for v_center, v_span, church_dx in [(620, 210, -35), (2700, 240, 48)]:
        paint_chalet(v_center + church_dx, 876, 44, 42, is_church=True)
        xs_chalet = sorted([v_center + R(-v_span, v_span) for _ in range(15)])
        for idx_c, chx in enumerate(xs_chalet):
            dist_n = abs(chx - v_center) / v_span
            chy = 886 + R(-24, 38) + dist_n * 14
            cw = R(24, 42)
            ch_h = R(18, 30)
            paint_chalet(chx, min(b1_base - 4, chy), cw, ch_h, stories=2 if ch_h > 22 else 1)
            if idx_c % 2 == 0:
                lx = chx + cw * 0.65
                ly = min(b1_base - 3, chy + 2)
                p_rect(lx - 0.8, ly - 14, 1.6, 14, '141b26')
                p_glow(lx, ly - 14, 15.0, 'ff9636', 0.50)
                p_dot(lx, ly - 14, 2.3, 'ffe9ad', a=0.96)
        for _ in range(28):
            tx = v_center + R(-v_span * 1.15, v_span * 1.15)
            paint_cedar(tx, R(892, b1_base - 2), R(24, 54), '0e1a28', '9ab3cf', detail=0.8)

    px.restore()

    # ── BAND 2: Near Trackside Pine & Birch Forest Silhouette (y: 976..1418) ──
    px.save()
    px.rectangle(0, 974, pw, 446)
    px.clip()
    b2_base = 1418
    bank_crest = periodic_ridge([
        (0, 1346), (480, 1324), (960, 1354), (1440, 1318),
        (1920, 1352), (2400, 1322), (2880, 1356), (3360, 1326), (3840, 1346)
    ], 6.5, b2_base, 21.3)
    p_poly([(0, b2_base)] + bank_crest + [(pw, b2_base)],
           p_vgrad(1310, b2_base, '101b29', '09101a'))

    for i in range(440):
        tx = (i / 440.0) * pw + R(-7, 7)
        vista = 0.5 + 0.5 * sin(tx * tau / pw * 3.0 + 0.8) * cos(tx * tau / pw * 2.0 - 0.4)
        max_h = 92 + 220 * (vista ** 1.35)
        th = R(56, max_h)
        ty = 1358 + R(-16, 46)
        col_tree = C(['0b1420', '0f1b2a', '132234', '08101a'])
        frost_col = C(['6c86a6', '829dbd']) if R(0, 1) < 0.55 else None
        paint_cedar(tx, min(b2_base + 14, ty), th, col_tree, frost_col, detail=1.0)
    px.restore()

    surf.flush()
    return Image.frombytes('RGBa', (pw * scale, ph * scale), bytes(surf.get_data()),
                           'raw', 'BGRa').resize((pw, ph), Image.Resampling.LANCZOS).convert('RGBA')


# ── Interior Luxury Wagon-Lits Sleeper Compartment (1920 x 1080) ──────────────

def compartment_architecture():
    # Deep night sky backing behind window apertures; mask=255 marks exterior glass!
    mat(10, 48, 255)
    rect(0, 0, 1920, 1080, '0d1628')

    # Solid mahogany & Circassian walnut compartment walls surrounding the window (mask=0)
    mat(84, 142, 0)
    wall_grad = v(0, 756, '281515', '4b261e', '5c2f22', '3d1f1a', '241314')
    rect(0, 0, 1920, 72, wall_grad)
    rect(0, 68, 184, 688, h(0, 186, '180e12', '381d19', '582e21', '2b1716'))
    rect(1362, 68, 560, 688, h(1362, 1920, '2c1716', '5b2f22', '4e271d', '381c18', '1c1013'))
    rect(176, 704, 1196, 52, v(704, 756, '331c19', '542b20', '2a1615'))
    mat()

    for px_x in list(range(12, 180, 42)) + list(range(1376, 1920, 46)):
        rect(px_x, 0, 2.2, 752, '140b0e', 0.72)
        rect(px_x + 2.5, 0, 1.0, 752, '9e633c', 0.28)
    wood(0, 0, 1920, 72, 260, 'c98850')
    wood(0, 72, 184, 680, 420, 'c98850')
    wood(1362, 72, 558, 680, 1250, 'c98850')

    for fy in (54, 738):
        mat(88, 46, 0)
        rect(0, fy, 180, 3.0, brass(0, 180))
        rect(1366, fy, 554, 3.0, brass(1366, 554))
        mat()
        rect(1366, fy + 3.2, 554, 1.2, '120a0d', 0.8)

    # Recessed Molded Mahogany & Brass Observation Window Frame (x: 174..1370, y: 64..718)
    for pad, z_val, col_top, col_bot in [
        (16, 98, '7c4730', '241314'),
        (9, 104, '3b2019', '693b29'),
        (3, 108, '1a0f12', '46261c'),
    ]:
        mat(z_val, 126, 0)
        rect(184 - pad, 76 - pad, 1172 + pad * 2, 632 + pad * 2,
             v(76 - pad, 708 + pad, col_top, '4f2a1f', col_bot), r=18 + pad * 0.6, line=7)
    mat()

    # Re-punch crisp clean window glass aperture inside (192..1348, 82..698) with mask=255!
    mat(10, 42, 255)
    rect(192, 82, 1156, 616, '0d1628', r=12)
    mat()

    mat(110, 40, 0)
    rect(190, 80, 1160, 620, brass(190, 1160), r=13, line=3.6)
    mat()

    # Horizontal Mahogany & Brass Clerestory Transom Bar (y: 150..180)
    mat(112, 118, 0, v(150, 180, '8048e8', '8080ff', '80b8d8'))
    rect(184, 150, 1172, 30, v(150, 180, '875239', '4e2a1f', '241415', '5f3526'))
    mat()
    wood(186, 151, 1168, 28, 220, 'd9985d')
    mat(114, 42, 0)
    rect(188, 163, 1164, 3.2, brass(188, 1164))
    mat()
    rect(188, 150, 1164, 1.4, 'c78b59', 0.65)
    rect(188, 179, 1164, 2.2, '0d090d', 0.85)

    for mx in (574, 966):
        mat(111, 120, 0, cylinder(mx - 9, 18))
        rect(mx - 9, 80, 18, 72, h(mx - 9, mx + 9, '1c1012', '74442f', '3d211a', '180e11'))
        mat()
        mat(115, 42, 0)
        rect(mx - 5, 132, 10, 16, brass(mx - 5, 10), r=3)
        mat()
        screw(mx, 140, 2.6)

    for cx_b, cy_b in [(176, 68), (1364, 68), (176, 714), (1364, 714)]:
        mat(114, 44, 0)
        dot(cx_b, cy_b, 9, brass(cx_b - 9, 18))
        mat()
        screw(cx_b, cy_b, 4.2)

    # Projecting Bullnose Mahogany Window Sill (y: 702..750) + Brass Sill Lift Handle
    mat(126, 108, 0, v(702, 750, '8038ec', '8080ff', '80c4d0'))
    shape([(164, 702), (1380, 702), (1396, 748), (150, 748)],
          v(702, 748, '8f583e', '5c3124', '311917', '1c0f11'))
    mat()
    wood(156, 704, 1236, 42, 260, 'e0a268')
    rect(164, 703, 1216, 1.8, 'e6b07c', 0.68)
    mat(132, 38, 0, cylinder(736, 72))
    for hx_p in (742, 802):
        rect(hx_p - 6, 697, 12, 12, brass(hx_p - 6, 12), r=3)
    rect(738, 693, 68, 7, brass(738, 68), r=3.5)
    mat()


def overhead_luggage_rack():
    halo(1665, 96, 275, 48, '0d0709', 0.86)

    mat(144, 148, 0, v(0, 86, '8068f6', '8080ff', '80c8c8'))
    rect(1492, -16, 392, 100, v(0, 86, '7d4222', '96512b', '64331a', '3b1d11'), r=14)
    mat()
    wood(1498, -8, 380, 88, 320, 'c97c46')
    rect(1502, 72, 372, 1.4, 'e3a86b', 0.55)
    for lx in (1492, 1852):
        mat(147, 132, 0)
        rect(lx, 52, 32, 32, '472212', r=8)
        mat()
        dot(lx + 16, 68, 3.2, brass(lx + 12, 8))
    for sx in (1568, 1792):
        mat(150, 128, 0, cylinder(sx - 11, 22))
        rect(sx - 11, -16, 22, 102, h(sx - 11, sx + 11, '26120b', '572b17', '381a0e'))
        mat(153, 40, 0)
        rect(sx - 14, 34, 28, 22, brass(sx - 14, 28), r=4, line=3.6)
        rect(sx - 2, 36, 4, 18, brass(sx - 2, 4))
        mat()
    save(1684, 38, -0.09)
    mat(148, 172, 0)
    rect(-48, -22, 96, 44, 'ead8b5', r=4)
    mat()
    rect(-44, -18, 88, 36, 'bf3b24', r=2, line=2.0)
    rect(-44, -18, 88, 11, 'bf3b24')
    text(0, -12, 'A L P I N E', 7.5, 'f7ebd2', 'DejaVu Sans', bold=True)
    text(0, 3, 'E X P R E S S', 8.5, '241b19', 'DejaVu Serif', bold=True)
    text(0, 13, 'Z Ü R I C H  •  M I L A N O', 5.2, '6b3022', 'DejaVu Sans')
    restore()

    for bx in (1438, 1874):
        mat(152, 42, 0, cylinder(bx - 12, 24))
        rect(bx - 12, 82, 24, 58, brass(bx - 12, 24), r=6)
        mat()
        screw(bx, 96, 3.2)
        screw(bx, 128, 3.2)
        scroll = [(bx, 128), (bx - 6, 106, bx + 14, 96, bx, 84)]
        mat(158, 38, 0)
        stroke(scroll, '381e14', 10)
        stroke(scroll, 'd49648', 5.5)
        stroke(scroll, 'ffe699', 1.8)
        mat()

    for k in range(4):
        ry = 104 - k * 6
        mat(154 + k * 2, 44, 0)
        rect(1422 + k * 4, ry, 488 - k * 8, 2.8, v(ry, ry + 3, 'ffe08c', '8c5222', '2b1712'))
    mat(164, 34, 0, v(78, 92, '8038ec', '8080ff', '80d0b8'))
    rect(1408, 78, 512, 13, v(78, 91, 'fff0a6', 'd49244', '6b3919', 'c9863c', '2e1812'), r=6.5)
    mat()
    mat(166, 34, 0)
    dot(1408, 84.5, 10.5, radial(1404, 81, 13, 'fff4b8', 'cf8a3c', '4a2514'))
    mat()


def right_marquetry_and_chronometer():
    # Recessed Burl-Walnut & Satinwood Art-Deco Marquetry Panel (x: 1418..1854, y: 164..632)
    px0, py0, pw_m, ph_m = 1418, 164, 436, 468
    cx_p = px0 + pw_m * 0.5  # 1636
    mat(92, 124, 0)
    rect(px0 - 6, py0 - 6, pw_m + 12, ph_m + 12, '180d10', r=12)
    rect(px0, py0, pw_m, ph_m, radial(cx_p, 376, 300, '6e3924', '4d261b', '301815'), r=10)
    mat()
    wood(px0 + 6, py0 + 6, pw_m - 12, ph_m - 12, 760, 'd69154')

    for off, lw, al in [(14, 2.2, 0.82), (22, 1.1, 0.62)]:
        rect(px0 + off, py0 + off, pw_m - off * 2, ph_m - off * 2, 'd99b4e', al, r=4, line=lw)
    for cx_c, cy_c, sx, sy in [
        (px0 + 14, py0 + 14, 1, 1), (px0 + pw_m - 14, py0 + 14, -1, 1),
        (px0 + 14, py0 + ph_m - 14, 1, -1), (px0 + pw_m - 14, py0 + ph_m - 14, -1, -1)
    ]:
        rect(cx_c, cy_c, sx * 18, sy * 18, 'e6ad60', 0.78, line=1.6)

    # Engraved Brushed-Brass Compartment Plaque ("VOITURE N° 4 • COMPARTIMENT B") — dark inlaid enamel lettering!
    qx, qy, qw, qh = cx_p, 566, 276, 56
    halo(qx + 4, qy + 8, qw * 0.56, qh * 0.7, '0f080b', 0.85)
    mat(116, 46, 0)
    rect(qx - qw / 2, qy - qh / 2, qw, qh,
         v(qy - qh / 2, qy + qh / 2, 'e8b566', 'c7883c', 'a86d2a', 'd99e4e', '75461b'), r=7)
    rect(qx - qw / 2 + 5, qy - qh / 2 + 5, qw - 10, qh - 10, '381e13', r=4, line=1.8)
    mat()
    for sx in (-qw / 2 + 13, qw / 2 - 13):
        for sy in (-qh / 2 + 12, qh / 2 - 12):
            screw(qx + sx, qy + sy, 3.0)
    # Crisp dark oxidized-bronze engraved serif letters with subtle lower highlight bevel
    text(qx + 0.6, qy - 6.8, 'V O I T U R E   N °  4', 11.5, 'ffeaad', 'DejaVu Serif', bold=True)
    text(qx, qy - 7.5, 'V O I T U R E   N °  4', 11.5, '1f110c', 'DejaVu Serif', bold=True)
    text(qx + 0.4, qy + 11.6, 'C O M P A R T I M E N T    B', 7.6, 'ffe09c', 'DejaVu Sans', bold=True)
    text(qx, qy + 11.0, 'C O M P A R T I M E N T    B', 7.6, '24130d', 'DejaVu Sans', bold=True)

    # ── Master Brass Railway Bulkhead Chronometer (center 1636, 354, outer R = 132) ──
    cx, cy = cx_p, 354
    halo(cx + 10, cy + 16, 156, 156, '0d070a', 0.92)

    for k in range(4):
        ang = pi * 0.25 + k * pi * 0.5
        lx, ly = cx + 128 * cos(ang), cy + 128 * sin(ang)
        mat(124, 42, 0)
        dot(lx, ly, 15, brass(lx - 15, 30))
        mat()
        screw(lx, ly, 5.2)

    for r_step, col_step, z_step, rough_step in [
        (132, '1a1012', 118, 90),
        (129, brass(cx - 129, 258), 128, 36),
        (121, '3b2016', 132, 65),
        (117, radial(cx - 34, cy - 36, 170, 'fff0a8', 'cf8e42', '6e3d1c', 'b87835'), 136, 34),
        (108, '261512', 130, 80),
        (105, radial(cx - 24, cy - 26, 138, 'fbf0d4', 'ead4ab', 'bfa074'), 126, 88),
    ]:
        nrm_col = radial(cx - 36, cy - 36, r_step * 1.35, '5858f8', '8080ff', 'a8a8e8') if r_step >= 115 else '8080ff'
        mat(z_step, rough_step, 0, nrm_col)
        dot(cx, cy, r_step, col_step)
    mat()

    dot(cx, cy, 98, '38241d', 0.78, 1.4)
    dot(cx, cy, 91, '38241d', 0.52, 0.9)
    for j in range(60):
        save(cx, cy, j * tau / 60.0)
        major = (j % 5 == 0)
        rect(-1.5 if major else -0.65, -97.5, 3.0 if major else 1.3, 8.0 if major else 5.2, '2b1a16')
        restore()

    # Classic Horological Dial: omit numeral "6" cleanly so the 6-o'clock small-seconds sub-dial breathes!
    for j in range(1, 13):
        if j == 6:
            continue
        ang = j * tau / 12.0
        nx = cx + sin(ang) * 74.5
        ny = cy - cos(ang) * 74.5
        text(nx, ny, str(j), 19.5, '2b1915', 'DejaVu Serif', bold=True)

    text(cx, cy - 34, 'W A G O N S  •  L I T S', 7.4, '593726', 'DejaVu Serif', bold=True)
    text(cx, cy - 23, 'C H R O N O M È T R E', 6.0, '784e36', 'DejaVu Sans')

    # Recessed 6-o'clock Small-Seconds Sub-Dial at (1636, 404, r = 24.5)
    sy_sub = cy + 50
    dot(cx, sy_sub, 24.5, radial(cx + 4, sy_sub + 4, 28, 'f5e7c6', 'dcc296', 'a6865c'))
    dot(cx, sy_sub, 24.5, '5c3d2a', 0.65, 1.1)
    for j in range(12):
        save(cx, sy_sub, j * tau / 12.0)
        rect(-0.55, -23.5, 1.1, 3.8 if j % 3 == 0 else 2.2, '3b241c')
        restore()
    text(cx, sy_sub - 14.5, '60', 5.2, '4f3224', 'DejaVu Sans', bold=True)

    stroke([(cx - 84, cy - 26), (cx - 68, cy - 74, cx - 18, cy - 92, cx + 26, cy - 78)],
           'fff9e6', 3.2, 0.46)


def left_velvet_drapery():
    halo(135, 42, 185, 22, '0c0609', 0.85)
    mat(148, 36, 0, v(20, 34, '8038ec', '8080ff', '80d0b8'))
    rect(-6, 21, 294, 12, v(21, 33, 'fff0a6', 'cb873b', '5e3116', '291510'), r=5)
    mat(152, 34, 0)
    dot(290, 27, 11, radial(286, 23, 14, 'fff3b5', 'cf8a3c', '452212'))
    mat()

    halo(200, 395, 62, 345, '090509', 0.88)

    # 6 lush crimson-velvet folds tucked slightly left so the braided cord & hanging gold tassel sit cleanly beside the lamp!
    folds = [
        (-18, 34, '2b0d14', '571822', '1a080d', 150),
        (18, 44, '3b1119', '78202c', '210910', 155),
        (58, 48, '47141d', '912734', '290b12', 160),
        (100, 48, '521620', 'a82e3b', '2e0d14', 164),
        (140, 46, '5c1923', 'bd3742', '330e15', 168),
        (178, 50, '691d27', 'd44649', '381017', 172),
    ]
    for fx, fw, c_dark, c_lit, c_deep, z_f in folds:
        x_top = fx
        x_waist = fx * 0.76 + 4
        x_bot = fx * 0.88 + 12
        w_top = fw
        w_waist = fw * 0.74
        w_bot = fw * 0.90
        pleat = [
            (x_top, 30),
            (x_top + w_top, 30),
            (x_top + w_top + 5, 210, x_waist + w_waist - 7, 360, x_waist + w_waist, 468),
            (x_waist + w_waist + 5, 565, x_bot + w_bot + 8, 665, x_bot + w_bot, 750),
            (x_bot, 750),
            (x_bot + 5, 665, x_waist - 4, 565, x_waist, 468),
            (x_waist - 5, 360, x_top + 4, 210, x_top, 30),
        ]
        mat(z_f, 152, 0, cylinder(x_waist, w_waist))
        shape(pleat, h(x_top, x_top + w_top + 10, c_deep, c_dark, c_lit, c_dark, c_deep))
        mat()
        crest_line = [
            (x_top + w_top * 0.56, 34),
            (x_top + w_top * 0.58, 210, x_waist + w_waist * 0.52, 360, x_waist + w_waist * 0.55, 468),
            (x_waist + w_waist * 0.58, 565, x_bot + w_bot * 0.60, 665, x_bot + w_bot * 0.56, 746),
        ]
        stroke(crest_line, 'ff9e7d', 2.2, 0.14)

    stroke([(224, 32), (229, 210, 178, 360, 184, 468), (189, 565, 206, 665, 200, 748)],
           'e3a454', 2.8, 0.72)

    for rx in (16, 56, 98, 140, 180, 218):
        mat(175, 36, 0)
        oval(rx, 28, 7, 11, brass(rx - 7, 14), line=3.2)
        mat()

    # Braided Antique-Gold Rope Tieback & Hanging Silk Tassel cleanly visible at x = 180!
    mat(178, 86, 0)
    tie = [(-6, 458), (58, 476, 134, 480, 188, 466)]
    stroke(tie, '2e1710', 15)
    stroke(tie, 'b87830', 10.5)
    stroke(tie, 'ffd980', 4.0)
    mat()
    for tx_b in range(0, 184, 12):
        ty_b = 467 + 7 * sin(tx_b / 186.0 * pi)
        stroke([(tx_b, ty_b - 5), (tx_b + 7, ty_b + 5)], '452314', 2.0, 0.75)
    tx0, ty0 = 182, 474
    mat(180, 92, 0, cylinder(tx0 - 13, 26))
    dot(tx0, ty0 + 8, 8.5, brass(tx0 - 9, 18))
    shape([(tx0 - 8.5, ty0 + 14), (tx0 + 8.5, ty0 + 14), (tx0 + 15, ty0 + 68), (tx0 - 15, ty0 + 68)],
          h(tx0 - 15, tx0 + 15, '4a2613', 'c78638', 'ffe08a', '9e6324', '381c10'))
    mat()
    for fi in range(-11, 12, 3):
        stroke([(tx0 + fi * 0.7, ty0 + 20), (tx0 + fi * 1.15, ty0 + 68)], '3b1d0f', 1.1, 0.65)


def mahogany_table():
    mat(164, 96, 0, '8022b4')
    rect(0, 748, 1920, 332,
         v(748, 1080, '3b1d1d', '5e2e24', '6e3828', '4e2522', '261419'))
    mat()

    halo(420, 865, 760, 240, 'ff9c45', 0.68)
    halo(880, 790, 540, 125, '9cb0cc', 0.20)

    rect(0, 770, 1920, 2.2, 'e8b678', 0.44)
    rect(0, 773, 1920, 1.4, '1a0e12', 0.75)
    for py_seam in (836, 942):
        rect(0, py_seam, 1920, 2.2, '1a0e12', 0.68)
        rect(0, py_seam + 2.4, 1920, 1.0, 'f7cf94', 0.30)

    wood(0, 750, 1920, 330, 2400, 'eba96c')

    for rx, rw, col_r, al_r in [
        (398, 110, 'ffd084', 0.20),
        (764, 75, 'ffe3b8', 0.12),
        (1396, 52, 'cfe0f7', 0.14),
    ]:
        halo(rx, 835, rw, 150, col_r, al_r)


def art_deco_table_lamp():
    # Positioned cleanly at x = 398 so the left curtain tieback & gold tassel sit completely unobstructed beside it!
    x = 398
    halo(x + 22, 888, 245, 46, '14090e', 0.94)
    halo(x - 32, 898, 200, 18, 'ffba4d', 0.42)

    for w, y, b in [
        (146, 878, 23), (142, 871, 22), (128, 864, 20),
        (108, 856, 17), (84, 845, 15), (52, 833, 12)
    ]:
        mat(210, 38, 0, cylinder(x - w, 2 * w))
        oval(x, y, w, b, brass(x - w, 2 * w))
        oval(x, y - 2.5, w, b, v(y - b, y + b, 'ffd270', '96481c', '45201d', 'cf883a', '2e1816'))
        mat()
        oval(x, y - 4, w - 3, b - 1, 'ffd678', 0.52, 1.4)

    for w, y, b in [
        (22, 446, 386), (37, 756, 62), (49, 808, 24),
        (32, 502, 46), (28, 560, 18), (30, 718, 15), (39, 774, 11)
    ]:
        mat(208, 36, 0, cylinder(x - w, 2 * w))
        rect(x - w, y, 2 * w, b, brass(x - w, 2 * w), r=min(10, b / 2))
        mat()
        rect(x - w * 0.90, y + 2.5, w * 1.80, 1.4, 'ffea9c', 0.75)
        rect(x - w * 0.90, y + b - 4, w * 1.80, 2.8, '240e11', 0.60)
    for fx in range(-14, 17, 6):
        rect(x + fx - 1, 582, 2.0, 132, '2e1713', 0.48)
        rect(x + fx + 1, 582, 1.0, 132, 'ffe394', 0.36)

    # Symmetrical twin curved brass lyre arms (span: x-180 .. x+180 => 218..578)
    lyre = [
        (x - 180, 386),
        (x - 180, 486, x - 86, 510, x, 510),
        (x + 86, 510, x + 180, 486, x + 180, 386),
    ]
    mat(207, 42, 0)
    for lw, col_l in [(17, '361813'), (12.5, 'ad5b24'), (5.8, 'f5b35c'), (2.0, 'fff0a6')]:
        stroke(lyre, col_l, lw)
    for xx in (x - 180, x + 180):
        mat(212, 38, 0, cylinder(xx - 17, 34))
        rect(xx - 17, 366, 34, 40, brass(xx - 17, 34), r=8)
        mat()
        screw(xx, 386, 9.0)

    mat(216, 36, 0, cylinder(x - 44, 88))
    oval(x, 296, 46, 11.5, brass(x - 46, 92))
    rect(x - 11.5, 268, 23, 24, brass(x - 11.5, 23), r=6)
    dot(x, 264, 9.5, radial(x - 3, 261, 12.5, 'fff5ba', 'd49040', '4a2414'))
    mat()

    # Hand-blown ribbed honey-amber & warm opaline cased-glass dome (x: 228..568, y: 294..444)
    dome = [
        (x - 170, 434),
        (x - 169, 356, x - 140, 302, x - 74, 295),
        (x - 24, 290, x + 24, 290, x + 74, 295),
        (x + 140, 302, x + 169, 356, x + 170, 434),
        (x + 102, 460, x - 102, 460, x - 170, 434),
    ]
    mat(222, 30, 0, v(290, 456, '8022aa', '806cf8', '8094fa', '80d6b8'))
    shape(dome, v(290, 452, 'c9732c', 'e8963e', 'f7bc63', 'ffd98c', 'e09238'))
    mat()

    save()
    path(dome)
    clip()
    rect(x - 174, 288, 348, 178, h(
        x - 170, x + 170,
        (0.00, '38160c', 0.86),
        (0.16, 'b85b1e', 0.36),
        (0.42, 'fff0b8', 0.34),
        (0.68, 'd97b29', 0.24),
        (0.88, '4f2212', 0.62),
        (1.00, '262838', 0.84),
    ))
    for rib_i in range(-4, 5):
        rx_bot = x + rib_i * 37
        rx_top = x + rib_i * 10
        rib_curve = [(rx_top, 294), (rx_top + rib_i * 5, 336, rx_bot - rib_i * 3, 386, rx_bot, 444)]
        stroke(rib_curve, 'fff6cf', 2.2, 0.34)
        stroke([(rx_top + 2.4, 294), (rx_top + rib_i * 5 + 2.4, 336, rx_bot - rib_i * 3 + 2.4, 386, rx_bot + 2.4, 444)],
               '5e2610', 1.7, 0.36)
    for dx_g, wg in [(-132, 17), (-108, 6.5), (108, 19), (134, 7.5)]:
        xx_g = x + dx_g
        shape([
            (xx_g, 316), (xx_g + wg, 316),
            (xx_g + wg - 13, 345, xx_g + wg - 15, 374, xx_g + wg - 15, 391),
            (xx_g - 15, 391),
            (xx_g - 14, 366, xx_g - 8, 334, xx_g, 316),
        ], v(316, 391, (0, 'fffce6', 0.50), (1, 'ffd996', 0.02)))
    restore()

    mat(224, 38, 0)
    oval(x, 435, 171, 23, brass(x - 171, 342), line=4.5)
    oval(x, 436, 167, 20, v(416, 456, 'e3a146', 'fff9c4', 'ffc857'))
    mat()
    oval(x, 435, 168, 21, 'fff38a', 0.86, 2.2)


def teacup_and_saucer():
    # Fine Bone-China Wagon-Lits Teacup & Saucer (center x = 764, saucer y = 900)
    x = 764
    halo(x + 28, 916, 205, 46, '1c0b12', 0.92)

    mat(224, 52, 0, '8026be')
    oval(x, 900, 142, 29, v(872, 929, 'ebd0a4', '9e6b43', '472822', 'd6a46c'))
    oval(x, 895, 139, 25, h(x - 139, x + 139, 'f7e4be', 'd8bc94', '9e8164', 'c9aa82'))
    mat()
    oval(x, 895, 137, 24, 'e8b25f', 0.85, 2.0)
    oval(x, 895, 86, 15, '5e3d2b', 0.72, 1.8)
    halo(x + 8, 894, 82, 15, '211014', 0.68)

    mat(220, 56, 0)
    h_curve = [(x + 76, 800), (x + 162, 770, x + 158, 874, x + 62, 882)]
    for col_h, lw_h in [('3b2620', 21), ('cbb08e', 15), ('faf0dc', 6.5), ('e3aa52', 2.0)]:
        stroke(h_curve, col_h, lw_h)
    mat()

    mat(232, 46, 0, cylinder(x - 88, 176))
    cup_pts = [
        (x - 88, 780), (x + 88, 780),
        (x + 82, 858, x + 62, 886, x + 40, 893),
        (x + 18, 899, x - 18, 899, x - 40, 893),
        (x - 62, 886, x - 82, 858, x - 88, 780),
    ]
    shape(cup_pts, h(x - 88, x + 88, 'b89670', 'f7ebd2', 'dfd1b8', '9c8c7a', '594c48', '826956'))
    mat()

    for dy_s, col_s, lw_s in [(26, 'e3aa54', 1.8), (32, '1d3658', 4.6), (38, 'e3aa54', 1.8)]:
        y_s = 780 + dy_s
        stroke([(x - 84, y_s), (x - 40, y_s + 15, x + 40, y_s + 15, x + 84, y_s)], col_s, lw_s, 0.86)
    for _ in range(140):
        dot(U(x - 70, x + 70), U(796, 884), U(0.3, 0.9), '543d32', U(0.05, 0.18))

    oval(x, 780, 88, 17, 'fff0d4')
    oval(x, 780, 83, 14, v(766, 794, '5e3f34', 'bfa07a', 'fff0cb'))
    oval(x, 783, 77, 10.5, radial(x - 16, 781, 82, 'd97e2b', '7a3012', '2b0f0e'))
    stroke([(x - 62, 778), (x - 46, 773, x - 18, 772, x - 2, 772)], 'ffe7a8', 1.8, 0.78)


def open_travel_journal():
    halo(1124, 978, 325, 76, '0e070b', 0.88)
    save(1112, 948, -0.036)

    mat(234, 158, 0, '801eb0')
    cover = [(-228, -94), (222, -94), (266, 84), (-272, 86)]
    shape(cover, v(-94, 88, '2b191c', '1b1014', '120b0e'))
    mat()
    stroke([(-222, -89), (216, -89), (258, 79), (-264, 81), (-222, -89)], 'c98f49', 1.4, 0.55)

    mat(238, 148, 0, v(48, 82, '8080ff', '80c8c0'))
    block_base = [(-214, -86), (210, -86), (250, 76), (-256, 78)]
    shape(block_base, h(-256, 250, '9e8262', 'cbb08a', '876c50', 'd4ba94', '94785a'))
    mat()
    for ply in range(1, 8):
        fy = 76 - ply * 2.1
        yb_l = fy + 2
        stroke([
            (-248 + ply * 0.8, yb_l),
            (-168, yb_l - 11, -56, yb_l - 9, -2, yb_l + 1),
            (54, yb_l - 9, 164, yb_l - 11, 242 - ply * 0.8, fy),
        ], '594332' if ply % 2 == 0 else 'efe0c4', 1.0, 0.72)

    left_page = [
        (-208, -84),
        (-136, -98, -46, -95, -2, -80),
        (-2, 60),
        (-52, 48, -158, 50, -244, 62),
    ]
    mat(242, 164, 0, h(-244, -2, '6830ba', '8022b8', 'a830b4'))
    shape(left_page, h(-244, -2, 'cbb089', 'ead8b8', 'f5e7cc', 'd9c19c', '9c7f61'))
    mat()

    right_page = [
        (-2, -80),
        (44, -95, 134, -98, 204, -84),
        (240, 60),
        (154, 48, 50, 48, -2, 60),
    ]
    mat(242, 164, 0, h(-2, 240, '5830b4', '8022b8', '9830ba'))
    shape(right_page, h(-2, 240, '94775a', 'dfd0b2', 'f5e7cc', 'ebd9b9', 'c7ab84'))
    mat()

    stroke([(-2, -80), (-2, 60)], '4f3527', 4.5, 0.70)
    stroke([(-1, -80), (-1, 60)], '291913', 1.8, 0.80)

    # ── Left Page: Delicate Sepia Ink Alpine Mountain & Viaduct Vignette ──
    save()
    path(left_page)
    clip()
    sepia = '4a3123'
    # Soft sepia wash sky inside double-ruled sketch box
    shape([(-188, -68), (-32, -68), (-42, 12), (-206, 14)], 'c9b18c', 0.35)
    shape([(-188, -68), (-32, -68), (-42, 12), (-206, 14)], sepia, 0.45, 1.0)
    shape([(-184, -64), (-36, -64), (-46, 8), (-201, 10)], sepia, 0.25, 0.6)
    # Fine crescent moon in ink sketch
    stroke([(-166, -54), (-169, -48, -165, -42, -159, -43)], sepia, 1.1, 0.62)
    # Organic multi-peak alpine range with fine diagonal cross-hatched shadow flanks
    mtn_back = [(-192, -16), (-168, -32), (-150, -40), (-128, -28), (-102, -38), (-78, -24), (-44, -14)]
    stroke(mtn_back, sepia, 0.9, 0.45)
    mtn_hero = [(-196, -8), (-166, -24), (-142, -48), (-132, -55), (-118, -38),
                (-94, -46), (-74, -26), (-43, -8)]
    stroke(mtn_hero, sepia, 1.4, 0.72)
    # Delicate pen cross-hatching on right shadowed faces of sketched peaks
    for hx_i in range(7):
        sx = -132 + hx_i * 5.2
        sy = -53 + hx_i * 4.5
        stroke([(sx, sy), (sx + 14, sy + 24)], sepia, 0.75, 0.42)
    for hx_i in range(5):
        sx = -93 + hx_i * 5.5
        sy = -44 + hx_i * 4.8
        stroke([(sx, sy), (sx + 12, sy + 18)], sepia, 0.75, 0.38)
    # Delicate 5-arch stone viaduct & miniature spruce silhouettes in foreground
    stroke([(-198, -7), (-44, -7)], sepia, 1.3, 0.68)
    for ax in range(-184, -54, 24):
        stroke([(ax, -7), (ax, 8)], sepia, 1.2, 0.60)
        stroke([(ax, 3), (ax + 6, -6, ax + 18, -6, ax + 24, 3)], sepia, 1.0, 0.56)
    for tx_s in (-190, -182, -174, -64, -56, -49):
        stroke([(tx_s, 9), (tx_s, -1), (tx_s - 4, 6), (tx_s + 4, 6)], sepia, 0.85, 0.55)
    text(-124, 26, 'Col  du  Saint-Gothard', 8.2, '4f3324', 'DejaVu Serif')
    for ry_l in (38, 48):
        for seg_i in range(4):
            sx0 = -208 + seg_i * 42 + U(-3, 3)
            stroke([(sx0, ry_l), (sx0 + 12, ry_l - 2, sx0 + 22, ry_l + 2, sx0 + U(24, 34), ry_l)],
                   sepia, 1.2, 0.46)
    restore()

    # ── Right Page: Sepia Date Header + Cursive Travel Notes ──
    save()
    path(right_page)
    clip()
    text(94, -64, '26  Déc.  —  St.  Gothard', 9.5, '4f3324', 'DejaVu Serif')
    stroke([(26, -54), (168, -54)], '6e4b36', 0.9, 0.45)
    for row_i, ry_r in enumerate(range(-40, 46, 11)):
        x_cur = 22 + row_i * 1.6
        while x_cur < 186 + row_i * 2.0:
            w_word = U(18, 46)
            stroke([
                (x_cur, ry_r),
                (x_cur + w_word * 0.33, ry_r - U(1.5, 3.8),
                 x_cur + w_word * 0.66, ry_r + U(1.2, 3.2),
                 min(198 + row_i * 2, x_cur + w_word), ry_r - U(-1.0, 1.5)),
            ], '4a3123', 1.35, U(0.38, 0.58))
            x_cur += w_word + U(7, 14)
    restore()

    ribbon = [(-2, -78), (-5, -18, 6, 26, 2, 62), (-2, 82, 16, 94, 24, 108)]
    mat(245, 112, 0)
    stroke(ribbon, '29090d', 8.5, 0.55)
    stroke(ribbon, '9e1f28', 6.5)
    stroke(ribbon, 'd93b43', 2.4, 0.75)
    mat()

    save(52, 8, -0.24)
    rect(-4, 4, 212, 13, '1c1013', 0.52, r=6)
    mat(248, 38, 0, v(0, 12, '8038ec', '8080ff', '80d0b8'))
    rect(0, 0, 186, 12, v(0, 12, '1a1014', '6e3d24', '2b1714', '0f0b10'), r=5.5)
    for gx, gw in [(12, 3.5), (18, 2.0), (118, 4.0), (125, 2.0), (174, 3.5)]:
        rect(gx, 0, gw, 12, 'f0b85d')
    rect(24, -2.2, 58, 2.8, 'f5c46e', r=1.2)
    shape([(185, 1.5), (214, 6.0), (185, 10.5)], v(1, 11, 'fff4b8', 'e6aa4c', '5e371e'))
    mat()
    stroke([(192, 6.0), (213, 6.0)], '291812', 0.9)
    dot(196, 6.0, 1.2, '291812')
    restore()

    restore()


def crystal_tumbler_ticket_and_compass():
    # Cut-Crystal Heavy-Base Sleeper Water Tumbler resting solidly on the mahogany table (x=1398, y: 760..884)
    gx, gy_top, gy_bot = 1398, 760, 884
    halo(gx + 16, gy_bot + 9, 82, 20, '14090e', 0.78)
    halo(gx + 48, gy_bot + 7, 74, 18, 'ffaa44', 0.36)

    mat(228, 26, 0, cylinder(gx - 44, 88))
    glass_shape = [
        (gx - 46, gy_top), (gx + 46, gy_top),
        (gx + 44, gy_top + 62, gx + 42, gy_bot - 22, gx + 39, gy_bot),
        (gx + 22, gy_bot + 8, gx - 22, gy_bot + 8, gx - 39, gy_bot),
        (gx - 42, gy_bot - 22, gx - 44, gy_top + 62, gx - 46, gy_top),
    ]
    shape(glass_shape, h(
        gx - 46, gx + 46,
        (0.00, 'dce8f8', 0.44),
        (0.15, '8ba0bc', 0.16),
        (0.50, '384961', 0.09),
        (0.85, '9cb2cc', 0.18),
        (1.00, 'fff0d6', 0.46),
    ))
    mat()
    # Heavy crystal sham bottom with warm refracted amber gleam
    oval(gx, gy_bot - 2, 38, 8.0, 'd8e4f5', 0.48)
    oval(gx, gy_bot - 15, 39, 8.0, 'ffcf8c', 0.34, 2.0)
    # Cut-crystal diamond flutes & vertical bevels
    for fi in range(-3, 4):
        fx_top = gx + fi * 12.2
        fx_bot = gx + fi * 10.4
        stroke([(fx_top, gy_top + 16), (fx_bot, gy_bot - 18)], 'eef5ff', 1.3, 0.22 if abs(fi) < 3 else 0.44)
    for fi in range(-3, 3):
        x0 = gx + fi * 12.0 + 3
        x1 = x0 + 11.5
        stroke([(x0, gy_bot - 42), (x1, gy_bot - 22)], 'fff4d6', 0.9, 0.24)
        stroke([(x1, gy_bot - 42), (x0, gy_bot - 22)], 'dce8fa', 0.9, 0.22)
    oval(gx, gy_top, 46, 8.5, 'f5f8ff', 0.72, 2.0)

    # Punched Edmondson Card Railway Ticket at (1488, 948)
    save(1488, 948, 0.19)
    rect(-54, -24, 112, 52, '140a0d', 0.62, r=3)
    mat(236, 166, 0, '8020b2')
    rect(-56, -27, 112, 52, v(-27, 25, 'ecd9b4', 'd4bc92'), r=3)
    mat()
    rect(-56, -27, 112, 12, '8f2424', r=2)
    rect(-50, -10, 100, 30, '5c3d2e', 0.55, line=1.0)
    text(0, -21, 'W A G O N S  -  L I T S', 6.4, 'f7ebd2', 'DejaVu Sans', bold=True)
    text(0, -2, '1 È R E   C L A S S E', 7.4, '291a16', 'DejaVu Serif', bold=True)
    text(0, 10, 'V O I T .  4   •   N °  0 4 2', 6.0, '59382a', 'DejaVu Sans')
    dot(48, 2, 4.5, '4a231e')
    restore()

    # Antique Turned-Brass Pocket Compass at (1586, 902, rx=48, ry=35)
    cx, cy = 1586, 902
    halo(cx + 8, cy + 10, 62, 24, '12080c', 0.88)
    mat(234, 38, 0)
    oval(cx + 38, cy - 28, 13, 10, brass(cx + 25, 26), line=3.8)
    rect(cx + 24, cy - 22, 10, 10, brass(cx + 24, 10), r=2)
    for rx_c, ry_c, dy_c, col_c in [
        (49, 36, 5, '2b1612'),
        (49, 36, 2, brass(cx - 49, 98)),
        (45, 32, 0, v(cy - 32, cy + 32, 'ffe89c', '9c5822', '472318', 'cf893c')),
        (40, 28, 0, '261513'),
        (38, 26.5, 1, radial(cx - 8, cy - 6, 44, 'fbf0d4', 'dfc79e', 'ad8c62')),
    ]:
        mat(238, 42 if rx_c > 40 else 96, 0, cylinder(cx - rx_c, rx_c * 2) if rx_c > 40 else '8022b4')
        oval(cx, cy + dy_c, rx_c, ry_c, col_c)
    mat()
    oval(cx, cy + 1, 33, 23, '3b241c', 0.68, 1.0)
    for j in range(16):
        ang = j * tau / 16.0
        r_in = 22 if j % 4 == 0 else 27
        stroke([
            (cx + cos(ang) * r_in, cy + 1 + sin(ang) * r_in * 0.70),
            (cx + cos(ang) * 32.5, cy + 1 + sin(ang) * 32.5 * 0.70),
        ], '3b241c', 1.5 if j % 4 == 0 else 0.8)
    for lbl, lx_o, ly_o, col_lbl in [('N', 0, -14, '9e241e'), ('E', 20, 0, '2b1a16'),
                                     ('S', 0, 14, '2b1a16'), ('W', -20, 0, '2b1a16')]:
        text(cx + lx_o, cy + 1 + ly_o, lbl, 7.2, col_lbl, 'DejaVu Serif', bold=True)


def right_books_and_botanical_vase():
    halo(1690, 840, 240, 38, '0d070a', 0.92)

    for k, (bx, by, bw, bh, cloth, title, vol_num) in enumerate([
        (1494, 784, 336, 44, '542322', "L ' O R I E N T   E X P R E S S", 'I'),
        (1514, 742, 306, 41, '1e3d38', 'A L P I N E   P A S S E S', 'II'),
    ]):
        mat(186 + k * 4, 162, 0, '802cd4')
        shape([(bx, by), (bx + 36, by - 24), (bx + bw - 26, by - 24), (bx + bw, by)],
              v(by - 24, by, '140e12', cloth))
        mat(194 + k * 4, 148, 0, v(by, by + bh, '8020b4', '8080ff', '80d8b0'))
        rect(bx, by, bw, bh,
             v(by, by + bh, mix(cloth, 'ffd494', 0.42), cloth, mix(cloth, ink, 0.36), cloth, ink), r=6)
        mat()
        for off in (14, 19, 54, bw - 34, bw - 29):
            rect(bx + off, by + 3, 1.8, bh - 7, 'e8bc72', 0.84)
        text(bx + 36, by + bh * 0.50, vol_num, 12.5, 'ebd098', 'DejaVu Serif', bold=True)
        text(bx + bw * 0.52, by + bh * 0.51, title, 12.0, 'f2dcb0', 'DejaVu Serif')

    # Arching Botanical Sprigs framing the FAR-RIGHT edge ONLY — 100% clear of the Chronometer & Brass Plaque!
    halo(1854, 842, 102, 26, '0c0609', 0.90)
    sprays = [
        (1816, 360, 1),
        (1904, 315, -1),
        (1788, 518, 1),
        (1914, 470, -1),
    ]
    for tx, ty, side_pref in sprays:
        x0, y0 = 1854, 658
        mx, my = tx + U(-14, 24), ty + 135
        pts = []
        for j in range(49):
            tf = j / 48.0
            pts.append((
                (1 - tf) ** 2 * x0 + 2 * tf * (1 - tf) * mx + tf * tf * tx,
                (1 - tf) ** 2 * y0 + 2 * tf * (1 - tf) * my + tf * tf * ty,
            ))
        mat(176, 160, 0)
        stroke(pts, '171316', 3.6)
        mat()
        stroke(pts, '7d623e', 1.0, 0.7)
        for j in range(11, 49, 5):
            lx, ly = pts[j]
            ang = atan2(ly - pts[j - 1][1], lx - pts[j - 1][0])
            sgn = side_pref if (j % 2 == 0) else -side_pref
            save(lx, ly, ang + sgn * U(0.42, 1.18), U(0.62, 1.05), sgn * U(0.68, 1.08))
            mat(180, 118, 0)
            shape([(0, 0), (13, -16, 40, -15, 68, 9), (41, 7, 19, 23, 0, 0)],
                  v(-14, 15, '3b5949', '1c3631', '101b1f'))
            mat()
            stroke([(0, 0), (24, -4, 46, 5, 66, 9)], 'c9b478', 0.9, 0.42)
            restore()

    # Wheel-Thrown Bronze-Stoneware & Turned-Brass Collar Vase at (x = 1854, y: 652..844)
    vx_c = 1854
    mat(202, 92, 0, cylinder(vx_c - 78, 156))
    vase_pts = [
        (vx_c - 34, 654), (vx_c + 34, 654),
        (vx_c + 32, 704, vx_c + 56, 702, vx_c + 74, 756),
        (vx_c + 88, 796, vx_c + 60, 836, vx_c + 44, 842),
        (vx_c + 16, 848, vx_c - 16, 848, vx_c - 44, 842),
        (vx_c - 68, 822, vx_c - 82, 770, vx_c - 56, 728),
        (vx_c - 38, 698, vx_c - 32, 682, vx_c - 34, 654),
    ]
    shape(vase_pts, h(vx_c - 80, vx_c + 84, '452b23', '945c38', '593d31', '242229', '12131d'))
    mat()
    mat(205, 38, 0, cylinder(vx_c - 37, 74))
    rect(vx_c - 37, 649, 74, 12, brass(vx_c - 37, 74), r=4)
    mat()
    for vy in range(742, 812, 9):
        stroke([(vx_c - 66, vy), (vx_c - 38, vy + 7, vx_c + 38, vy + 10, vx_c + 70, vy)], 'f2bc74', 1.0, 0.28)


def brass_fiddle_rail():
    for sx in (165, 565, 960, 1355, 1755):
        halo(sx + 6, 1068, 34, 12, '0e070a', 0.85)
        mat(250, 36, 0, cylinder(sx - 11, 22))
        rect(sx - 9, 1034, 18, 36, brass(sx - 9, 18), r=4)
        oval(sx, 1069, 16, 5, brass(sx - 16, 32))
        mat()

    mat(252, 32, 0, v(1026, 1041, '8038ec', '8080ff', '80d4b4'))
    rect(0, 1027, 1920, 13,
         v(1027, 1040, 'fff2ad', 'd69444', '6e3b19', 'c48238', '2b1611'))
    mat()
    rect(0, 1028.5, 1920, 1.6, 'fff9d6', 0.72)


# ── Build All 4 PBR + Panorama Plates ────────────────────────────────────────
pano = build_panorama_atlas(3840, 1440)
compartment_architecture()
overhead_luggage_rack()
right_marquetry_and_chronometer()
left_velvet_drapery()
mahogany_table()
right_books_and_botanical_vase()
art_deco_table_lamp()
teacup_and_saucer()
open_travel_journal()
crystal_tumbler_ticket_and_compass()
brass_fiddle_rail()
finish(pano)
