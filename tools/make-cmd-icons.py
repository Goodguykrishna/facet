#!/usr/bin/env python3
"""Facet's command icons: one hand-drawn 24 x 24 SVG per command, written to src/app/icons/cmd-<key>.svg.

One visual language for all of them, so a jeweller reads them at a glance:
  grey line  (currentColor, the theme's ink)  what the command starts from: a rail, a picked curve, the plane
  gold                                         the metal the command makes
  blue                                         stones
  red                                          cutters (metal that will be taken away)
  arrows                                       what the command does (move, offset, flow, pull)
Run again after changing a drawing:  python3 tools/make-cmd-icons.py
"""
import math
import os

INK, GOLD, STONE, RED = "currentColor", "#E2B04A", "#86CFFF", "#FF6E5E"
OUT = os.path.join(os.path.dirname(__file__), "..", "src", "app", "icons")


def f(x):
    return f"{x:.2f}".rstrip("0").rstrip(".")


def line(x1, y1, x2, y2, c=INK, w=1.5, o=1.0, dash=None):
    d = f' stroke-dasharray="{dash}"' if dash else ""
    return f'<line x1="{f(x1)}" y1="{f(y1)}" x2="{f(x2)}" y2="{f(y2)}" stroke="{c}" stroke-width="{w}" stroke-opacity="{o}"{d}/>'


def path(d, c=INK, w=1.5, fill="none", o=1.0, fo=1.0, dash=None):
    da = f' stroke-dasharray="{dash}"' if dash else ""
    return f'<path d="{d}" stroke="{c}" stroke-width="{w}" fill="{fill}" stroke-opacity="{o}" fill-opacity="{fo}"{da}/>'


def ell(cx, cy, rx, ry, c=INK, w=1.5, fill="none", o=1.0, fo=1.0, dash=None):
    da = f' stroke-dasharray="{dash}"' if dash else ""
    return f'<ellipse cx="{f(cx)}" cy="{f(cy)}" rx="{f(rx)}" ry="{f(ry)}" stroke="{c}" stroke-width="{w}" fill="{fill}" stroke-opacity="{o}" fill-opacity="{fo}"{da}/>'


def circ(cx, cy, r, **k):
    return ell(cx, cy, r, r, **k)


def dot(cx, cy, r=1.3, c=INK):
    return f'<circle cx="{f(cx)}" cy="{f(cy)}" r="{f(r)}" fill="{c}" stroke="none"/>'


def poly(pts, c=INK, w=1.5, fill="none", closed=True, fo=1.0, o=1.0, dash=None):
    d = "M" + " L".join(f"{f(x)} {f(y)}" for x, y in pts) + (" Z" if closed else "")
    return path(d, c, w, fill, o, fo, dash)


def arrow(x1, y1, x2, y2, c=INK, w=1.5, head=2.6):
    a = math.atan2(y2 - y1, x2 - x1)
    l, r = a + math.radians(150), a - math.radians(150)
    return (line(x1, y1, x2, y2, c, w) + line(x2, y2, x2 + head * math.cos(l), y2 + head * math.sin(l), c, w) +
            line(x2, y2, x2 + head * math.cos(r), y2 + head * math.sin(r), c, w))


def plus(cx, cy, s=2.6, c=INK, w=1.6):
    return line(cx - s, cy, cx + s, cy, c, w) + line(cx, cy - s, cx, cy + s, c, w)


def band(cx, cy, rx, ry, t=2.2, c=GOLD, w=1.5):
    """A ring band seen at three-quarters: outer and inner ellipse, the band's top face filled."""
    return (ell(cx, cy, rx, ry, c, w, fill=c, fo=0.22) + ell(cx, cy + t * 0.25, rx - t, ry - t * 0.75, c, w, fill="#000", fo=0.0) +
            path(f"M{f(cx - rx)} {f(cy)} v{f(t * 0.6)} A{f(rx)} {f(ry)} 0 0 0 {f(cx + rx)} {f(cy + t * 0.6)} v{f(-t * 0.6)}", c, w))


def gem_side(cx, cy, s=7.0, c=STONE, w=1.3):
    """A brilliant from the side: table, crown, girdle, pavilion to the culet."""
    h = s / 2
    pts = [(cx - h, cy), (cx - h * 0.62, cy - s * 0.3), (cx + h * 0.62, cy - s * 0.3), (cx + h, cy), (cx, cy + s * 0.6)]
    return (poly(pts, c, w, fill=c, fo=0.25) + line(cx - h, cy, cx + h, cy, c, w * 0.8) +
            line(cx - h * 0.25, cy - s * 0.3, cx - h * 0.45, cy, c, w * 0.6) + line(cx + h * 0.25, cy - s * 0.3, cx + h * 0.45, cy, c, w * 0.6))


