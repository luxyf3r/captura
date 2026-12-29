/* captura: on-demand screenshot annotator (X11 + Cairo).
 * Launched by a hotkey, lives only while the user edits, then exits. */
#ifndef CAPTURA_APP_H
#define CAPTURA_APP_H

#include <X11/Xlib.h>
#include <cairo/cairo.h>
#include <stdbool.h>

typedef enum {
    T_PENCIL, T_LINE, T_ARROW, T_RECT, T_FRECT, T_CIRCLE, T_MARKER,
    T_TEXT, T_COUNTER, T_PIXEL, T_INVERT, T_MOVE,
    TOOL_COUNT,
    T_NONE = -1
} Tool;

/* Toolbar buttons: the tools, then the actions. Side buttons live apart. */
typedef enum {
    B_UNDO = TOOL_COUNT, B_REDO, B_COPY, BOTTOM_COUNT,
    B_PIN = BOTTOM_COUNT, B_OPEN, B_CLOSE, B_SAVE, BUTTON_COUNT
} Button;

typedef struct { double x, y; } Pt;
typedef struct { double r, g, b; } Rgb;
typedef struct { int x, y, w, h; } Rect;

typedef struct {
    Tool tool;
    Rgb color;
    double width;
    Pt *pts;
    int npts, cap;
    char *text;          /* T_TEXT, UTF-8 */
    int number;          /* T_COUNTER */
} Shape;

typedef enum {
    M_IDLE, M_SEL_CREATE, M_SEL_MOVE, M_SEL_RESIZE, M_DRAW, M_PALETTE
} Mode;

typedef struct {
    Display *dpy;
    int scr;
    Window root, win;
    Visual *visual;
    int W, H;
    XIM im;
    XIC ic;

    cairo_surface_t *shot;     /* the frozen screen */
    cairo_surface_t *base;     /* shot + committed shapes (cache) */
    cairo_surface_t *frame;    /* what gets presented */
    cairo_surface_t *xsurf;    /* the window */
    bool base_dirty, dirty;

    Shape *shapes;
    int nshapes;       /* live shapes */
    int nhistory;      /* shapes kept for redo (>= nshapes) */
    int capshapes;
    Shape cur;         /* in-progress shape */
    bool drawing, editing_text;

    bool has_sel;
    Rect sel;
    Mode mode;
    int handle;        /* resize handle 0..7 */
    Pt press, mouse;
    Rect sel_at_press;
    bool shift;
    bool ctrl;         /* held: any drag moves the selection, whatever the tool */

    Tool tool;
    Rgb color;
    double width;
    double dim;        /* opacity of the area outside the selection, 0..1 */
    int hover_btn;
    int palette_hover;
    Pt palette_at;
    double width_flash_until;  /* show thickness preview until this time */
    Cursor cur_cross, cur_hand, cur_move, cur_size[8];
    Cursor active_cursor;

    bool quit;
} App;

/* freeze.c */
cairo_surface_t *freeze_screen(App *a);

/* shapes.c */
void shape_free(Shape *s);
void shape_add_pt(Shape *s, double x, double y);
void shapes_push(App *a, Shape *s);
void shapes_undo(App *a);
void shapes_redo(App *a);
int  shapes_next_number(App *a);
void shape_render(cairo_t *cr, cairo_surface_t *target, const Shape *s, double ox, double oy);
void shape_measure_label(const Shape *s, char *buf, int n);
double text_size_for(double width);

/* ui.c */
void ui_layout(App *a);
int  ui_hit(App *a, double x, double y);
int  ui_handle_hit(App *a, double x, double y);
void ui_draw(App *a, cairo_t *cr);
int  ui_palette_hit(App *a, double x, double y);
extern const Rgb PALETTE[];
extern const int PALETTE_N;
const char *ui_tooltip(int btn);

/* output.c */
cairo_surface_t *output_render(App *a);
bool output_copy(cairo_surface_t *img);
bool output_save(cairo_surface_t *img, char *path_out, int n);
void output_open(cairo_surface_t *img);
void output_pin(App *a, cairo_surface_t *img);

/* config.c */
void config_load(App *a);
void config_save(App *a);

double now_s(void);
Tool tool_now(const App *a);
Rect rect_norm(Pt a, Pt b);

#endif
