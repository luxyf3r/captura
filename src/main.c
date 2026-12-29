/* captura: freeze the screen, select, annotate, copy/save, exit. */
#include "app.h"
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <cairo/cairo-xlib.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>

#define WIDTH_MIN 1
#define WIDTH_MAX 60
#define WIDTH_FLASH_S 0.9

double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

Rect rect_norm(Pt a, Pt b)
{
    int x0 = (int)lround(fmin(a.x, b.x)), y0 = (int)lround(fmin(a.y, b.y));
    int x1 = (int)lround(fmax(a.x, b.x)), y1 = (int)lround(fmax(a.y, b.y));
    return (Rect){x0, y0, x1 - x0, y1 - y0};
}

static bool in_rect(Rect r, double x, double y)
{
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static Rect clamp_rect(App *a, Rect r)
{
    if (r.x < 0) { r.w += r.x; r.x = 0; }
    if (r.y < 0) { r.h += r.y; r.y = 0; }
    if (r.x + r.w > a->W) r.w = a->W - r.x;
    if (r.y + r.h > a->H) r.h = a->H - r.y;
    if (r.w < 0) r.w = 0;
    if (r.h < 0) r.h = 0;
    return r;
}

/* The tool in effect: holding Ctrl borrows "move" without changing a->tool. */
Tool tool_now(const App *a)
{
    return a->ctrl && a->has_sel ? T_MOVE : a->tool;
}

/* ---------------- setup ---------------- */

static bool grab_input(App *a)
{
    for (int i = 0; i < 100; i++) {
        int kb = XGrabKeyboard(a->dpy, a->win, True, GrabModeAsync, GrabModeAsync, CurrentTime);
        int pt = XGrabPointer(a->dpy, a->win, True,
                              ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                              GrabModeAsync, GrabModeAsync, None, None, CurrentTime);
        if (kb == GrabSuccess && pt == GrabSuccess) return true;
        if (kb == GrabSuccess) XUngrabKeyboard(a->dpy, CurrentTime);
        if (pt == GrabSuccess) XUngrabPointer(a->dpy, CurrentTime);
        usleep(10000);
    }
    return false;
}

static bool setup(App *a)
{
    XSetLocaleModifiers("");
    a->dpy = XOpenDisplay(NULL);
    if (!a->dpy) {
        fprintf(stderr, "captura: cannot open display\n");
        return false;
    }
    a->scr = DefaultScreen(a->dpy);
    a->root = RootWindow(a->dpy, a->scr);
    a->visual = DefaultVisual(a->dpy, a->scr);
    a->W = DisplayWidth(a->dpy, a->scr);
    a->H = DisplayHeight(a->dpy, a->scr);

    a->shot = freeze_screen(a);
    a->base = cairo_image_surface_create(CAIRO_FORMAT_RGB24, a->W, a->H);
    a->frame = cairo_image_surface_create(CAIRO_FORMAT_RGB24, a->W, a->H);

    XSetWindowAttributes at = {0};
    at.override_redirect = True;
    at.background_pixmap = None;
    at.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask;
    a->win = XCreateWindow(a->dpy, a->root, 0, 0, a->W, a->H, 0, CopyFromParent, InputOutput,
                           a->visual, CWOverrideRedirect | CWBackPixmap | CWEventMask, &at);
    XStoreName(a->dpy, a->win, "Captura");
    a->cur_cross = XCreateFontCursor(a->dpy, XC_crosshair);
    a->cur_hand = XCreateFontCursor(a->dpy, XC_hand2);
    a->cur_move = XCreateFontCursor(a->dpy, XC_fleur);
    static const unsigned shapes[8] = {XC_top_left_corner, XC_top_side, XC_top_right_corner, XC_right_side,
                                       XC_bottom_right_corner, XC_bottom_side, XC_bottom_left_corner, XC_left_side};
    for (int i = 0; i < 8; i++) a->cur_size[i] = XCreateFontCursor(a->dpy, shapes[i]);
    XDefineCursor(a->dpy, a->win, a->cur_cross);
    a->active_cursor = a->cur_cross;

    a->xsurf = cairo_xlib_surface_create(a->dpy, a->win, a->visual, a->W, a->H);
    XMapRaised(a->dpy, a->win);
    XSync(a->dpy, False);
    if (!grab_input(a)) {
        fprintf(stderr, "captura: cannot grab keyboard/pointer\n");
        return false;
    }
    XSetInputFocus(a->dpy, a->win, RevertToParent, CurrentTime);

    a->im = XOpenIM(a->dpy, NULL, NULL, NULL);
    if (a->im)
        a->ic = XCreateIC(a->im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                          XNClientWindow, a->win, XNFocusWindow, a->win, NULL);
    if (a->ic) XSetICFocus(a->ic);

    Window rw, cw;
    int rx, ry, wx, wy;
    unsigned mask;
    if (XQueryPointer(a->dpy, a->root, &rw, &cw, &rx, &ry, &wx, &wy, &mask))
        a->mouse = (Pt){rx, ry};
    a->hover_btn = -1;
    a->palette_hover = -1;
    a->base_dirty = a->dirty = true;
    return true;
}

/* ---------------- rendering ---------------- */

static void render(App *a)
{
    if (a->base_dirty) {
        cairo_t *cr = cairo_create(a->base);
        cairo_set_source_surface(cr, a->shot, 0, 0);
        cairo_paint(cr);
        for (int i = 0; i < a->nshapes; i++) shape_render(cr, a->base, &a->shapes[i], 0, 0);
        cairo_destroy(cr);
        a->base_dirty = false;
    }
    ui_layout(a);
    cairo_t *cr = cairo_create(a->frame);
    cairo_set_source_surface(cr, a->base, 0, 0);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    if (a->drawing || a->editing_text) shape_render(cr, a->frame, &a->cur, 0, 0);

    cairo_rectangle(cr, 0, 0, a->W, a->H);
    if (a->has_sel) cairo_rectangle(cr, a->sel.x, a->sel.y, a->sel.w, a->sel.h);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    cairo_set_source_rgba(cr, 0, 0, 0, a->dim);
    cairo_fill(cr);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);

    ui_draw(a, cr);
    cairo_destroy(cr);

    cr = cairo_create(a->xsurf);
    cairo_set_source_surface(cr, a->frame, 0, 0);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_flush(a->xsurf);
    XFlush(a->dpy);
}