def gem_top(cx, cy, r=3.5, c=STONE, w=1.3, shape="round"):
    """A stone from above: round (octagon girdle + table), oval, pear, marquise, princess."""
    if shape == "princess":
        return poly([(cx - r, cy - r), (cx + r, cy - r), (cx + r, cy + r), (cx - r, cy + r)], c, w, fill=c, fo=0.25) + \
            poly([(cx - r * .45, cy - r * .45), (cx + r * .45, cy - r * .45), (cx + r * .45, cy + r * .45), (cx - r * .45, cy + r * .45)], c, w * .7)
    if shape == "oval":
        return ell(cx, cy, r * 0.75, r, c, w, fill=c, fo=0.25) + ell(cx, cy, r * 0.38, r * 0.5, c, w * 0.7)
    if shape == "pear":
        return path(f"M{f(cx)} {f(cy - r * 1.2)} C{f(cx + r)} {f(cy - r * 0.2)} {f(cx + r)} {f(cy + r)} {f(cx)} {f(cy + r)} "
                    f"C{f(cx - r)} {f(cy + r)} {f(cx - r)} {f(cy - r * 0.2)} {f(cx)} {f(cy - r * 1.2)} Z", c, w, fill=c, fo=0.25)
    outer = [(cx + r * math.cos(math.pi / 8 + i * math.pi / 4), cy + r * math.sin(math.pi / 8 + i * math.pi / 4)) for i in range(8)]
    inner = [(cx + r * 0.5 * math.cos(math.pi / 8 + i * math.pi / 4), cy + r * 0.5 * math.sin(math.pi / 8 + i * math.pi / 4)) for i in range(8)]
    return poly(outer, c, w, fill=c, fo=0.25) + poly(inner, c, w * 0.7)


def prong(x, y1, y2, c=GOLD, w=1.6):
    return line(x, y1, x, y2, c, w) + dot(x, y1, w * 0.75, c)


def wire(pts, c=GOLD, w=2.2):
    return poly(pts, c, w, closed=False)


def curve(d, c=INK, w=1.5, o=1.0, dash=None):
    return path(d, c, w, o=o, dash=dash)


S_CURVE = "M3 16 C7 6 11 6 12 12 S17 18 21 8"
ICONS = {}


def icon(key):
    def reg(fn):
        ICONS[key] = fn()
        return fn
    return reg


# ---------------------------------------------------------------- curves
ICONS["line"] = line(4, 19, 20, 5) + dot(4, 19, 1.8) + dot(20, 5, 1.8)
ICONS["polyline"] = poly([(3, 18), (8, 7), (14, 15), (21, 5)], closed=False) + "".join(dot(x, y, 1.5) for x, y in [(3, 18), (8, 7), (14, 15), (21, 5)])
ICONS["drawnCurve"] = curve(S_CURVE) + dot(3, 16, 1.5) + dot(21, 8, 1.5) + poly([(7, 6), (12, 12), (17, 18)], o=0.45, w=1, closed=False, dash="1.5 1.5")
ICONS["circle"] = circ(12, 12, 8) + dot(12, 12, 1.3) + line(12, 12, 20, 12, o=0.5, w=1, dash="1.5 1.5")
ICONS["arc"] = path("M4 17 A9 9 0 0 1 20 17") + dot(4, 17, 1.6) + dot(20, 17, 1.6) + dot(12, 17, 1.1)
ICONS["ellipse"] = ell(12, 12, 9, 5.5) + dot(12, 12, 1.2)
ICONS["rectangle"] = poly([(4, 6), (20, 6), (20, 18), (4, 18)]) + dot(4, 6, 1.5) + dot(20, 18, 1.5)
ICONS["polygon"] = poly([(12 + 8 * math.cos(-math.pi / 2 + i * math.pi / 3), 12 + 8 * math.sin(-math.pi / 2 + i * math.pi / 3)) for i in range(6)]) + dot(12, 12, 1.2)
ICONS["offsetCurve"] = curve("M3 17 C8 7 16 7 21 17") + curve("M3 11 C8 1 16 1 21 11", GOLD) + arrow(12, 11.5, 12, 5.5, GOLD, 1.2, 2)
ICONS["filletCorners"] = poly([(4, 20), (4, 4), (20, 4)], o=0.4, closed=False, dash="1.5 1.5") + path("M4 20 V11 A7 7 0 0 1 11 4 H20", GOLD, 1.8)
ICONS["blendCurves"] = line(2, 16, 8, 16) + line(16, 7, 22, 7) + path("M8 16 C12 16 12 7 16 7", GOLD, 1.8)
ICONS["curveFrom2Views"] = poly([(3, 9), (10, 9)], closed=False) + curve("M3 9 Q6.5 3 10 9", o=0.6) + poly([(14, 15), (21, 15)], closed=False) + curve("M14 15 Q17.5 21 21 15", o=0.6) + curve("M5 20 C9 10 15 22 20 4", GOLD, 1.8)
ICONS["projectCurve"] = curve("M4 6 C8 2 16 2 20 6") + poly([(2, 20), (22, 20), (19, 15), (5, 15)], fill=INK, fo=0.12, o=0.6) + curve("M6 17.5 C9 16 15 16 18 17.5", GOLD, 1.8) + arrow(12, 6, 12, 14, INK, 1, 2)
ICONS["changeSeam"] = circ(12, 12, 8) + dot(12, 4, 2, GOLD) + arrow(17, 5.5, 19.8, 9.5, GOLD, 1.3, 2)
ICONS["rebuildCurve"] = curve(S_CURVE, o=0.45, dash="2 1.5") + curve(S_CURVE, GOLD, 1.8) + "".join(dot(x, y, 1.3, GOLD) for x, y in [(3, 16), (8.5, 9), (12, 12), (16, 15.5), (21, 8)])
ICONS["flipCurve"] = curve("M3 15 C8 5 16 5 21 15") + arrow(15, 19, 7, 19, GOLD, 1.5, 2.4) + arrow(8, 9.5, 15, 7.6, INK, 1, 2)
ICONS["curveOnObject"] = circ(12, 13, 8, fill=INK, fo=0.12, o=0.6) + curve("M5 9 C9 14 15 14 19 9", GOLD, 1.8) + dot(5, 9, 1.4, GOLD) + dot(19, 9, 1.4, GOLD)

