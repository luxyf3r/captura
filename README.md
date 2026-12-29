# Captura

Captura de pantalla con anotaciones para Linux (X11), liviana y sin procesos
en segundo plano. Aprietas el atajo, seleccionas un área, la anotas (flechas,
texto, figuras, pixelado...) y la copias o la guardas. Al terminar, la app se
cierra: **no ocupa memoria mientras no la usas**.

![Captura en acción](docs/demo.png)

- **0 MB en reposo.** No hay demonio: el atajo de teclado la lanza y sale al copiar o guardar.
- **Instantánea.** Un binario en C de ~65 KB que solo usa X11 y Cairo.
- **Las herramientas de siempre:** lápiz, línea, flecha, rectángulo (vacío y relleno),
  círculo, marcador, texto, contador numerado, pixelar, invertir colores, deshacer y rehacer.
- **Medidas en pantalla:** el tamaño de la selección, el ancho y alto de cada figura, y el
  largo y el ángulo de líneas y flechas mientras las dibujas.
- **Fijar en pantalla:** deja la captura flotando encima de todo, para tenerla a la vista.

## Requisitos

- Linux con **X11** (Linux Mint Cinnamon, MATE, Xfce... no funciona en Wayland).
- `xclip` para copiar al portapapeles (`sudo apt install xclip`).
- `notify-send` para el aviso al guardar (ya viene en Mint).

## Instalación

```bash
git clone https://github.com/<tu-usuario>/captura.git
cd captura
```

Para compilar se necesitan las cabeceras de X11 y Cairo. Hay dos caminos:

**Con sudo** (lo normal):

```bash
sudo apt install build-essential libx11-dev libcairo2-dev xclip
make
make install
```

**Sin sudo** (descarga las cabeceras dentro de la carpeta del proyecto, sin instalar nada en el sistema):

```bash
./scripts/fetch-deps.sh
make
make install
```

`make install` deja el programa en `~/.local/bin/captura` y lo agrega al menú de
aplicaciones como **Captura**.

### Atajo de teclado (Cinnamon)

```bash
./scripts/shortcut.sh add Print '<Alt>q'
```

Asigna las teclas que le pases (aquí Impr Pant y Alt+Q). Si alguna la estaba usando la
captura de pantalla propia de Cinnamon, se la quita. Para cambiar las teclas, vuelve a
correrlo con otras.

En otros escritorios, crea un atajo personalizado que ejecute `~/.local/bin/captura`.

## Uso

Selecciona un área arrastrando el mouse. Aparecen las herramientas alrededor; al pasar el
mouse sobre un botón se ve su nombre y su atajo.

| Tecla o acción | Qué hace |
|---|---|
| Arrastrar | Seleccionar un área. Las esquinas y cualquier punto de los bordes cambian su tamaño; sin herramienta, arrastrar dentro la mueve |
| `Ctrl` + arrastrar | Mover la selección sin cambiar de herramienta |
| `P` `D` `A` `R` `F` `C` | Lápiz, línea, flecha, rectángulo, rectángulo relleno, círculo |
| `M` `T` `N` `B` `I` | Marcador, texto, contador, pixelar, invertir colores |
| `Espacio` | Herramienta para mover la selección |
| Clic derecho (mantener) | Rueda de colores: suelta sobre el color que quieras |
| Rueda del mouse, `+` `-` | Grosor (también el tamaño del texto y del contador) |
| `Shift` al dibujar | Líneas a 45°, cuadrados y círculos perfectos |
| Flechas / `Shift`+flechas | Mover / agrandar la selección de a 1 píxel |
| `Ctrl+A` | Seleccionar toda la pantalla |
| `Ctrl+Z`, `Ctrl+Y` | Deshacer, rehacer |
| `Enter` o `Ctrl+C` | Copiar al portapapeles y salir |
| `Ctrl+S` | Guardar en `~/Imágenes/Capturas` y salir |
| `Ctrl+P` | Fijar la captura en pantalla |
| `Ctrl+O` | Abrir la captura con el visor de imágenes |
| `Esc` | Salir sin hacer nada |

**Texto:** haz clic donde quieras escribir. `Enter` agrega otra línea; `Esc` o un clic
en otro lado lo terminan.

**Captura fijada:** se arrastra para moverla, la rueda hace zoom, `Ctrl+C` la copia y
doble clic, clic derecho o `Esc` la cierran.

## Configuración

Captura recuerda el último color, grosor y herramienta en `~/.config/captura/config`.
Ahí también está `dim`, cuánto se oscurece la pantalla fuera de la selección (de `0` a
`1`; por defecto `0.25`).

## Desinstalar

```bash
./scripts/shortcut.sh remove   # quita el atajo de teclado
make uninstall                 # quita el programa y la entrada del menú
rm -rf ~/.config/captura       # (opcional) borra la configuración
```

Si quieres que Impr Pant vuelva a la captura de Cinnamon:

```bash
gsettings reset org.cinnamon.desktop.keybindings.media-keys screenshot
```

## Desarrollo

Cómo está hecho por dentro: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Licencia

MIT. Ver [LICENSE](LICENSE).
