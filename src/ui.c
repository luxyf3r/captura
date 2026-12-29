/* Toolbar, side buttons, selection chrome, palette ring and labels. */
#include "app.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define BTN_D 34.0
#define BTN_GAP 6.0
#define HANDLE_R 4.5
#define EDGE_TOL 5.0      /* how far from an edge still grabs it */

static const Rgb ACCENT = {0.45, 0.0, 0.60};
static const Rgb ACCENT_HI = {0.62, 0.20, 0.80};

const Rgb PALETTE[] = {
    {1, 0, 0}, {1, 0.5, 0}, {1, 1, 0}, {0, 1, 0}, {0, 0.85, 1}, {0, 0.35, 1},
    {0.55, 0.15, 1}, {1, 0, 1}, {1, 0.4, 0.7}, {1, 1, 1}, {0.5, 0.5, 0.5}, {0, 0, 0},
};
const int PALETTE_N = sizeof PALETTE / sizeof PALETTE[0];
#define PALETTE_RING 60.0
#define PALETTE_DOT 14.0

static Pt btn_pos[BUTTON_COUNT];   /* centers */
static bool btn_shown;

static const char *TIPS[BUTTON_COUNT] = {
    [T_PENCIL] = "L\xc3\xa1piz  (P)",
    [T_LINE] = "L\xc3\xadnea  (D)",
    [T_ARROW] = "Flecha  (A)",
    [T_RECT] = "Rect\xc3\xa1ngulo  (R)",
    [T_FRECT] = "Rect\xc3\xa1ngulo relleno  (F)",
    [T_CIRCLE] = "C\xc3\xadrculo  (C)",
    [T_MARKER] = "Marcador  (M)",
    [T_TEXT] = "Texto  (T)",
    [T_COUNTER] = "Contador  (N)",
    [T_PIXEL] = "Pixelar  (B)",
    [T_INVERT] = "Invertir colores  (I)",
    [T_MOVE] = "Mover selecci\xc3\xb3n  (Espacio / mantener Ctrl)",
    [B_UNDO] = "Deshacer  (Ctrl+Z)",
    [B_REDO] = "Rehacer  (Ctrl+Y)",
    [B_COPY] = "Copiar  (Ctrl+C / Enter)",
    [B_PIN] = "Fijar en pantalla  (Ctrl+P)",
    [B_OPEN] = "Abrir con el visor  (Ctrl+O)",
    [B_CLOSE] = "Salir  (Esc)",
    [B_SAVE] = "Guardar  (Ctrl+S)",
};

const char *ui_tooltip(int btn) { return btn >= 0 && btn < BUTTON_COUNT ? TIPS[btn] : ""; }

static double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Fill grid cells ring by ring around the selection: bottom row first (left to
 * right), then up the right side, the top row and down the left side. Cells
 * off-screen are skipped. */
static void layout_rings(App *a, double step)
{
    Rect s = a->sel;
    double m = 8;
    int placed = 0;
    for (int k = 0; placed < BUTTON_COUNT && k < 20; k++) {
        double x0 = s.x - m - (k + 1) * step, x1 = s.x + s.w + m + (k + 1) * step;
        double y0 = s.y - m - (k + 1) * step, y1 = s.y + s.h + m + (k + 1) * step;
        int cols = (int)((x1 - x0) / step), rows = (int)((y1 - y0) / step);
        double sx = (x0 + x1) / 2 - cols * step / 2 + step / 2;
        double sy = (y0 + y1) / 2 - rows * step / 2 + step / 2;
        int n = 2 * cols + 2 * (rows - 2);
        for (int i = 0; i < n && placed < BUTTON_COUNT; i++) {
            int c, r;
            if (i < cols) { c = i; r = rows - 1; }
            else if (i < cols + rows - 2) { c = cols - 1; r = rows - 2 - (i - cols); }
            else if (i < 2 * cols + rows - 2) { c = cols - 1 - (i - cols - rows + 2); r = 0; }
            else { c = 0; r = 1 + (i - 2 * cols - rows + 2); }
            Pt p = {sx + c * step, sy + r * step};
            if (p.x - BTN_D / 2 < 0 || p.y - BTN_D / 2 < 0 || p.x + BTN_D / 2 > a->W || p.y + BTN_D / 2 > a->H)
                continue;
            btn_pos[placed++] = p;
        }
    }
}