# ---------------------------------------------------------------- surfaces and solids
ICONS["extrude"] = poly([(4, 16), (12, 19), (20, 16), (12, 13)], o=0.7) + poly([(4, 8), (12, 11), (20, 8), (12, 5)], GOLD, fill=GOLD, fo=0.2) + line(4, 8, 4, 16, GOLD) + line(20, 8, 20, 16, GOLD) + line(12, 11, 12, 19, GOLD)
ICONS["revolve"] = line(12, 2, 12, 22, INK, 1, dash="2 1.5") + ell(12, 18, 7, 2.2, GOLD) + ell(12, 6, 4, 1.4, GOLD) + path("M5 18 C5 12 8 9 8 6", GOLD) + path("M19 18 C19 12 16 9 16 6", GOLD) + arrow(17, 21, 20, 19.5, INK, 1, 1.8)
ICONS["loft"] = ell(12, 18, 8, 2.5) + ell(12, 6, 4, 1.4) + path("M4 18 L8 6 M20 18 L16 6", GOLD, 1.6) + path("M12 20.5 L12 7.4", GOLD, 1.0, o=0.6)
ICONS["sweep1"] = ell(12, 13, 9, 6, INK, 1, dash="2 1.5") + ell(12, 13, 9, 6, GOLD, 3.2, o=0.85) + poly([(2, 10), (4, 7.5), (6, 10)], INK, 1.2)
ICONS["sweep2"] = curve("M3 19 C9 15 15 15 21 19", INK, 1) + curve("M3 6 C9 9 15 9 21 6", INK, 1) + path("M3 6 C9 9 15 9 21 6 L21 19 C15 15 9 15 3 19 Z", GOLD, 1.3, fill=GOLD, fo=0.22)
ICONS["pipe"] = curve(S_CURVE, INK, 1, dash="2 1.5") + curve(S_CURVE, GOLD, 3.4, o=0.85)
ICONS["box"] = poly([(4, 8), (12, 4), (20, 8), (20, 16), (12, 20), (4, 16)], GOLD, fill=GOLD, fo=0.18) + poly([(4, 8), (12, 12), (20, 8)], GOLD, closed=False) + line(12, 12, 12, 20, GOLD)
ICONS["sphere"] = circ(12, 12, 8, c=GOLD, fill=GOLD, fo=0.2) + ell(12, 12, 8, 3, GOLD, 1, o=0.6) + dot(9, 8.5, 1.5, "#ffffff")
ICONS["cylinder"] = ell(12, 6, 7, 2.5, GOLD, fill=GOLD, fo=0.25) + path("M5 6 V18 A7 2.5 0 0 0 19 18 V6", GOLD)
ICONS["cone"] = ell(12, 18, 7, 2.5, GOLD) + path("M5 18 L12 4 L19 18", GOLD, fill=GOLD, fo=0.15)
ICONS["torus"] = ell(12, 12, 9, 5, GOLD, fill=GOLD, fo=0.2) + ell(12, 12, 4, 1.8, GOLD)
ICONS["union"] = circ(9, 12, 6, c=GOLD, fill=GOLD, fo=0.3) + circ(15, 12, 6, c=GOLD, fill=GOLD, fo=0.3)
ICONS["difference"] = circ(9, 12, 6, c=GOLD, fill=GOLD, fo=0.3) + circ(15, 12, 6, c=RED, dash="2 1.5")
ICONS["intersection"] = circ(9, 12, 6, o=0.5) + circ(15, 12, 6, o=0.5) + path("M12 7 A6 6 0 0 1 12 17 A6 6 0 0 1 12 7 Z", GOLD, 1.5, fill=GOLD, fo=0.5)
ICONS["rope"] = "".join(ell(4 + i * 3.2, 12, 2.2, 4.5, GOLD, 1.4) for i in range(6))
ICONS["milgrain"] = curve("M3 15 C8 7 16 7 21 15", INK, 1, o=0.5) + "".join(dot(3 + i * 2.25, 15 - 7.4 * math.sin(math.pi * i / 8) * 0.8, 1.15, GOLD) for i in range(9))
ICONS["objectsOnCurve"] = curve("M3 17 C8 5 16 5 21 17", INK, 1, dash="2 1.5") + "".join(circ(x, y, 1.8, c=GOLD, fill=GOLD, fo=0.4) for x, y in [(4, 15), (8, 9.6), (12, 8), (16, 9.6), (20, 15)])
ICONS["objectsOnSurface"] = poly([(2, 18), (22, 18), (18, 11), (6, 11)], fill=INK, fo=0.12, o=0.6) + circ(10, 9, 2.3, c=GOLD, fill=GOLD, fo=0.4) + line(10, 11.3, 10, 14.5, GOLD) + circ(15.5, 10.5, 2, c=GOLD, fill=GOLD, fo=0.4) + line(15.5, 12.5, 15.5, 15, GOLD)
ICONS["text"] = path("M5 6 H15 M10 6 V19", GOLD, 2.2) + path("M14 19 V11 H20 M14 15 H18.5", GOLD, 2)
ICONS["textOnCurve"] = curve("M3 19 C8 9 16 9 21 19", INK, 1, dash="2 1.5") + path("M6 14 L7.5 10 L9 14 M6.6 12.6 H8.4", GOLD, 1.5) + path("M11 10.5 V7 H13.5 M11 8.8 H13", GOLD, 1.5) + path("M16.5 10 C15 10 15 13 16.5 13 M15.5 11.5 H17.6", GOLD, 1.5)

