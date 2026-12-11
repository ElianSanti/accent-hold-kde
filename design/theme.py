#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Accent Hold theme for fcitx5 (Classic UI), design "B, compact size".

Reads the KDE colors (kdeglobals: accent, window background, text) and writes
two fcitx5 themes, accent-hold-dark and accent-hold-light, with rounded SVG
backgrounds, then points Classic UI at them (dark/light follow the system).
fcitx5 only recolors flat backgrounds with the accent, and those have square
corners, so the accent is baked into the images: re-run after changing the
accent color or the color scheme.

    design/theme.py              install / update and reload fcitx5
    design/theme.py --uninstall  remove the themes, restore classicui.conf
"""

import configparser
import os
import shutil
import subprocess
import sys
from pathlib import Path

HOME = Path.home()
CONFIG = Path(os.environ.get("XDG_CONFIG_HOME", HOME / ".config"))
DATA = Path(os.environ.get("XDG_DATA_HOME", HOME / ".local/share"))
THEMES = DATA / "fcitx5" / "themes"
CLASSICUI = CONFIG / "fcitx5" / "conf" / "classicui.conf"
BACKUP = CLASSICUI.with_name("classicui.conf.accent-hold-backup")
NAMES = {"dark": "accent-hold-dark", "light": "accent-hold-light"}

# Geometry, in px at scale 1 (see design/mockups.html, proposal B with the
# size of C).
SHADOW = 8          # transparent border holding the shadow
RADIUS = 10         # panel corners
PAD = 3             # panel edge -> highlight edge
HL_RADIUS = 5       # highlight corners
HL_X, HL_Y = 7, 5   # highlight padding around the label + character
GAP = 2             # between two highlights
FONT = "Noto Sans 13"   # ~17 px characters
LABEL_FACTOR = 60       # number at 60 % of the character (~10 px)

# Fallback palettes (Breeze) for the variant the current scheme is not.
BREEZE = {
    "dark": {"bg": (17, 18, 22), "fg": (252, 253, 253), "dim": (189, 195, 199)},
    "light": {"bg": (247, 248, 250), "fg": (35, 38, 41), "dim": (112, 123, 132)},
}


def kde_colors():
    kg = configparser.ConfigParser(interpolation=None, strict=False)
    kg.optionxform = str
    kg.read(CONFIG / "kdeglobals")

    def rgb(group, key, default):
        try:
            parts = [int(x) for x in kg.get(group, key).split(",")[:3]]
            return tuple(parts) if len(parts) == 3 else default
        except (configparser.Error, ValueError):
            return default

    accent = rgb("General", "AccentColor", None) or rgb(
        "Colors:Selection", "BackgroundNormal", (61, 174, 233))
    bg = rgb("Colors:View", "BackgroundNormal", BREEZE["dark"]["bg"])
    fg = rgb("Colors:View", "ForegroundNormal", BREEZE["dark"]["fg"])
    dim = rgb("Colors:View", "ForegroundInactive", BREEZE["dark"]["dim"])
    return accent, bg, fg, dim


def luminance(c):
    return (0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]) / 255


def hexa(c, alpha=1.0):
    return "#%02x%02x%02x%02x" % (*c, round(alpha * 255))


def svg_rgba(c, alpha=1.0):
    return f"rgb({c[0]},{c[1]},{c[2]})", f"{alpha:.3f}"


def background_svg(bg, dark, mask=False):
    side = 2 * (SHADOW + RADIUS) + 2
    inner = side - 2 * SHADOW
    if mask:
        return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{side}" height="{side}">'
                f'<rect x="{SHADOW}" y="{SHADOW}" width="{inner}" height="{inner}" '
                f'rx="{RADIUS}" fill="#000"/></svg>')
    fill, fill_a = svg_rgba(bg, 0.86 if dark else 0.92)
    border, border_a = svg_rgba((255, 255, 255) if dark else (0, 0, 0),
                                0.08 if dark else 0.10)
    shadow_a = 0.45 if dark else 0.18
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{side}" height="{side}">
  <defs><filter id="s" x="-50%" y="-50%" width="200%" height="200%">
    <feGaussianBlur stdDeviation="3"/></filter></defs>
  <rect x="{SHADOW}" y="{SHADOW + 2}" width="{inner}" height="{inner}" rx="{RADIUS}"
        fill="#000" fill-opacity="{shadow_a}" filter="url(#s)"/>
  <rect x="{SHADOW}" y="{SHADOW}" width="{inner}" height="{inner}" rx="{RADIUS}"
        fill="#000" fill-opacity="0"/>
  <rect x="{SHADOW + 0.5}" y="{SHADOW + 0.5}" width="{inner - 1}" height="{inner - 1}"
        rx="{RADIUS - 0.5}" fill="{fill}" fill-opacity="{fill_a}"
        stroke="{border}" stroke-opacity="{border_a}" stroke-width="1"/>
</svg>
'''


def highlight_svg(accent, dark):
    # The image is sliced with the highlight margins, so it must be at least
    # that big in each direction (plus 2 px for the stretched middle).
    w, h = 2 * HL_X + 2, 2 * HL_Y + 2
    fill, _ = svg_rgba(accent)
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}">
  <rect x="0.5" y="0.5" width="{w - 1}" height="{h - 1}" rx="{HL_RADIUS - 0.5}"
        fill="{fill}" fill-opacity="{0.22 if dark else 0.16}"
        stroke="{fill}" stroke-opacity="0.7" stroke-width="1"/>
</svg>
'''


def theme_conf(variant, accent, bg, fg, dim):
    dark = variant == "dark"
    text_x = (HL_X * 2 + GAP) // 2              # candidate margin, each side
    content_x = SHADOW + PAD + HL_X - text_x    # window edge -> first margin
    content_y = SHADOW + PAD
    bg_slice = SHADOW + RADIUS
    return f"""[Metadata]