void ui_layout(App *a)
{
    btn_shown = a->has_sel && a->mode != M_SEL_CREATE;
    if (!btn_shown) return;
    Rect s = a->sel;
    double step = BTN_D + BTN_GAP;
    double row_w = BOTTOM_COUNT * step - BTN_GAP;
    double cx = clampd(s.x + s.w / 2.0, row_w / 2 + 4, a->W - row_w / 2 - 4);
    double y;
    if (s.y + s.h + 10 + BTN_D <= a->H) y = s.y + s.h + 10 + BTN_D / 2;
    else if (s.y - 10 - BTN_D >= 0) y = s.y - 10 - BTN_D / 2;
    else y = s.y + s.h - 10 - BTN_D / 2;
    for (int i = 0; i < BOTTOM_COUNT; i++)
        btn_pos[i] = (Pt){cx - row_w / 2 + BTN_D / 2 + i * step, y};

    int side = BUTTON_COUNT - BOTTOM_COUNT;
    double col_h = side * step - BTN_GAP;
    double x;
    if (s.x + s.w + 10 + BTN_D <= a->W) x = s.x + s.w + 10 + BTN_D / 2;
    else if (s.x - 10 - BTN_D >= 0) x = s.x - 10 - BTN_D / 2;
    else x = s.x + s.w - 10 - BTN_D / 2;
    double cy = clampd(s.y + s.h / 2.0, col_h / 2 + 4, a->H - col_h / 2 - 4);
    for (int i = 0; i < side; i++)
        btn_pos[BOTTOM_COUNT + i] = (Pt){x, cy - col_h / 2 + BTN_D / 2 + i * step};

    /* Small selection: the row and the column collide, so wrap every button
     * in rings around the selection instead. */
    bool x_overlap = x + BTN_D / 2 > cx - row_w / 2 && x - BTN_D / 2 < cx + row_w / 2;
    bool y_overlap = y + BTN_D / 2 > cy - col_h / 2 && y - BTN_D / 2 < cy + col_h / 2;
    if (x_overlap && y_overlap) layout_rings(a, step);
}

int ui_hit(App *a, double x, double y)
{
    (void)a;
    if (!btn_shown) return -1;
    for (int i = 0; i < BUTTON_COUNT; i++)
        if (hypot(x - btn_pos[i].x, y - btn_pos[i].y) <= BTN_D / 2 + 1) return i;
    return -1;
}

static Pt handle_pt(Rect s, int i)
{
    double xs[3] = {s.x, s.x + s.w / 2.0, s.x + s.w};
    double ys[3] = {s.y, s.y + s.h / 2.0, s.y + s.h};
    static const int hx[8] = {0, 1, 2, 2, 2, 1, 0, 0};
    static const int hy[8] = {0, 0, 0, 1, 2, 2, 2, 1};
    return (Pt){xs[hx[i]], ys[hy[i]]};
}

int ui_handle_hit(App *a, double x, double y)
{
    if (!a->has_sel) return -1;
    for (int i = 0; i < 8; i++) {
        Pt p = handle_pt(a->sel, i);
        if (fabs(x - p.x) <= 8 && fabs(y - p.y) <= 8) return i;
    }
    /* Anywhere else along an edge acts as that edge's middle handle. */
    Rect s = a->sel;
    if (x >= s.x && x <= s.x + s.w) {
        if (fabs(y - s.y) <= EDGE_TOL) return 1;
        if (fabs(y - s.y - s.h) <= EDGE_TOL) return 5;
    }
    if (y >= s.y && y <= s.y + s.h) {
        if (fabs(x - s.x - s.w) <= EDGE_TOL) return 3;
        if (fabs(x - s.x) <= EDGE_TOL) return 7;
    }
    return -1;
}