# ---------------------------------------------------------------- ring tools
ICONS["ringRail"] = ell(12, 12, 8.5, 6.5) + dot(12, 5.5, 1.4) + line(3.5, 12, 20.5, 12, INK, 1, o=0.5, dash="1.5 1.5") + path("M9.5 11 L12 13.5 L14.5 11", GOLD, 1.2)
ICONS["outsideRail"] = ell(12, 12, 6, 4.5) + ell(12, 12, 9.5, 7.5, GOLD, 1.7) + arrow(17.5, 12, 21, 12, GOLD, 1.1, 1.8)
ICONS["bangleRail"] = ell(12, 12, 10, 6.5) + ell(12, 12, 10, 6.5, GOLD, 2.6, o=0.55) + line(5, 12, 19, 12, INK, 1, o=0.5, dash="1.5 1.5")
ICONS["shank"] = band(12, 12.5, 9, 7, 3)
ICONS["matchingBand"] = band(9, 12, 6.5, 6.5, 2.4, INK) + band(15, 12, 6.5, 6.5, 2.4)
ICONS["ringFromCurve"] = circ(12, 12, 8, c=INK, w=1, dash="2 1.5") + circ(12, 12, 8, c=GOLD, w=3.4, o=0.85)
ICONS["profilePlacer"] = ell(12, 13, 9, 6.5, INK, 1, dash="2 1.5") + path("M2 13 C2 9.5 6 9.5 6 13 Z", GOLD, 1.5, fill=GOLD, fo=0.4) + path("M18 13 C18 9.5 22 9.5 22 13 Z", GOLD, 1.5, fill=GOLD, fo=0.4)
ICONS["signet"] = band(12, 15, 7.5, 6, 2.6) + poly([(6.5, 4), (17.5, 4), (19, 8), (5, 8)], GOLD, fill=GOLD, fo=0.35)
ICONS["scoop"] = band(12, 10, 9, 6.5, 2.6) + path("M6 16 Q12 22.5 18 16 Q12 19.5 6 16 Z", RED, 1.3, fill=RED, fo=0.45)
ICONS["eternity"] = ell(12, 12, 9, 7, GOLD, 2.6, o=0.75) + "".join(gem_top(12 + 9 * math.cos(a), 12 + 7 * math.sin(a), 1.7, w=1) for a in [i * math.pi / 4 for i in range(8)])
ICONS["ringResizer"] = ell(12, 12, 5.5, 4.5, INK) + ell(12, 12, 9.5, 7.5, GOLD, 1.8) + arrow(15.5, 9, 19, 6, GOLD, 1.2, 1.8) + arrow(8.5, 15, 5, 18, GOLD, 1.2, 1.8)
ICONS["ringSupport"] = ell(12, 9, 8, 6, GOLD, 2.2) + path("M12 15 V22 M8 22 H16", INK, 1.6)
ICONS["jumpRing"] = path("M17.5 8 A8 5.5 0 1 0 19.6 10.6", GOLD, 2.4) + dot(17.5, 8, 1.2, GOLD) + dot(19.6, 10.6, 1.2, GOLD)
ICONS["earringPost"] = gem_top(12, 7, 4) + line(12, 11, 12, 21, GOLD, 1.8) + ell(12, 17, 3.5, 1.3, GOLD, 1.4)
ICONS["chain"] = "".join(ell(4 + i * 5.3, 12, 3.4, 2.3 if i % 2 == 0 else 0.9, GOLD, 1.6) for i in range(4))
ICONS["sprue"] = band(12, 8, 7, 5, 2.2, INK) + path("M12 13 V20 M10.5 13.5 L12 15 L13.5 13.5", RED, 1.8) + ell(12, 21, 3, 1, RED, 1.4)