/* ---------------- actions ---------------- */

static void commit_text(App *a)
{
    if (!a->editing_text) return;
    a->editing_text = false;
    if (a->cur.text && *a->cur.text) shapes_push(a, &a->cur);
    else shape_free(&a->cur);
    a->dirty = true;
}

static void set_tool(App *a, Tool t)
{
    commit_text(a);
    a->tool = a->tool == t ? T_NONE : t;
    a->dirty = true;
}

static void hide_overlay(App *a)
{
    XUngrabPointer(a->dpy, CurrentTime);
    XUngrabKeyboard(a->dpy, CurrentTime);
    XUnmapWindow(a->dpy, a->win);
    XSync(a->dpy, False);
}

static void finish(App *a, int action)
{
    commit_text(a);
    if (action == B_CLOSE) {
        a->quit = true;
        return;
    }
    if (!a->has_sel || a->sel.w < 1 || a->sel.h < 1) return;
    hide_overlay(a);
    cairo_surface_t *img = output_render(a);
    char path[1200];
    switch (action) {
    case B_COPY: output_copy(img); break;
    case B_SAVE: output_save(img, path, sizeof path); break;
    case B_OPEN: output_open(img); break;
    case B_PIN: output_pin(a, img); break;
    }
    cairo_surface_destroy(img);
    a->quit = true;
}

static void do_button(App *a, int b)
{
    if (b < TOOL_COUNT) set_tool(a, (Tool)b);
    else if (b == B_UNDO) { commit_text(a); shapes_undo(a); }
    else if (b == B_REDO) { commit_text(a); shapes_redo(a); }
    else finish(a, b);
}

static void change_width(App *a, double d)
{
    a->width = fmin(WIDTH_MAX, fmax(WIDTH_MIN, a->width + d));
    if (a->editing_text) a->cur.width = a->width;
    a->width_flash_until = now_s() + WIDTH_FLASH_S;
    a->dirty = true;
}

