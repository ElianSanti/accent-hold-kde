# Accent Hold for KDE _(accent-hold-kde)_

Hold a letter to type accented characters in KDE Plasma (Wayland). A port of Accent Hold to fcitx5.

Hold `e` and `é è ê ë ē ė ę` appear. Pick one with `1`–`9`, with the arrows
and `Enter`, or with a click. A quick tap types the plain letter.

- [Background](#background)
- [Install](#install)
- [Usage](#usage)
- [Configuration](#configuration)
- [Uninstall](#uninstall)
- [Maintainer](#maintainer)
- [Thanks](#thanks)
- [License](#license)

## Background

[Accent Hold](https://github.com/d101c/accent-hold) is a GNOME Shell
extension. This project brings the same rules to Plasma as a **fcitx5**
module, fcitx5 being the input method KDE integrates on Wayland. How the
port works is described in [docs/DETAILS.md](docs/DETAILS.md).

## Install

### Requirements

- KDE Plasma 6 in a **Wayland** session.
- A distribution with `apt` and Plasma 6, such as Ubuntu 25.04 or later or
  Debian 13. Tested on Ubuntu 26.04 with Plasma 6.6.
- fcitx5 5.1 or later. The install script installs it.
- No other input method running, such as IBus.

### Quick install

```bash
git clone https://github.com/ElianSanti/accent-hold-kde.git
cd accent-hold-kde
./install.sh
```

The script asks for `sudo` to run `apt` and to copy the module into the
system. It does the following:
1. Installs fcitx5 and the build dependencies.
2. Builds the module and runs the tests.
3. Installs it.
4. Sets fcitx5 as the KWin input method.
5. Applies the visual theme.

You do not need to log out.

To keep the default fcitx5 look, run `./install.sh --no-theme`.

### Manual install

```bash
sudo apt install build-essential pkg-config fcitx5 kde-config-fcitx5 \
    fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-frontend-qt5 fcitx5-frontend-qt6 \
    libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev
make && make test
sudo make install
make theme            # optional
```

Then go to **System Settings ▸ Keyboard ▸ Virtual Keyboard**, select
**Fcitx 5** and click **Apply**.

## Usage

| Key | Action |
|---|---|
| Hold a letter (400 ms) | Opens its variants |
| `1`–`9` or click | Picks that variant |
| `←` `→` / `Tab`, then `Enter` | Moves the selection and picks it |
| `Space` | Closes and types a space |
| `Esc` | Closes and keeps the plain letter |
| `Shift` + letter | Uppercase variants |
| `Ctrl+Super+E` | Opens the picker without holding a key |

## Configuration

1. Open the fcitx5 settings panel. It is not listed in the System Settings
   menu, so open it with this command:
   ```bash
   systemsettings kcm_fcitx5
   ```
2. Click **Configure addons…**.
3. Find **Accent Hold** and click its settings button.

Available options:
- Hold time.
- Pick on release.
- The picker shortcut and its delay.
- The automatic close delay.
- The keyboard layouts where it is active.
- The character table, one line per letter: `e é è ê ë`.

Settings are saved in `~/.config/fcitx5/conf/accenthold.conf`.

To change the look (colors, corners, size), edit
[`design/theme.py`](design/theme.py) and run `make theme`. Also run
`make theme` after you change the KDE accent color or color scheme.

## Uninstall

```bash
./install.sh --uninstall
```

## Maintainer

[@ElianSanti](https://github.com/ElianSanti)

## Thanks

- [Accent Hold](https://github.com/d101c/accent-hold) by d101c (Julien
  Griffit), for the original design and rules.
- [gnome-accent-hold](https://github.com/manux81/gnome-accent-hold) by
  Manuele Conti, for the press-and-hold technique.

## License

[GPL-2.0-or-later](LICENSE), like the original.