# ---------------------------------------------------------------- gems
ICONS["gem"] = gem_side(12, 10, 14)
ICONS["library"] = gem_top(7, 7, 3.6) + gem_top(17, 7, 3.6, shape="oval") + gem_top(7, 17.5, 3.3, shape="pear") + gem_top(17, 17, 3.2, shape="princess")
ICONS["customGem"] = path("M12 3 C18 5 20 11 17 17 C14 21 7 21 5 15 C3 9 7 3 12 3 Z", STONE, 1.4, fill=STONE, fo=0.25) + path("M12 7 C15 8 16 11 14.5 14 C13 16 9.5 16 8.5 13 C7.5 10 9.5 7 12 7 Z", STONE, 1) + dot(19, 4, 1.4, GOLD) + dot(4, 6, 1.4, GOLD)
ICONS["gemsOnCurve"] = curve("M3 18 C8 6 16 6 21 18", INK, 1, dash="2 1.5") + "".join(gem_top(x, y, 2.1, w=1.1) for x, y in [(4.5, 15.5), (8.5, 10), (12, 9), (15.5, 10), (19.5, 15.5)])
ICONS["gemsOnSurface"] = poly([(2, 19), (22, 19), (18, 11), (6, 11)], fill=INK, fo=0.12, o=0.6) + gem_top(9, 14.5, 2.4) + gem_top(15, 14.5, 2.4) + arrow(12, 3, 12, 9, INK, 1.2, 2)
ICONS["gemsBetweenCurves"] = curve("M3 6 C9 3 15 3 21 6", INK, 1) + curve("M3 19 C9 15 15 15 21 19", INK, 1) + gem_top(6, 11, 2.4) + gem_top(12, 10, 2.8) + gem_top(18, 11, 2.4)
ICONS["gemOnRail"] = ell(12, 14, 8.5, 6.5, INK, 1.2) + gem_side(12, 6, 8)
ICONS["halo"] = gem_top(12, 12, 4.2) + "".join(circ(12 + 7.5 * math.cos(a), 12 + 7.5 * math.sin(a), 1.4, c=STONE, w=1, fill=STONE, fo=0.35) for a in [i * math.pi / 6 for i in range(12)])
ICONS["autoPave"] = poly([(3, 3), (21, 3), (21, 21), (3, 21)], INK, 1, o=0.5) + "".join(circ(6.5 + c * 5.5 + (2.75 if r % 2 else 0), 6.5 + r * 5, 2.1, c=STONE, w=1, fill=STONE, fo=0.3) for r in range(3) for c in range(3 if r % 2 == 0 else 2))
ICONS["gemOverride"] = gem_top(9, 12, 5.5) + arrow(14.5, 12, 21, 12, GOLD, 1.4, 2.2) + dot(21, 7, 0.1)
ICONS["gemFromScan"] = poly([(5, 9), (8, 4), (16, 4), (19, 9), (12, 20)], STONE, 1.2, dash="1.4 1.2") + gem_side(12, 10, 11) + path("M2 2 H6 M2 2 V6 M22 22 H18 M22 22 V18", INK, 1.4)
ICONS["orientToGem"] = gem_top(12, 12, 4) + arrow(12, 12, 20, 4, GOLD, 1.4, 2.2) + circ(12, 12, 8, c=INK, w=1, o=0.5, dash="1.5 1.5")
ICONS["proxyGem"] = gem_top(6, 12, 3.8) + "".join(gem_top(x, y, 2.2, w=1, c=STONE) for x, y in [(14, 6), (18.5, 12), (14, 18)]) + path("M10 12 L16 12 M9 9.5 L12 7 M9 14.5 L12 17", INK, 1, dash="1.5 1.2")
ICONS["gemSprings"] = gem_top(6, 12, 3.5) + gem_top(18, 12, 3.5) + path("M9.5 12 l1 -2 l1.3 4 l1.3 -4 l1.3 4 l1 -2", GOLD, 1.2)
ICONS["gemOffsetCurve"] = gem_top(12, 12, 4.5) + circ(12, 12, 8.5, c=GOLD, w=1.6) + arrow(16.5, 12, 20.5, 12, GOLD, 1, 1.6)
ICONS["gemMap"] = poly([(3, 3), (21, 3), (21, 21), (3, 21)], INK, 1.2) + gem_top(9, 9, 3) + gem_top(16, 9, 2) + gem_top(9, 16, 2) + path("M14 15 H19 M14 18 H18", INK, 1.2)
ICONS["gemReport"] = path("M5 3 H15 L19 7 V21 H5 Z", INK, 1.3) + gem_top(10, 9, 2.5, w=1) + path("M8 15 H16 M8 18 H14", INK, 1.2)

