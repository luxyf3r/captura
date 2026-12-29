# Architecture

Captura is a single short-lived X11 process. The hotkey launches it; it exits as
soon as the image is copied, saved, opened or pinned. Nothing stays resident
except what must outlive it (the `xclip` clipboard server, a pinned window).

## Flow

1. **Freeze**: the root window is copied into an RGB24 Cairo image (`shot`)
   *before* the overlay is mapped. If a fullscreen app is on top, the compositor
   is first made to take the screen back (see "Fullscreen games" below).
2. **Overlay**: a fullscreen override-redirect window is mapped and the
   keyboard and pointer are grabbed (retried for ~1 s, because the window
   manager may still hold the keyboard while the hotkey is down).
3. **Edit loop**: events are drained, then one frame is rendered if anything
   changed. The loop sleeps in `select()` on the X connection; the only timer
   is the thickness preview fading out.
4. **Output**: the selection is re-rendered at full quality into a fresh
   image (shot crop + annotations) and handed to the chosen action.

## Rendering

Three full-screen image surfaces:

| Surface | Holds | Rebuilt when |
|---|---|---|
| `shot` | the frozen screen | never |
| `base` | `shot` + committed annotations | an annotation is added, undone or redone |
| `frame` | `base` + in-progress shape + dimming + UI | every dirty frame |

`frame` is blitted to the window through a Cairo xlib surface (MIT-SHM when
available). Caching `base` keeps long pencil strokes and many shapes cheap
while dragging.

Pixelate and invert are pixel operations on the *target surface itself*,
so they affect everything drawn beneath them, both on screen and in the
exported image. `shape_render` takes the target and an offset for that reason.

## Files

| File | Responsibility |
|---|---|
| `src/app.h` | shared types (`App`, `Shape`, tools and buttons) |
| `src/main.c` | setup, event loop, input state machine (`Mode`), keyboard shortcuts |
| `src/freeze.c` | the screen copy, and forcing compositing over fullscreen games |
| `src/shapes.c` | annotation storage, undo/redo, drawing every shape, measurement labels |
| `src/ui.c` | button layout (row + column, or rings for small selections), vector icons, handles, colour ring, tooltips |
| `src/output.c` | final render, clipboard (`xclip`), save, open, pin window |
| `src/config.c` | `~/.config/captura/config` |

## Things that are easy to get wrong

- **Locale**: `LC_NUMERIC` is forced to `C`, or the config gets written with
  decimal commas in Spanish locales and read back as 0.
- **Text input** goes through XIM (`Xutf8LookupString`) so dead keys and
  accents work; `XFilterEvent` must see every event first.
- **Clipboard**: X11 selections are served by their owner, so the owner must
  outlive captura. `xclip` forks a small server that holds the PNG until
  something else takes the clipboard.
- **Pin** forks a child that must *not* use the parent's X connection: it
  closes the inherited socket and opens its own display.
- **Fullscreen games**: in exclusive fullscreen (`_NET_WM_BYPASS_COMPOSITOR`) a
  game flips its own buffers to the screen, and reading the root races with its
  drawing: freshly cleared tiles come out as black bands. `freeze.c` maps an
  invisible 1x1 window above it, which makes the compositor redirect the game
  again, and waits `SETTLE_MS`. The pixel stays mapped until exit. A GPU-side
  copy (`XCopyArea` to a pixmap) does not avoid the race.
- **Held Ctrl** borrows the move tool: `tool_now()` is the tool in effect,
  `a->tool` the chosen one, which never changes. The flag is refreshed from
  every mouse event's state, so a missed key release cannot leave it stuck.
- **Undo history**: shapes past `nshapes` up to `nhistory` are the redo stack;
  pushing a new shape frees them.

## Building without sudo

`scripts/fetch-deps.sh` downloads the `-dev` packages with `apt-get download`,
unpacks them into `.deps/root` with `dpkg-deb -x`, and symlinks the system
runtime libraries as `.deps/lib/lib*.so`. The Makefile prefers `pkg-config`
and only falls back to `.deps` when the system headers are missing.

## Testing headless

Everything can be driven inside a virtual X server, without touching the real
screen: run `Xvfb :77` (or `Xephyr :77`, which shows it in a window), start captura with `DISPLAY=:77`, inject mouse and
keys with XTEST (python-xlib `Xlib.ext.xtest`), grab frames with
`import -display :77 -window root`, and read the result with
`xclip -selection clipboard -t image/png -o`.
