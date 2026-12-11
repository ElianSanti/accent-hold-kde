# Accent Hold para KDE Plasma

Mantén pulsada una letra (`e`, `a`, `o`, `n`…) y aparecen sus variantes
(`é è ê ë…`). Elige con `1`–`9`, con las flechas y `Enter`, o con un clic. Si
solo pulsas la letra, se escribe normal.

Es una adaptación de [Accent Hold](https://github.com/d101c/accent-hold) de
d101c (Julien Griffit), una extensión de GNOME Shell. Este proyecto replica
sus reglas en Plasma como módulo de **fcitx5**, el método de entrada que KDE
integra en Wayland.

## Cómo se adaptó

| Accent Hold (GNOME) | Esta adaptación (KDE) |
|---|---|
| Envuelve el método de entrada de GNOME Shell para ver cada tecla antes que IBus | Observa cada tecla en fcitx5 antes que el motor de teclado (`EventWatcherPhase::PreInputMethod`) |
| Ventana propia de St, colocada bajo el cursor de texto | Lista de candidatos de fcitx5; KWin la coloca junto al cursor de texto |
| `delete_surrounding` + `commit`, o un BackSpace si no hay texto circundante | Igual: `deleteSurroundingText` + `commitString`, o BackSpace y commit a los 120 ms |
| Ajustes en GSettings y panel de preferencias propio | Ajustes en el panel de fcitx5 de Configuración del sistema |
| Pegado por portapapeles para apps sin método de entrada (XWayland) | No hace falta: fcitx5 llega a XWayland por XIM |

La máquina de estados (`src/holdmachine.h`) es un port línea a línea de
`extension/holdMachine.js`. `make test` ejecuta sus 42 casos de test,
portados uno a uno, más 5 casos del analizador de la tabla.

### Reglas que se conservan

- Si solo pulsas la letra, se escribe al instante, sin retraso.
- Con 400 ms de pulsación se abren las variantes. La letra ya escrita se
  reemplaza solo al elegir.
- Los dígitos se leen por posición física (`1`–`9` de la fila superior, o del
  teclado numérico), así que funcionan en AZERTY y QWERTZ.
- `Enter` elige la variante resaltada. `Espacio` cierra sin elegir y escribe
  el espacio. `Esc` cierra y conserva la letra.
- `←`/`→`, `↑`/`↓`, `Tab`/`Shift+Tab` y las flechas del teclado numérico
  mueven la selección, con vuelta al principio.
- Cualquier otra tecla cierra y se escribe normal.
- `Shift` da mayúsculas (`E` ofrece `É È Ê…`). `Ctrl`, `Alt` y `Super`
  convierten la letra en un atajo y no abren nada.
- Las repeticiones de la letra mantenida se descartan, así que no sale `eeee`.
- Una tecla tragada (por ejemplo, el dígito elegido) también traga su
  repetición y su liberación.
- Como mucho hay 9 variantes. El borrado cuenta las letras insertadas desde
  que se pulsó.
- La ventana se cierra si cambia el foco, y también a los 6 s como medida de
  seguridad.
- El modo opcional «elegir al soltar» funciona igual que en el original.
- El atajo del selector abre una ventana que pide una letra y luego muestra
  sus variantes.

### Diferencias con el original

- **Atajo por defecto `Ctrl+Super+E`.** En Plasma, `Meta+E` abre Dolphin y
  KWin lo captura antes de que llegue al método de entrada. Se puede cambiar.
- **Nunca actúa en campos de contraseña**, ni cuando el método activo no es
  una distribución de teclado (por ejemplo, Pinyin).
- **No incluye** el panel de preajustes por idioma, la importación y
  exportación JSON ni el icono de la barra superior. fcitx5 ya tiene su
  propio icono en la bandeja.
- **El aspecto de la ventana** depende del tema de fcitx5 (Classic UI): el
  número aparece al lado del carácter, no debajo.

## Instalación (Ubuntu / KDE Plasma en Wayland)

```bash
# 1. fcitx5, sus frontends, el panel de KDE y las cabeceras para compilar
sudo apt install fcitx5 fcitx5-frontend-gtk3 fcitx5-frontend-gtk4 \
    fcitx5-frontend-qt5 fcitx5-frontend-qt6 kde-config-fcitx5 \
    libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev pkg-config

# 2. Compilar, probar e instalar el módulo
make && make test && make e2e
sudo make install
```

3. En **Configuración del sistema ▸ Teclado ▸ Teclado virtual**, elige
   **Fcitx 5** y pulsa Aplicar.
4. Cierra sesión y vuelve a entrar.
5. En **Configuración del sistema ▸ Teclado ▸ Método de entrada**, comprueba
   que tu distribución (por ejemplo, «Teclado - Español») está en la lista.

No definas `GTK_IM_MODULE` ni `QT_IM_MODULE` en Wayland: Plasma no los
necesita.

## Tema visual

`make theme` instala un tema de fcitx5 que sigue los colores de KDE: un panel
translúcido con desenfoque de KWin y esquinas redondeadas, y la variante
elegida con un fondo de acento tenue y contorno. Hay versión oscura y clara,
y cambia sola con el modo del sistema. Los prototipos están en
`design/mockups.html` (se eligió la propuesta B con el tamaño de la C).

fcitx5 solo aplica el acento del sistema a fondos planos, que tienen esquinas
cuadradas. Por eso el color se incrusta en las imágenes. Si cambias el color
de acento o el esquema de colores, vuelve a ejecutar `make theme`.
`make theme-uninstall` lo quita y restaura la configuración anterior de
Classic UI.

## Ajustes

Ve a **Configuración del sistema ▸ Teclado ▸ Método de entrada ▸ Configurar
complementos ▸ Accent Hold**. Los ajustes se guardan en
`~/.config/fcitx5/conf/accenthold.conf`.

- Activar o desactivar la pulsación mantenida, y el tiempo de pulsación
  (400 ms por defecto).
- Elegir al soltar la letra.
- El atajo del selector, su activación y su retardo.
- El cierre automático (6000 ms).
- Las distribuciones donde está activo. Vacío significa todas. Se escriben
  como `keyboard-es` o `es`.
- La tabla de caracteres: una línea por letra, como `e é è ê ë`. También
  sirve para símbolos, como `= ≠ ≈ ≡`. Una tecla de la tabla deja de repetirse
  al mantenerla pulsada, porque así se detecta la pulsación.

## Desinstalar

```bash
sudo make uninstall
```

Luego, en **Teclado virtual**, vuelve a elegir «Ninguno» y cierra sesión. Para
quitar también fcitx5:
`sudo apt remove fcitx5 fcitx5-frontend-* kde-config-fcitx5`.

## Licencia

GPL-2.0-or-later, como el original. La técnica de mantener pulsada la tecla
viene de Accent Hold de d101c, que a su vez la tomó de
[gnome-accent-hold](https://github.com/manux81/gnome-accent-hold) de
Manuele Conti.