# ---------------------------------------------------------------- settings
ICONS["head"] = gem_side(12, 7, 11) + path("M6.5 7 L8 20 M17.5 7 L16 20", GOLD, 1.7) + ell(12, 15, 4, 1.2, GOLD, 1.4) + ell(12, 20, 4, 1, GOLD, 1.4) + dot(6.5, 7, 1.1, GOLD) + dot(17.5, 7, 1.1, GOLD)
ICONS["bezel"] = gem_side(12, 9, 10) + path("M5.5 9 L6.5 17 H17.5 L18.5 9", GOLD, 1.8, fill=GOLD, fo=0.25) + line(5.5, 8, 18.5, 8, GOLD, 1.6)
ICONS["underBezel"] = gem_side(12, 7, 10) + path("M6 11 C7 18 17 18 18 11", GOLD, 2)
ICONS["galleryRail"] = gem_top(12, 9, 4) + ell(12, 16, 9, 3.5, GOLD, 2) + path("M5 15 L7 11 M19 15 L17 11", GOLD, 1.3)
ICONS["prongPlacer"] = gem_side(12, 10, 12) + prong(5.6, 9, 20) + prong(18.4, 9, 20) + prong(12, 6.4, 6.4, GOLD, 0.1)
ICONS["prongsOnSurface"] = poly([(2, 20), (22, 20), (18, 13), (6, 13)], fill=INK, fo=0.12, o=0.6) + gem_top(12, 9, 3.5) + prong(7, 6, 16) + prong(17, 6, 16)
ICONS["paveBeads"] = "".join(gem_top(x, y, 2.6, w=1) for x, y in [(7, 8), (17, 8), (12, 16.5)]) + "".join(dot(x, y, 1.4, GOLD) for x, y in [(12, 8), (9.5, 12.3), (14.5, 12.3), (4, 13), (20, 13), (7, 18.5), (17, 18.5)])
ICONS["pearlCup"] = circ(12, 9, 6, c="#e8e4dc", fill="#e8e4dc", fo=0.35) + path("M6 13 C6 19 18 19 18 13", GOLD, 2) + line(12, 18, 12, 22, GOLD, 1.8)
ICONS["bail"] = path("M8 4 C8 0 16 0 16 4 L14 12 H10 Z", GOLD, 1.6, fill=GOLD, fo=0.25) + gem_top(12, 17, 4.5, shape="pear")

# ---------------------------------------------------------------- cutters
ICONS["gemCutter"] = gem_side(12, 7, 10) + path("M7 7 V14 L12 22 L17 14 V7", RED, 1.5, dash="2 1.3")
ICONS["channelCutter"] = poly([(2, 8), (22, 8), (22, 16), (2, 16)], RED, 1.4, dash="2 1.3") + "".join(gem_top(x, 12, 2.5, w=1) for x in (6, 12, 18))
ICONS["scallopCutter"] = path("M2 8 H22", GOLD, 1.6) + path("M2 8 " + " ".join(f"A3 3 0 0 0 {f(2 + 5 * (i + 1))} 8" for i in range(4)), RED, 1.5) + "".join(gem_top(4.5 + i * 5, 14, 2, w=1) for i in range(4))
ICONS["microProngCutter"] = "".join(gem_top(x, 13, 2.8, w=1) for x in (7, 17)) + path("M12 4 V20 M10 6 L12 4 L14 6", RED, 1.5) + dot(12, 8, 1.4, GOLD)
ICONS["paveCutter"] = "".join(circ(x, y, 3, c=RED, w=1.3, dash="1.6 1.2") for x, y in [(7, 7), (17, 7), (12, 15.5)]) + "".join(dot(x, y, 0.9, STONE) for x, y in [(7, 7), (17, 7), (12, 15.5)])
ICONS["mirrorCutter"] = line(12, 2, 12, 22, INK, 1, dash="2 1.5") + gem_side(6.5, 9, 7) + gem_side(17.5, 9, 7) + path("M3 9 V15 L6.5 20 L10 15 V9", RED, 1.2, dash="1.6 1.2")
ICONS["cutToRail"] = band(12, 13, 9, 7, 2.6) + line(2, 9, 22, 9, RED, 1.6, dash="2.2 1.4") + path("M2 9 H22 V3 H2 Z", RED, 0.1, fill=RED, fo=0.15)