Name=Accent Hold ({'oscuro' if dark else 'claro'})
Version=1
Author=Accent Hold para KDE
Description=Diseño B, tamaño compacto. Generado desde los colores de KDE.
ScaleWithDPI=True

[InputPanel]
NormalColor={hexa(fg)}
HighlightCandidateColor={hexa(fg)}
CandidateLabelColor={hexa(dim, 0.85)}
HighlightCandidateLabelColor={hexa(accent)}
HighlightColor={hexa(fg)}
HighlightBackgroundColor={hexa(accent, 0.35)}
LabelTextSizeFactor={LABEL_FACTOR}
EnableBlur=True
BlurMask=mask.svg
FullWidthHighlight=False
PageButtonAlignment=Last Candidate

[InputPanel/Background]
Image=background.svg

[InputPanel/Background/Margin]
Left={bg_slice}
Right={bg_slice}
Top={bg_slice}
Bottom={bg_slice}

[InputPanel/BlurMargin]
Left={SHADOW}
Right={SHADOW}
Top={SHADOW}
Bottom={SHADOW}

[InputPanel/ShadowMargin]
Left={SHADOW}
Right={SHADOW}
Top={SHADOW}
Bottom={SHADOW}

[InputPanel/ContentMargin]
Left={content_x}
Right={content_x}
Top={content_y}
Bottom={content_y}

[InputPanel/TextMargin]
Left={text_x}
Right={text_x}
Top={HL_Y}
Bottom={HL_Y}

[InputPanel/Highlight]
Image=highlight.svg

[InputPanel/Highlight/Margin]
Left={HL_X}
Right={HL_X}
Top={HL_Y}
Bottom={HL_Y}

[Menu]
NormalColor={hexa(fg)}
HighlightCandidateColor={hexa(fg)}
Spacing=0

[Menu/Background]
Color={hexa(bg)}
BorderColor={hexa((255, 255, 255) if dark else (0, 0, 0), 0.08 if dark else 0.10)}
BorderWidth=1

[Menu/Highlight]
Color={hexa(accent, 0.22 if dark else 0.16)}

[Menu/Separator]
Color={hexa(dim, 0.25)}

[Menu/ContentMargin]
Left=4
Right=4
Top=4
Bottom=4

[Menu/TextMargin]
Left=8
Right=8
Top=5
Bottom=5
"""


def write_theme(variant, accent, bg, fg, dim):
    dark = variant == "dark"
    out = THEMES / NAMES[variant]
    out.mkdir(parents=True, exist_ok=True)
    (out / "theme.conf").write_text(theme_conf(variant, accent, bg, fg, dim))
    (out / "background.svg").write_text(background_svg(bg, dark))
    (out / "mask.svg").write_text(background_svg(bg, dark, mask=True))
    (out / "highlight.svg").write_text(highlight_svg(accent, dark))
    return out


def set_classicui(values):
    """Set keys of classicui.conf (top level, no section), keep the others."""
    lines = CLASSICUI.read_text().splitlines() if CLASSICUI.exists() else []
    seen = set()
    for i, line in enumerate(lines):
        if line.startswith("["):
            break
        key = line.split("=", 1)[0].strip()
        if key in values:
            lines[i] = f"{key}={values[key]}"
            seen.add(key)
    head = [f"{k}={v}" for k, v in values.items() if k not in seen]
    CLASSICUI.parent.mkdir(parents=True, exist_ok=True)
    CLASSICUI.write_text("\n".join(head + lines) + "\n")


def reload_fcitx():
    # `fcitx5-remote -r` only reloads the global config, not the addons:
    # ask fcitx5 to reload Classic UI itself.
    cmd = ["gdbus", "call", "--session", "--dest", "org.fcitx.Fcitx5",
           "--object-path", "/controller", "--method",
           "org.fcitx.Fcitx.Controller1.ReloadAddonConfig", "classicui"]
    try:
        ok = subprocess.run(cmd, capture_output=True, timeout=5).returncode == 0
    except (OSError, subprocess.TimeoutExpired):
        ok = False
    if not ok:
        print("No se pudo recargar fcitx5; reinícialo con: fcitx5 -r -d")


def install():
    accent, bg, fg, dim = kde_colors()
    current = "dark" if luminance(bg) < 0.5 else "light"
    for variant in ("dark", "light"):
        if variant == current:
            colors = (bg, fg, dim)
        else:
            colors = (BREEZE[variant]["bg"], BREEZE[variant]["fg"],
                      BREEZE[variant]["dim"])
        path = write_theme(variant, accent, *colors)
        print(f"{variant:5} {path}")
    if CLASSICUI.exists() and not BACKUP.exists():
        shutil.copy2(CLASSICUI, BACKUP)
    set_classicui({
        "Theme": NAMES["light"],
        "DarkTheme": NAMES["dark"],
        "UseDarkTheme": "True",
        "UseAccentColor": "False",
        "Font": f'"{FONT}"',
    })
    print(f"acento {hexa(accent)[:7]}, esquema actual {current}")
    reload_fcitx()


def uninstall():
    for name in NAMES.values():
        shutil.rmtree(THEMES / name, ignore_errors=True)
    if BACKUP.exists():
        shutil.move(BACKUP, CLASSICUI)
    elif CLASSICUI.exists():
        CLASSICUI.unlink()
    print("Tema quitado; Classic UI vuelve a su configuración anterior.")
    reload_fcitx()


if __name__ == "__main__":
    uninstall() if "--uninstall" in sys.argv[1:] else install()
