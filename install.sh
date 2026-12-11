#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Quick install of Accent Hold for KDE Plasma (Ubuntu / Debian, Wayland).
#
#   ./install.sh               install dependencies, build, test, install,
#                              enable fcitx5 in KWin and apply the theme
#   ./install.sh --no-theme    same, keep the current fcitx5 look
#   ./install.sh --uninstall   remove the module and the theme
#
# Run it as your normal user: it calls sudo only for apt and `make install`.
set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")"

FCITX_DESKTOP=/usr/share/applications/org.fcitx.Fcitx5.desktop
PACKAGES=(
    build-essential pkg-config python3
    fcitx5 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4
    fcitx5-frontend-qt5 fcitx5-frontend-qt6 kde-config-fcitx5
    libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev
)

step() { printf '\n\033[1;34m==>\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33mWarning:\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31mError:\033[0m %s\n' "$*" >&2; exit 1; }

kwin_im() {
    local P=org.freedesktop.DBus.Properties
    qdbus6 org.kde.KWin /VirtualKeyboard $P.Set \
        org.kde.kwin.VirtualKeyboard enabled "$1" >/dev/null 2>&1
}

# Have KWin start a fresh fcitx5 so it loads the new module (fcitx5 cannot
# restart itself when KWin launched it).
restart_fcitx() {
    if ! command -v qdbus6 >/dev/null || [[ "${XDG_SESSION_TYPE:-}" != wayland ]]; then
        warn "Log out and back in to load the changes."
        return
    fi
    kwin_im false || true
    sleep 1
    kwin_im true || true
    for _ in $(seq 20); do
        qdbus6 org.fcitx.Fcitx5 /controller >/dev/null 2>&1 && return
        sleep 0.5
    done
    warn "fcitx5 did not start; log out and back in."
}

[[ $EUID -ne 0 ]] || die "Run it without sudo: ./install.sh"

if [[ "${1:-}" == "--uninstall" ]]; then
    step "Removing the theme"
    python3 design/theme.py --uninstall || true
    step "Removing the module (sudo)"
    sudo make uninstall
    restart_fcitx
    echo
    echo "Done. fcitx5 is still installed; to remove it:"
    echo "  sudo apt remove fcitx5 fcitx5-frontend-* kde-config-fcitx5"
    exit 0
fi

command -v apt-get >/dev/null || die "This script is for Ubuntu/Debian (apt). See the README for other distributions."
[[ "${XDG_SESSION_TYPE:-}" == wayland ]] || warn "This is not a Wayland session; the module is meant for Plasma on Wayland."
[[ "${XDG_CURRENT_DESKTOP:-}" == *KDE* ]] || warn "This is not KDE Plasma."

step "Installing dependencies (sudo)"
sudo apt-get install -y "${PACKAGES[@]}"

step "Building and testing"
make
make test
make e2e

step "Installing the module (sudo)"
sudo make install

step "Setting fcitx5 as the KWin input method"
current=$(kreadconfig6 --file kwinrc --group Wayland --key InputMethod 2>/dev/null || true)
if [[ "$current" != "$FCITX_DESKTOP" ]]; then
    [[ -z "$current" ]] || warn "Replacing the previous input method: $current"
    kwriteconfig6 --file kwinrc --group Wayland --key InputMethod "$FCITX_DESKTOP"
    qdbus6 org.kde.KWin /KWin reconfigure >/dev/null 2>&1 || true
fi
restart_fcitx

if [[ "${1:-}" != "--no-theme" ]]; then
    step "Applying the theme (KDE colors)"
    python3 design/theme.py
fi

cat <<'EOF'

Done. Hold a letter such as "e" in any text field.
Settings: systemsettings kcm_fcitx5 → Configure addons… → Accent Hold
EOF