int ui_palette_hit(App *a, double x, double y)
{
    for (int i = 0; i < PALETTE_N; i++) {
        double ang = -M_PI / 2 + i * 2 * M_PI / PALETTE_N;
        Pt c = {a->palette_at.x + cos(ang) * PALETTE_RING, a->palette_at.y + sin(ang) * PALETTE_RING};
        if (hypot(x - c.x, y - c.y) <= PALETTE_DOT + 3) return i;
    }
    return -1;
}

/* ---------- icons: white strokes in a 20x20 box centered on (0,0) ---------- */

static void stroke_w(cairo_t *cr, double w) { cairo_set_line_width(cr, w); cairo_stroke(cr); }

static void icon_arrowhead(cairo_t *cr, double x, double y, double ang, double sz)
{
    cairo_move_to(cr, x, y);
    cairo_line_to(cr, x - cos(ang - 0.5) * sz, y - sin(ang - 0.5) * sz);
    cairo_line_to(cr, x - cos(ang + 0.5) * sz, y - sin(ang + 0.5) * sz);
    cairo_close_path(cr);
    cairo_fill(cr);
}

static void draw_icon(cairo_t *cr, int id)
{
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    switch (id) {
    case T_PENCIL:
        cairo_save(cr);
        cairo_rotate(cr, -M_PI / 4);
        cairo_rectangle(cr, -2.5, -8, 5, 12);
        cairo_fill(cr);
        cairo_move_to(cr, -2.5, 5.5);
        cairo_line_to(cr, 2.5, 5.5);
        cairo_line_to(cr, 0, 9.5);
        cairo_close_path(cr);
        cairo_fill(cr);
        cairo_restore(cr);
        break;
    case T_LINE:
        cairo_move_to(cr, -7, 7);
        cairo_line_to(cr, 7, -7);
        stroke_w(cr, 2.2);
        break;
    case T_ARROW:
        cairo_move_to(cr, 7, -7);
        cairo_line_to(cr, -3, 3);
        stroke_w(cr, 2.2);
        icon_arrowhead(cr, -7, 7, 3 * M_PI / 4, 8);
        break;
    case T_RECT:
        cairo_rectangle(cr, -7, -7, 14, 14);
        stroke_w(cr, 2);
        break;
    case T_FRECT:
        cairo_rectangle(cr, -7, -7, 14, 14);
        cairo_fill(cr);
        break;
    case T_CIRCLE:
        cairo_arc(cr, 0, 0, 7.5, 0, 2 * M_PI);
        stroke_w(cr, 2);
        break;
    case T_MARKER:
        cairo_save(cr);
        cairo_rotate(cr, M_PI / 4);
        cairo_rectangle(cr, -3.5, -9, 7, 9);
        cairo_fill(cr);
        cairo_move_to(cr, -3.5, 1);
        cairo_line_to(cr, 3.5, 1);
        cairo_line_to(cr, 1.5, 5);
        cairo_line_to(cr, -1.5, 5);
        cairo_close_path(cr);
        cairo_fill(cr);
        cairo_restore(cr);
        cairo_move_to(cr, -8, 8.5);
        cairo_line_to(cr, 8, 8.5);
        stroke_w(cr, 1.6);
        break;
    case T_TEXT:
        cairo_move_to(cr, -7, -6);
        cairo_line_to(cr, -7, -8);
        cairo_line_to(cr, 7, -8);
        cairo_line_to(cr, 7, -6);
        cairo_move_to(cr, 0, -8);
        cairo_line_to(cr, 0, 8);
        cairo_move_to(cr, -3, 8);
        cairo_line_to(cr, 3, 8);
        stroke_w(cr, 2.2);
        break;
    case T_COUNTER:
        cairo_arc(cr, 0, 0, 8, 0, 2 * M_PI);
        stroke_w(cr, 1.8);
        cairo_move_to(cr, -2, -3.5);
        cairo_line_to(cr, 0.8, -5);
        cairo_line_to(cr, 0.8, 5);
        stroke_w(cr, 2);
        break;
    case T_PIXEL:
        for (int y = 0; y < 4; y++)
            for (int x = 0; x < 4; x++) {
                cairo_rectangle(cr, -8 + x * 4.2, -8 + y * 4.2, 3.4, 3.4);
                cairo_save(cr);
                cairo_clip(cr);
                cairo_paint_with_alpha(cr, ((x + y) % 2) ? 1.0 : 0.45);
                cairo_restore(cr);
            }
        break;
    case T_INVERT:
        cairo_arc(cr, 0, 0, 8, 0, 2 * M_PI);
        stroke_w(cr, 1.8);
        cairo_arc(cr, 0, 0, 8, -M_PI / 2, M_PI / 2);
        cairo_close_path(cr);
        cairo_fill(cr);
        break;
    case T_MOVE:
        cairo_move_to(cr, -7, 0);
        cairo_line_to(cr, 7, 0);
        cairo_move_to(cr, 0, -7);
        cairo_line_to(cr, 0, 7);
        stroke_w(cr, 1.8);
        icon_arrowhead(cr, 9, 0, 0, 5);
        icon_arrowhead(cr, -9, 0, M_PI, 5);
        icon_arrowhead(cr, 0, 9, M_PI / 2, 5);
        icon_arrowhead(cr, 0, -9, -M_PI / 2, 5);
        break;
    case B_UNDO:
    case B_REDO:
        cairo_save(cr);
        if (id == B_REDO) cairo_scale(cr, -1, 1);
        cairo_arc(cr, 1, 1, 6, -M_PI * 0.95, M_PI * 0.6);
        stroke_w(cr, 2);
        icon_arrowhead(cr, -5.5, -1.5, M_PI / 2 + 0.2, 6);
        cairo_restore(cr);
        break;
    case B_COPY:
        cairo_rectangle(cr, -7, -4, 10, 12);
        stroke_w(cr, 1.8);
        cairo_move_to(cr, -3, -7);
        cairo_line_to(cr, 7, -7);
        cairo_line_to(cr, 7, 5);
        stroke_w(cr, 1.8);
        break;
    case B_PIN:
        cairo_move_to(cr, -5, -8);
        cairo_line_to(cr, 5, -8);
        cairo_line_to(cr, 3.5, -6);
        cairo_line_to(cr, 3.5, -1);
        cairo_line_to(cr, 7, 2);
        cairo_line_to(cr, -7, 2);
        cairo_line_to(cr, -3.5, -1);
        cairo_line_to(cr, -3.5, -6);
        cairo_close_path(cr);
        cairo_fill(cr);
        cairo_move_to(cr, 0, 2);
        cairo_line_to(cr, 0, 9);
        stroke_w(cr, 1.8);
        break;
    case B_OPEN:
        cairo_rectangle(cr, -8, -6, 16, 13);
        stroke_w(cr, 1.8);
        cairo_move_to(cr, -8, -2.5);
        cairo_line_to(cr, 8, -2.5);
        stroke_w(cr, 1.8);
        cairo_move_to(cr, -3, 4.5);
        cairo_line_to(cr, 3, -0.5);
        stroke_w(cr, 1.6);
        icon_arrowhead(cr, 4, -1.3, -0.7, 4.5);
        break;
    case B_CLOSE:
        cairo_move_to(cr, -6, -6);
        cairo_line_to(cr, 6, 6);
        cairo_move_to(cr, 6, -6);
        cairo_line_to(cr, -6, 6);
        stroke_w(cr, 2.4);
        break;
    case B_SAVE:
        cairo_move_to(cr, -8, -8);
        cairo_line_to(cr, 5, -8);
        cairo_line_to(cr, 8, -5);
        cairo_line_to(cr, 8, 8);
        cairo_line_to(cr, -8, 8);
        cairo_close_path(cr);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, ACCENT.r, ACCENT.g, ACCENT.b);
        cairo_rectangle(cr, -4.5, -8, 8, 5);
        cairo_fill(cr);
        cairo_arc(cr, 0, 3, 2.8, 0, 2 * M_PI);
        cairo_fill(cr);
        break;
    }
}

