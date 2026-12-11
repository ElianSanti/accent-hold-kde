# Accent Hold para KDE _(accent-hold-kde)_

Mantén pulsada una letra para escribir acentos en KDE Plasma (Wayland). Adaptación de Accent Hold para fcitx5.

Mantén pulsada `e` y aparecen `é è ê ë ē ė ę`. Eliges con `1`–`9`, con las
flechas y `Enter`, o con un clic. Si solo pulsas la letra, se escribe normal.

- [Contexto](#contexto)
- [Instalación](#instalación)
- [Uso](#uso)
- [Configuración](#configuración)
- [Desinstalar](#desinstalar)
- [Mantenedor](#mantenedor)
- [Agradecimientos](#agradecimientos)
- [Licencia](#licencia)

## Contexto

[Accent Hold](https://github.com/d101c/accent-hold) es una extensión de GNOME
Shell. Este proyecto replica sus reglas en Plasma como módulo de **fcitx5**,
el método de entrada que KDE integra en Wayland. Los detalles de la
adaptación están en [docs/DETALLES.md](docs/DETALLES.md).

## Instalación

### Requisitos

- KDE Plasma 6 en una sesión **Wayland**.
- Una distribución con `apt` y Plasma 6, como Ubuntu 25.04 o posterior o
  Debian 13. Probado en Ubuntu 26.04 con Plasma 6.6.
- fcitx5 5.1 o posterior. El script lo instala.
- Que no haya otro método de entrada activo, como IBus.

### Instalación rápida

```bash
git clone https://github.com/ElianSanti/accent-hold-kde.git
cd accent-hold-kde
./install.sh
```

El script pide `sudo` para `apt` y para copiar el módulo al sistema. Hace lo
siguiente:
1. Instala fcitx5 y las dependencias de compilación.
2. Compila el módulo y ejecuta las pruebas.
3. Lo instala.
4. Activa fcitx5 en KWin.
5. Aplica el tema visual.

No hace falta cerrar sesión.

Para conservar el aspecto por defecto de fcitx5, ejecuta
`./install.sh --no-theme`.

### Instalación manual

```bash
sudo apt install build-essential pkg-config fcitx5 kde-config-fcitx5 \
    fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 fcitx5-frontend-qt5 fcitx5-frontend-qt6 \
    libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev
make && make test
sudo make install
make theme            # opcional
```

Después, en **Configuración del sistema ▸ Teclado ▸ Teclado virtual**, elige
**Fcitx 5** y pulsa **Aplicar**.

## Uso

| Tecla | Acción |
|---|---|
| Mantener una letra (400 ms) | Abre sus variantes |
| `1`–`9` o clic | Elige esa variante |
| `←` `→` / `Tab` y `Enter` | Mueve la selección y la elige |
| `Espacio` | Cierra y escribe un espacio |
| `Esc` | Cierra y deja la letra sin acento |
| `Shift` + letra | Variantes en mayúscula |
| `Ctrl+Super+E` | Abre el selector sin mantener la tecla |

## Configuración

1. Abre el panel de fcitx5. No aparece en el menú de Configuración del
   sistema, así que ábrelo con este comando:
   ```bash
   systemsettings kcm_fcitx5
   ```
2. Pulsa **Configurar complementos…**.
3. Busca **Accent Hold** y pulsa su icono de configuración.

Opciones disponibles:
- Tiempo de pulsación.
- Elegir al soltar la letra.
- El atajo del selector y su retardo.
- El cierre automático.
- Las distribuciones de teclado donde está activo.
- La tabla de caracteres, una línea por letra: `e é è ê ë`.

Los cambios se guardan en `~/.config/fcitx5/conf/accenthold.conf`.

Para cambiar el aspecto (colores, esquinas, tamaño), edita
[`design/theme.py`](design/theme.py) y ejecuta `make theme`. Ejecuta
`make theme` también si cambias el color de acento o el esquema de colores
de KDE.

## Desinstalar

```bash
./install.sh --uninstall
```

## Mantenedor

[@ElianSanti](https://github.com/ElianSanti)

## Agradecimientos

- [Accent Hold](https://github.com/d101c/accent-hold) de d101c (Julien
  Griffit), el diseño y las reglas originales.
- [gnome-accent-hold](https://github.com/manux81/gnome-accent-hold) de
  Manuele Conti, la técnica de mantener pulsada la tecla.

## Licencia

[GPL-2.0-or-later](LICENSE), como el original.
