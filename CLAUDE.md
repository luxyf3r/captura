# Captura

App de captura de pantalla con anotaciones para Linux/X11, en C puro (X11 + Cairo), para uso
diario del dueño en Linux Mint Cinnamon. Un atajo (`Impr Pant` o `Alt+Q`) la lanza, congela la
pantalla, se selecciona un área, se anota, se copia o guarda, y **el proceso termina**.

## Principios (no romper)

- **0 MB en reposo**: sin demonio ni proceso residente. Solo sobreviven `xclip` y las capturas fijadas.
- **Instantánea y mínima**: un binario de ~65 KB que depende solo de libX11 y libcairo. No agregar
  librerías ni toolkits (GTK, Qt) sin preguntar.
- Solo X11; Wayland está fuera de alcance.
- Interfaz, README y mensajes al usuario en español; código, comentarios y `docs/ARCHITECTURE.md` en inglés.

## Comandos

```bash
make            # compila ./captura (usa .deps/ si no hay cabeceras del sistema)
make install    # copia a ~/.local/bin/captura, que es LO QUE LANZA EL ATAJO
```

Compilar no basta para que el usuario vea un cambio: hay que correr `make install`.
En esta máquina no hay `-dev` instalados; las cabeceras están en `.deps/` (ignorado por git, se
regenera con `./scripts/fetch-deps.sh`, sin sudo).

## Mapa del código (`src/`)

| Archivo | Qué hay |
|---|---|
| `app.h` | Todos los tipos (`App`, `Shape`, enums `Tool`, `Button`, `Mode`) y los prototipos |
| `main.c` | `setup`, `render`, acciones, entrada (`on_press`, `on_motion`, `on_release`, `on_key`), bucle principal |
| `freeze.c` | La foto de la pantalla y el truco para juegos en pantalla completa exclusiva |
| `ui.c` | Posición de botones, íconos vectoriales, tiradores y aristas (`ui_handle_hit`), rueda de colores, etiquetas |
| `shapes.c` | Anotaciones: guardar, deshacer/rehacer, dibujar cada figura, medidas |
| `output.c` | Imagen final, `xclip`, guardar, abrir, ventana fijada (proceso aparte) |
| `config.c` | `~/.config/captura/config` (color, grosor, herramienta, `dim`) |

Flujo: `config_load` → `setup` (congela, crea la ventana, toma teclado y mouse) → bucle (eventos →
`dirty` → `render`) → `finish(acción)` → `config_save` → salir.

Detalle de superficies, renderizado y trampas conocidas: `docs/ARCHITECTURE.md`.

## Cómo hacer cambios típicos

- **Herramienta nueva**: agregarla al enum `Tool` (antes de `T_MOVE`), `TIPS` y `draw_icon` en `ui.c`,
  `shape_render` en `shapes.c`, y su tecla en `on_key`. El número de herramienta se guarda en la
  config: cambiar el orden del enum cambia lo que recuerda.
- **Interacción nueva con el mouse**: es un `Mode` que se inicia en `on_press`, avanza en `on_motion`
  y termina en `on_release`. Agregar también su cursor en `update_cursor`.
- **Herramienta en efecto**: usar `tool_now(a)`, no `a->tool`, para mostrar lo que hará el próximo
  arrastre. `Ctrl` mantenido presta "mover" sin modificar `a->tool`.
- Si cambian teclas o gestos, actualizar la tabla de `README.md` y el texto de `TIPS`.

## Decisiones que no son obvias

- **Orden al presionar el mouse**: botones → `Ctrl` (mover) → tiradores y aristas → herramienta. Las
  aristas se agarran a ±5 px (`EDGE_TOL`); subirlo le quita espacio para dibujar junto al borde.
- **Franjas negras en juegos** (diciembre 2026): un juego en pantalla completa *exclusiva* evita el
  compositor, y leer la pantalla compite con el juego dibujando. `freeze.c` pone una ventana
  invisible de 1×1 encima, que obliga al compositor a retomar el control, y espera `SETTLE_MS`.
  Medido con Godot en exclusiva: 12 de 88 capturas malas antes, 0 de 88 después. Copiar primero a un
  pixmap en la GPU **no** lo arregla (8 de 60 malas).

## Probar

No hay suite de pruebas. Lo que funciona:

- **Interfaz**: servidor X anidado (`Xephyr :77 -screen 1200x800 -ac`; aquí no hay Xvfb), eventos con
  python-xlib (`Xlib.ext.xtest`) y verificación del PNG con `xclip -o` en ese display. Un fondo donde
  cada píxel codifica su posición permite comprobar el área exacta.
- Usar siempre un `XDG_CONFIG_HOME` temporal para no pisar la configuración real.
- **Franjas**: solo se reproducen en el display real, con NVIDIA, Cinnamon y una ventana con
  `_NET_WM_BYPASS_COMPOSITOR = 1`. Avisar antes, porque ocupa la pantalla.
- En el display real no simular `Esc`: si Captura no tomó el teclado, llega a la terminal.
