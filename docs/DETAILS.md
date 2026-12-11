# Technical details

How [Accent Hold](https://github.com/d101c/accent-hold) was ported from GNOME
to KDE Plasma, which rules it keeps and what changes. Installation and
configuration are in the [README](../README.md).

## How the port works

| Accent Hold (GNOME) | This port (KDE) |
|---|---|
| Wraps the GNOME Shell input method to see each key before IBus | Watches each key in fcitx5 before the keyboard engine (`EventWatcherPhase::PreInputMethod`) |
| Its own St popup, placed below the text cursor | The fcitx5 candidate list; KWin places it next to the text cursor |
| `delete_surrounding` + `commit`, or one BackSpace without surrounding text | The same: `deleteSurroundingText` + `commitString`, or BackSpace and a commit after 120 ms |
| Settings in GSettings and its own preferences window | Settings in the fcitx5 panel of System Settings |
| Clipboard paste for applications without an input method (XWayland) | Not needed: fcitx5 reaches XWayland through XIM |

The state machine (`src/holdmachine.h`) is a line-by-line port of
`extension/holdMachine.js`. `make test` runs its 42 test cases, ported one by
one, plus 5 cases for the table parser. `make e2e` loads the module into a
real, isolated fcitx5 instance and checks 38 scenarios against a simulated
application.

### Rules kept from the original

- A quick tap types the letter at once, with no delay.
- Holding for 400 ms opens the variants. The letter already typed is only
  replaced when you pick one.
- Digits are read by physical position (`1`–`9` on the top row, or the
  keypad), so they work on AZERTY and QWERTZ.
- `Enter` picks the highlighted variant. `Space` closes without picking and
  types the space. `Esc` closes and keeps the letter.
- `←`/`→`, `↑`/`↓`, `Tab`/`Shift+Tab` and the keypad arrows move the
  selection, wrapping around.
- Any other key closes the popup and is typed normally.
- `Shift` gives uppercase (`E` offers `É È Ê…`). `Ctrl`, `Alt` and `Super`
  make the letter a shortcut, and nothing opens.
- Repeats of the held letter are dropped, so `eeee` never appears.
- A swallowed key (for example, the chosen digit) also swallows its repeats
  and its release.
- At most 9 variants are shown. The deletion counts the letters inserted
  since the key was pressed.
- The popup closes when the focus changes, and after 6 s as a failsafe.
- The optional "pick on release" mode works as in the original.
- The picker shortcut opens a popup that asks for a letter, then shows its
  variants.

### Differences from the original

- **Default shortcut `Ctrl+Super+E`.** In Plasma, `Meta+E` opens Dolphin and
  KWin grabs it before it reaches the input method. It can be changed.
- **It never acts in password fields**, nor when the active input method is
  not a keyboard layout (for example, Pinyin).
- **Not included:** the per-language presets, JSON import and export, and the
  top bar icon. fcitx5 already has its own tray icon.
- **The popup look** depends on the fcitx5 theme (Classic UI): the number is
  shown next to the character, not below it.

## Visual theme

`make theme` installs a fcitx5 theme that follows the KDE colors: a
translucent panel with KWin blur and rounded corners, and the selected
variant drawn with a faint accent background and an outline. There is a dark
and a light version, and the theme switches with the system mode. The
prototypes are in [`design/mockups.html`](../design/mockups.html); proposal B
was chosen, at the size of proposal C.

fcitx5 only applies the system accent color to flat backgrounds, which have
square corners. That is why the color is baked into the images. Run
`make theme` again after you change the accent color or the color scheme.
`make theme-uninstall` removes the theme and restores the previous Classic UI
configuration.