static Pt constrain(App *a, Pt from, Pt to)
{
    if (!a->shift) return to;
    double dx = to.x - from.x, dy = to.y - from.y;
    switch (a->cur.tool) {
    case T_LINE:
    case T_ARROW: {
        double ang = round(atan2(dy, dx) / (M_PI / 4)) * (M_PI / 4);
        double len = hypot(dx, dy);
        return (Pt){from.x + cos(ang) * len, from.y + sin(ang) * len};
    }
    case T_RECT: case T_FRECT: case T_CIRCLE: case T_PIXEL: case T_INVERT: {
        double m = fmax(fabs(dx), fabs(dy));
        return (Pt){from.x + copysign(m, dx), from.y + copysign(m, dy)};
    }
    default:
        return to;
    }
}

/* ---------------- input ---------------- */

static void update_cursor(App *a)
{
    Cursor c = a->cur_cross;
    int h;
    if (a->mode == M_SEL_MOVE) c = a->cur_move;
    else if (a->mode == M_SEL_RESIZE) c = a->cur_size[a->handle];
    else if (a->mode != M_IDLE) c = a->cur_cross;
    else if (a->hover_btn >= 0) c = a->cur_hand;
    else if (a->has_sel && a->ctrl) c = a->cur_move;
    else if ((h = ui_handle_hit(a, a->mouse.x, a->mouse.y)) >= 0) c = a->cur_size[h];
    else if (a->has_sel && (a->tool == T_NONE || a->tool == T_MOVE) && in_rect(a->sel, a->mouse.x, a->mouse.y))
        c = a->cur_move;
    if (c != a->active_cursor) {
        XDefineCursor(a->dpy, a->win, c);
        a->active_cursor = c;
    }
}

static void set_ctrl(App *a, bool down)
{
    if (a->ctrl == down) return;
    a->ctrl = down;
    a->dirty = true;    /* the toolbar highlights the tool in effect */
    update_cursor(a);
}

static bool is_ctrl_key(XKeyEvent *e)
{
    KeySym ks = XLookupKeysym(e, 0);
    return ks == XK_Control_L || ks == XK_Control_R;
}

static void on_press(App *a, XButtonEvent *e)
{
    a->mouse = a->press = (Pt){e->x, e->y};
    a->shift = e->state & ShiftMask;
    a->ctrl = e->state & ControlMask;
    if (e->button == 4 || e->button == 5) {
        change_width(a, e->button == 4 ? 1 : -1);
        return;
    }
    if (e->button == 3) {
        a->mode = M_PALETTE;
        a->palette_at = a->mouse;
        a->palette_hover = -1;
        a->dirty = true;
        return;
    }
    if (e->button != 1) return;

    int b = ui_hit(a, e->x, e->y);
    if (b >= 0) {
        do_button(a, b);
        return;
    }
    commit_text(a);
    a->sel_at_press = a->sel;
    int h = ui_handle_hit(a, e->x, e->y);
    if (a->has_sel && a->ctrl) {
        a->mode = M_SEL_MOVE;
    } else if (h >= 0) {
        a->mode = M_SEL_RESIZE;
        a->handle = h;
    } else if (!a->has_sel || a->tool == T_NONE || a->tool == T_MOVE) {
        if (a->has_sel && in_rect(a->sel, e->x, e->y)) {
            a->mode = M_SEL_MOVE;
        } else {
            a->mode = M_SEL_CREATE;
            a->has_sel = true;
            a->sel = (Rect){e->x, e->y, 0, 0};
        }
    } else {
        memset(&a->cur, 0, sizeof a->cur);
        a->cur.tool = a->tool;
        a->cur.color = a->color;
        a->cur.width = a->width;
        shape_add_pt(&a->cur, e->x, e->y);
        if (a->tool == T_TEXT) {
            a->editing_text = true;
            a->cur.text = calloc(1, 1);
        } else if (a->tool == T_COUNTER) {
            a->cur.number = shapes_next_number(a);
            shapes_push(a, &a->cur);
        } else {
            if (a->tool != T_PENCIL && a->tool != T_MARKER) shape_add_pt(&a->cur, e->x, e->y);
            a->drawing = true;
            a->mode = M_DRAW;
        }
    }
    update_cursor(a);
    a->dirty = true;
}