/* ---------- labels ---------- */

static void label(App *a, cairo_t *cr, double x, double y, const char *txt, bool center)
{
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 12);
    cairo_text_extents_t te;
    cairo_text_extents(cr, txt, &te);
    double pw = te.x_advance + 14, ph = 22;
    if (center) x -= pw / 2;
    x = clampd(x, 2, a->W - pw - 2);
    y = clampd(y, 2, a->H - ph - 2);
    double r = 6;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + pw - r, y + r, r, -M_PI / 2, 0);
    cairo_arc(cr, x + pw - r, y + ph - r, r, 0, M_PI / 2);
    cairo_arc(cr, x + r, y + ph - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
    cairo_set_source_rgba(cr, 0.08, 0.06, 0.10, 0.85);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_move_to(cr, x + 7, y + 15.5);
    cairo_show_text(cr, txt);
}

static void draw_button(App *a, cairo_t *cr, int i)
{
    Pt p = btn_pos[i];
    bool active = i < TOOL_COUNT && tool_now(a) == (Tool)i;
    bool hover = a->hover_btn == i;
    cairo_arc(cr, p.x, p.y, BTN_D / 2, 0, 2 * M_PI);
    if (active) cairo_set_source_rgb(cr, 1, 1, 1);
    else if (hover) cairo_set_source_rgb(cr, ACCENT_HI.r, ACCENT_HI.g, ACCENT_HI.b);
    else cairo_set_source_rgb(cr, ACCENT.r, ACCENT.g, ACCENT.b);
    cairo_fill(cr);
    cairo_save(cr);
    cairo_translate(cr, p.x, p.y);
    if (active) cairo_set_source_rgb(cr, ACCENT.r, ACCENT.g, ACCENT.b);
    else cairo_set_source_rgb(cr, 1, 1, 1);
    draw_icon(cr, i);
    cairo_restore(cr);
    if (active) {
        cairo_arc(cr, p.x + BTN_D * 0.36, p.y + BTN_D * 0.36, 5, 0, 2 * M_PI);
        cairo_set_source_rgb(cr, a->color.r, a->color.g, a->color.b);
        cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, 0.1, 0.1, 0.1);
        cairo_set_line_width(cr, 1.2);
        cairo_stroke(cr);
    }
}