# ---------------------------------------------------------------- transform
ICONS["transform"] = arrow(12, 12, 12, 3, INK, 1.5, 2.4) + arrow(12, 12, 21, 12, INK, 1.5, 2.4) + arrow(12, 12, 4.5, 18.5, INK, 1.5, 2.4) + circ(12, 12, 2, c=GOLD, fill=GOLD, fo=0.6)
ICONS["resetxf"] = path("M5 12 A7 7 0 1 0 8 6.3", INK, 1.5) + path("M4 4 L8 6.3 L5.5 10", INK, 1.5) + circ(12, 12, 2, c=GOLD, fill=GOLD, fo=0.6)
ICONS["mirror"] = line(12, 2, 12, 22, INK, 1, dash="2 1.5") + path("M10 6 L4 12 L10 18 Z", GOLD, 1.5, fill=GOLD, fo=0.3) + path("M14 6 L20 12 L14 18 Z", GOLD, 1.5, o=0.6, dash="1.8 1.3")
ICONS["polarArray"] = dot(12, 12, 1.3) + "".join(circ(12 + 7 * math.cos(a), 12 + 7 * math.sin(a), 2, c=GOLD, fill=GOLD, fo=0.35) for a in [i * math.pi / 3 for i in range(6)])
ICONS["linearArray"] = "".join(circ(4.5 + i * 5, 12, 2.3, c=GOLD, fill=GOLD, fo=0.35) for i in range(4)) + arrow(3, 18, 21, 18, INK, 1, 1.8)
ICONS["bend"] = path("M3 9 H21 V13 H3 Z", INK, 1, o=0.45, dash="1.6 1.3") + path("M3 17 Q12 3 21 17 L19 18.5 Q12 7 5 18.5 Z", GOLD, 1.5, fill=GOLD, fo=0.25)
ICONS["twist"] = path("M8 3 C16 7 8 11 16 15 C8 19 16 21 16 21", GOLD, 1.8) + path("M16 3 C8 7 16 11 8 15 C16 19 8 21 8 21", GOLD, 1.8, o=0.55)
ICONS["taper"] = poly([(9, 3), (15, 3), (19, 21), (5, 21)], GOLD, fill=GOLD, fo=0.22) + poly([(7, 3), (17, 3), (17, 21), (7, 21)], INK, 1, o=0.45, dash="1.6 1.3")
ICONS["shear"] = poly([(5, 20), (13, 20), (13, 4), (5, 4)], INK, 1, o=0.45, dash="1.6 1.3") + poly([(5, 20), (13, 20), (19, 4), (11, 4)], GOLD, fill=GOLD, fo=0.22)
ICONS["flowCurve"] = line(3, 20, 21, 20, INK, 1) + "".join(dot(4 + i * 4, 20, 1, INK) for i in range(5)) + curve("M3 13 C8 3 16 3 21 13", INK, 1) + "".join(circ(x, y, 1.6, c=GOLD, fill=GOLD, fo=0.5) for x, y in [(4, 11.2), (8, 6.6), (12, 5.6), (16, 6.6), (20, 11.2)])
ICONS["smartFlow"] = circ(12, 20, 9, c=INK, w=1, o=0.6) + path("M5 13 Q12 7 19 13 L18 15 Q12 10 6 15 Z", GOLD, 1.4, fill=GOLD, fo=0.3) + arrow(12, 2, 12, 7.5, INK, 1, 1.8)
ICONS["pushPull"] = poly([(2, 18), (22, 18), (19, 13), (5, 13)], GOLD, 1.2, fill=GOLD, fo=0.15) + path("M8 15.5 Q12 6 16 15.5", GOLD, 1.8) + arrow(12, 13, 12, 3, INK, 1.4, 2.2)
ICONS["centerObjects"] = line(12, 2, 12, 22, INK, 1, dash="2 1.5") + line(2, 12, 22, 12, INK, 1, dash="2 1.5") + circ(12, 12, 4, c=GOLD, fill=GOLD, fo=0.35) + arrow(19, 19, 15.5, 15.5, INK, 1.2, 2)