static void on_motion(App *a, XMotionEvent *e)
{
    a->mouse = (Pt){e->x, e->y};
    a->shift = e->state & ShiftMask;
    set_ctrl(a, e->state & ControlMask);
    double dx = e->x - a->press.x, dy = e->y - a->press.y;
    switch (a->mode) {
    case M_SEL_CREATE:
        a->sel = clamp_rect(a, rect_norm(a->press, a->mouse));
        a->dirty = true;
        break;
    case M_SEL_MOVE: {
        Rect s = a->sel_at_press;
        s.x = (int)fmin(fmax(s.x + dx, 0), a->W - s.w);
        s.y = (int)fmin(fmax(s.y + dy, 0), a->H - s.h);
        a->sel = s;
        a->dirty = true;
        break;
    }
    case M_SEL_RESIZE: {
        Rect s = a->sel_at_press;
        double l = s.x, t = s.y, r = s.x + s.w, btm = s.y + s.h;
        int h = a->handle;
        if (h == 0 || h == 6 || h == 7) l += dx;
        if (h == 2 || h == 3 || h == 4) r += dx;
        if (h == 0 || h == 1 || h == 2) t += dy;
        if (h == 4 || h == 5 || h == 6) btm += dy;
        a->sel = clamp_rect(a, rect_norm((Pt){l, t}, (Pt){r, btm}));
        a->dirty = true;
        break;
    }
    case M_DRAW:
        if (a->cur.tool == T_PENCIL || a->cur.tool == T_MARKER) shape_add_pt(&a->cur, e->x, e->y);
        else a->cur.pts[1] = constrain(a, a->cur.pts[0], a->mouse);
        a->dirty = true;
        break;
    case M_PALETTE: {
        int ph = ui_palette_hit(a, e->x, e->y);
        if (ph != a->palette_hover) {
            a->palette_hover = ph;
            a->dirty = true;
        }
        break;
    }
    case M_IDLE: {
        int hb = ui_hit(a, e->x, e->y);
        if (hb != a->hover_btn) {
            a->hover_btn = hb;
            a->dirty = true;
        }
        if (!a->has_sel || now_s() < a->width_flash_until) a->dirty = true;
        break;
    }
    }
    update_cursor(a);
}

static void on_release(App *a, XButtonEvent *e)
{
    if (e->button == 3 && a->mode == M_PALETTE) {
        if (a->palette_hover >= 0) {
            a->color = PALETTE[a->palette_hover];
            if (a->editing_text) a->cur.color = a->color;
        }
        a->mode = M_IDLE;
        a->dirty = true;
        return;
    }
    if (e->button != 1) return;
    if (a->mode == M_SEL_CREATE && (a->sel.w < 3 || a->sel.h < 3)) {
        /* A plain click: keep the previous selection if there was one. */
        a->sel = a->sel_at_press;
        a->has_sel = a->sel.w >= 3 && a->sel.h >= 3;
    }
    if (a->mode == M_DRAW) {
        a->drawing = false;
        Pt p0 = a->cur.pts[0], p1 = a->cur.pts[a->cur.npts - 1];
        bool tiny = a->cur.tool != T_PENCIL && a->cur.tool != T_MARKER &&
                    fabs(p1.x - p0.x) < 2 && fabs(p1.y - p0.y) < 2;
        if (tiny) shape_free(&a->cur);
        else shapes_push(a, &a->cur);
    }
    a->mode = M_IDLE;
    a->hover_btn = ui_hit(a, e->x, e->y);
    update_cursor(a);
    a->dirty = true;
}

static void text_backspace(char *t)
{
    size_t n = strlen(t);
    while (n > 0) {
        n--;
        if (((unsigned char)t[n] & 0xC0) != 0x80) break;
    }
    t[n] = 0;
}

static void text_append(App *a, const char *s, int len)
{
    size_t n = strlen(a->cur.text);
    a->cur.text = realloc(a->cur.text, n + len + 1);
    memcpy(a->cur.text + n, s, len);
    a->cur.text[n + len] = 0;
}