static void draw_palette(App *a, cairo_t *cr)
{
    Pt c = a->palette_at;
    cairo_arc(cr, c.x, c.y, PALETTE_RING + PALETTE_DOT + 8, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, 0.08, 0.06, 0.10, 0.75);
    cairo_fill(cr);
    cairo_arc(cr, c.x, c.y, 16, 0, 2 * M_PI);
    cairo_set_source_rgb(cr, a->color.r, a->color.g, a->color.b);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_set_line_width(cr, 2);
    cairo_stroke(cr);
    for (int i = 0; i < PALETTE_N; i++) {
        double ang = -M_PI / 2 + i * 2 * M_PI / PALETTE_N;
        Pt d = {c.x + cos(ang) * PALETTE_RING, c.y + sin(ang) * PALETTE_RING};
        double r = PALETTE_DOT + (a->palette_hover == i ? 4 : 0);
        cairo_arc(cr, d.x, d.y, r, 0, 2 * M_PI);
        cairo_set_source_rgb(cr, PALETTE[i].r, PALETTE[i].g, PALETTE[i].b);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 1, 1, 1, a->palette_hover == i ? 1 : 0.5);
        cairo_set_line_width(cr, a->palette_hover == i ? 2.5 : 1.2);
        cairo_stroke(cr);
    }
}

static void draw_width_preview(App *a, cairo_t *cr)
{
    double d = a->tool == T_MARKER ? a->width * 3 + 8
             : a->tool == T_TEXT ? text_size_for(a->width)
             : a->tool == T_COUNTER ? 2 * (10 + a->width * 1.5) : a->width;
    cairo_arc(cr, a->mouse.x, a->mouse.y, d / 2 > 1 ? d / 2 : 1, 0, 2 * M_PI);
    cairo_set_source_rgba(cr, a->color.r, a->color.g, a->color.b, 0.8);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.7);
    cairo_set_line_width(cr, 1);
    cairo_stroke(cr);
    char buf[32];
    snprintf(buf, sizeof buf, "Grosor %.0f", a->width);
    label(a, cr, a->mouse.x + d / 2 + 10, a->mouse.y - 11, buf, false);
}