# ---------------------------------------------------------------- mesh
ICONS["meshRepair"] = poly([(4, 18), (12, 4), (20, 18)], INK, 1.3) + line(8, 11, 16, 11, INK, 1.3) + line(12, 4, 12, 18, INK, 1, o=0.5) + path("M13 16 L16 19 L21 13", GOLD, 2)
ICONS["meshReduce"] = poly([(3, 18), (12, 3), (21, 18)], GOLD, 1.5, fill=GOLD, fo=0.15) + path("M7.5 10.5 L16.5 10.5 L12 18 Z", INK, 1, o=0.45) + arrow(21, 5, 16.5, 9.5, INK, 1.2, 1.8)
ICONS["meshSmooth"] = path("M4 15 L8 7 L13 11 L17 5 L20 13", INK, 1, o=0.5, dash="1.6 1.2") + curve("M4 15 C6 7 10 8 13 10 S18 4 20 13", GOLD, 2)
ICONS["meshCheck"] = poly([(12, 3), (20, 8), (20, 16), (12, 21), (4, 16), (4, 8)], INK, 1.3) + path("M8 12 L11 15 L16.5 9", GOLD, 2)

# ---------------------------------------------------------------- analyze and dimension
ICONS["measure"] = line(4, 18, 20, 6, GOLD, 1.6) + dot(4, 18, 1.6, GOLD) + dot(20, 6, 1.6, GOLD) + path("M5 21 L21 9", INK, 1, o=0.6)
ICONS["angle"] = path("M4 20 H20 M4 20 L16 6", INK, 1.6) + path("M11 20 A7 7 0 0 0 9.3 14.6", GOLD, 1.6)
ICONS["length"] = curve(S_CURVE, GOLD, 1.8) + path("M3 21 H21 M3 19 V23 M21 19 V23", INK, 1)
ICONS["areaVolume"] = poly([(4, 9), (12, 5), (20, 9), (20, 17), (12, 21), (4, 17)], GOLD, 1.4, fill=GOLD, fo=0.22) + path("M4 9 L12 13 L20 9 M12 13 V21", GOLD, 1.1)
ICONS["thickness"] = path("M3 7 H21 M3 17 H21", GOLD, 2) + arrow(12, 12, 12, 8, INK, 1.2, 1.8) + arrow(12, 12, 12, 16, INK, 1.2, 1.8)
ICONS["thicknessMap"] = band(12, 12, 9, 7, 3, GOLD) + circ(6, 15, 1.8, c="#ff5a4e", fill="#ff5a4e", fo=0.8) + circ(18, 9, 1.8, c="#5ae07a", fill="#5ae07a", fo=0.8)
ICONS["clash"] = gem_top(9, 12, 5) + gem_top(15, 12, 5) + path("M12 9 V15", RED, 2)
ICONS["production"] = path("M6 3 H18 V21 H6 Z", INK, 1.3) + path("M9 3 V5 H15 V3", INK, 1.3) + path("M9 10 L10.5 11.5 L13 9 M9 15.5 L10.5 17 L13 14.5", GOLD, 1.5) + path("M15 10.5 H16.5 M15 16 H16.5", INK, 1.2)
ICONS["metalWeights"] = path("M5 20 L7 9 H17 L19 20 Z", GOLD, 1.5, fill=GOLD, fo=0.25) + circ(12, 6, 2.5, c=GOLD) + path("M10 15 H14", INK, 1.4)
ICONS["techReport"] = path("M5 3 H15 L19 7 V21 H5 Z", INK, 1.3) + band(11, 10, 3.5, 3, 1.2) + path("M8 16 H16 M8 18.5 H13", INK, 1.2)
ICONS["dimLinear"] = path("M4 6 V14 M20 6 V14", INK, 1.2) + arrow(12, 10, 4.5, 10, GOLD, 1.4, 2) + arrow(12, 10, 19.5, 10, GOLD, 1.4, 2) + path("M8 18 H16", INK, 1.2)
ICONS["dimAngle"] = path("M4 20 H20 M4 20 L15 5", INK, 1.2) + path("M14 20 A10 10 0 0 0 10 12", GOLD, 1.4) + arrow(11.5, 13.6, 10, 12, GOLD, 1.4, 1.8)
ICONS["dimRadius"] = circ(12, 12, 8, c=INK, w=1.2) + dot(12, 12, 1.2) + arrow(12, 12, 17.6, 6.4, GOLD, 1.4, 2) + path("M14 13 H19", INK, 1)
ICONS["dimDiameter"] = circ(12, 12, 8, c=INK, w=1.2) + arrow(12, 12, 6.4, 17.6, GOLD, 1.4, 2) + arrow(12, 12, 17.6, 6.4, GOLD, 1.4, 2)
ICONS["dimText"] = path("M4 5 H20 V15 H11 L7 19 V15 H4 Z", INK, 1.3) + path("M8 9 H16 M8 12 H13", GOLD, 1.4)


def write_all():
    os.makedirs(OUT, exist_ok=True)
    for key, body in ICONS.items():
        svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24" fill="none" '
               'stroke-linecap="round" stroke-linejoin="round">' + body + "</svg>\n")
        with open(os.path.join(OUT, f"cmd-{key}.svg"), "w") as fh:
            fh.write(svg)
    print(f"{len(ICONS)} command icons written to {os.path.normpath(OUT)}")


if __name__ == "__main__":
    write_all()