static void on_key(App *a, XKeyEvent *e)
{
    if (is_ctrl_key(e)) {
        set_ctrl(a, true);
        return;
    }
    char buf[64];
    KeySym ks = NoSymbol;
    Status st;
    int len = a->ic ? Xutf8LookupString(a->ic, e, buf, sizeof buf - 1, &ks, &st)
                    : XLookupString(e, buf, sizeof buf - 1, &ks, NULL);
    if (len < 0) len = 0;
    buf[len] = 0;
    bool ctrl = e->state & ControlMask, shift = e->state & ShiftMask;
    KeySym lower = XLookupKeysym(e, 0);

    if (a->editing_text && !ctrl) {
        if (ks == XK_Escape) commit_text(a);
        else if (ks == XK_Return || ks == XK_KP_Enter) text_append(a, "\n", 1);
        else if (ks == XK_BackSpace) text_backspace(a->cur.text);
        else if (len > 0 && (unsigned char)buf[0] >= 0x20 && buf[0] != 0x7f) text_append(a, buf, len);
        a->dirty = true;
        return;
    }
    if (ctrl) {
        commit_text(a);
        switch (lower) {
        case XK_c: finish(a, B_COPY); break;
        case XK_s: finish(a, B_SAVE); break;
        case XK_p: finish(a, B_PIN); break;
        case XK_o: finish(a, B_OPEN); break;
        case XK_z: if (shift) shapes_redo(a); else shapes_undo(a); break;
        case XK_y: shapes_redo(a); break;
        case XK_a:
            a->has_sel = true;
            a->sel = (Rect){0, 0, a->W, a->H};
            break;
        }
        a->dirty = true;
        return;
    }
    if (a->mode == M_PALETTE && ks == XK_Escape) {
        a->mode = M_IDLE;
        a->dirty = true;
        return;
    }
    switch (lower) {
    case XK_Escape: a->quit = true; return;
    case XK_Return: case XK_KP_Enter: finish(a, B_COPY); return;
    case XK_p: set_tool(a, T_PENCIL); return;
    case XK_d: set_tool(a, T_LINE); return;
    case XK_a: set_tool(a, T_ARROW); return;
    case XK_r: set_tool(a, T_RECT); return;
    case XK_f: set_tool(a, T_FRECT); return;
    case XK_c: set_tool(a, T_CIRCLE); return;
    case XK_m: set_tool(a, T_MARKER); return;
    case XK_t: set_tool(a, T_TEXT); return;
    case XK_n: set_tool(a, T_COUNTER); return;
    case XK_b: set_tool(a, T_PIXEL); return;
    case XK_i: set_tool(a, T_INVERT); return;
    case XK_space: set_tool(a, T_MOVE); return;
    case XK_plus: case XK_KP_Add: change_width(a, 1); return;
    case XK_minus: case XK_KP_Subtract: change_width(a, -1); return;
    }
    if (!a->has_sel) return;
    int dx = (lower == XK_Right) - (lower == XK_Left);
    int dy = (lower == XK_Down) - (lower == XK_Up);
    if (!dx && !dy) return;
    Rect s = a->sel;
    if (shift) {
        s.w = s.w + dx >= 1 ? s.w + dx : 1;
        s.h = s.h + dy >= 1 ? s.h + dy : 1;
    } else {
        s.x += dx;
        s.y += dy;
    }
    if (s.x >= 0 && s.y >= 0 && s.x + s.w <= a->W && s.y + s.h <= a->H) a->sel = s;
    a->dirty = true;
}

/* ---------------- main ---------------- */

int main(void)
{
    static App app;
    App *a = &app;
    setlocale(LC_ALL, "");
    setlocale(LC_NUMERIC, "C");   /* config uses '.' decimals in every locale */
    config_load(a);
    if (!setup(a)) return 1;

    int fd = ConnectionNumber(a->dpy);
    while (!a->quit) {
        while (!a->quit && XPending(a->dpy)) {
            XEvent ev;
            XNextEvent(a->dpy, &ev);
            if (XFilterEvent(&ev, None)) continue;
            switch (ev.type) {
            case Expose: a->dirty = true; break;
            case ButtonPress: on_press(a, &ev.xbutton); break;
            case ButtonRelease: on_release(a, &ev.xbutton); break;
            case MotionNotify: on_motion(a, &ev.xmotion); break;
            case KeyPress: on_key(a, &ev.xkey); break;
            case KeyRelease: if (is_ctrl_key(&ev.xkey)) set_ctrl(a, false); break;
            }
        }
        if (a->quit) break;
        if (a->dirty) {
            a->dirty = false;
            render(a);
        }
        double left = a->width_flash_until - now_s();
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(fd, &fds);
        if (left > 0) {
            struct timeval tv = {(long)left, (long)((left - (long)left) * 1e6) + 1000};
            if (select(fd + 1, &fds, NULL, NULL, &tv) == 0) a->dirty = true;
        } else if (!XPending(a->dpy)) {
            select(fd + 1, &fds, NULL, NULL, NULL);
        }
    }
    config_save(a);
    return 0;
}