void ui_draw(App *a, cairo_t *cr)
{
    char buf[96];
    if (a->has_sel) {
        Rect s = a->sel;
        cairo_rectangle(cr, s.x + 0.5, s.y + 0.5, s.w - 1 > 0 ? s.w - 1 : 0, s.h - 1 > 0 ? s.h - 1 : 0);
        cairo_set_source_rgb(cr, ACCENT_HI.r, ACCENT_HI.g, ACCENT_HI.b);
        cairo_set_line_width(cr, 1);
        cairo_stroke(cr);
        for (int i = 0; i < 8; i++) {
            Pt p = handle_pt(s, i);
            cairo_arc(cr, p.x, p.y, HANDLE_R, 0, 2 * M_PI);
            cairo_set_source_rgb(cr, ACCENT_HI.r, ACCENT_HI.g, ACCENT_HI.b);
            cairo_fill(cr);
        }
    } else {
        snprintf(buf, sizeof buf, "%.0f, %.0f", a->mouse.x, a->mouse.y);
        label(a, cr, a->mouse.x + 16, a->mouse.y + 16, buf, false);
    }

    if (btn_shown && a->mode != M_DRAW) {
        for (int i = 0; i < BUTTON_COUNT; i++) draw_button(a, cr, i);
        if (a->hover_btn >= 0) {
            Pt p = btn_pos[a->hover_btn];
            bool side = a->hover_btn >= BOTTOM_COUNT;
            if (side) label(a, cr, p.x + BTN_D / 2 + 8, p.y - 11, TIPS[a->hover_btn], false);
            else label(a, cr, p.x, p.y + BTN_D / 2 + 6 + 22 <= a->H ? p.y + BTN_D / 2 + 6 : p.y - BTN_D / 2 - 28, TIPS[a->hover_btn], true);
        }
    }

    if (a->has_sel) {
        Rect s = a->sel;
        snprintf(buf, sizeof buf, "%d \xc3\x97 %d", s.w, s.h);
        double ly = s.y - 28 >= 0 ? s.y - 28 : s.y + 6;
        label(a, cr, s.x, ly, buf, false);
        if (a->mode == M_SEL_MOVE || a->mode == M_SEL_RESIZE) {
            snprintf(buf, sizeof buf, "x %d  y %d", s.x, s.y);
            label(a, cr, s.x + 110, ly, buf, false);
        }
    }

    if (a->drawing) {
        shape_measure_label(&a->cur, buf, sizeof buf);
        if (buf[0]) label(a, cr, a->mouse.x + 16, a->mouse.y + 16, buf, false);
    }

    if (a->editing_text && a->cur.npts) {
        double size = text_size_for(a->cur.width);
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
        cairo_set_font_size(cr, size);
        cairo_font_extents_t fe;
        cairo_font_extents(cr, &fe);
        const char *t = a->cur.text ? a->cur.text : "";
        const char *last = strrchr(t, '\n');
        int lines = 0;
        for (const char *p = t; *p; p++) lines += *p == '\n';
        cairo_text_extents_t te;
        cairo_text_extents(cr, last ? last + 1 : t, &te);
        double cx = a->cur.pts[0].x + te.x_advance + 1;
        double cy = a->cur.pts[0].y + lines * fe.height;
        cairo_move_to(cr, cx + 0.5, cy);
        cairo_line_to(cr, cx + 0.5, cy + fe.ascent + fe.descent);
        cairo_set_source_rgb(cr, a->color.r, a->color.g, a->color.b);
        cairo_set_line_width(cr, 1.5);
        cairo_stroke(cr);
    }

    if (now_s() < a->width_flash_until) draw_width_preview(a, cr);
    if (a->mode == M_PALETTE) draw_palette(a, cr);
}
