#include "app.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void shape_free(Shape *s)
{
    free(s->pts);
    free(s->text);
    s->pts = NULL;
    s->text = NULL;
    s->npts = s->cap = 0;
}

void shape_add_pt(Shape *s, double x, double y)
{
    if (s->npts == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 16;
        s->pts = realloc(s->pts, sizeof(Pt) * s->cap);
    }
    s->pts[s->npts++] = (Pt){x, y};
}

void shapes_push(App *a, Shape *s)
{
    for (int i = a->nshapes; i < a->nhistory; i++)
        shape_free(&a->shapes[i]);
    a->nhistory = a->nshapes;
    if (a->nshapes == a->capshapes) {
        a->capshapes = a->capshapes ? a->capshapes * 2 : 32;
        a->shapes = realloc(a->shapes, sizeof(Shape) * a->capshapes);
    }
    a->shapes[a->nshapes++] = *s;
    a->nhistory = a->nshapes;
    memset(s, 0, sizeof *s);
    a->base_dirty = a->dirty = true;
}

void shapes_undo(App *a)
{
    if (a->nshapes > 0) {
        a->nshapes--;
        a->base_dirty = a->dirty = true;
    }
}

void shapes_redo(App *a)
{
    if (a->nshapes < a->nhistory) {
        a->nshapes++;
        a->base_dirty = a->dirty = true;
    }
}

int shapes_next_number(App *a)
{
    int n = 0;
    for (int i = 0; i < a->nshapes; i++)
        if (a->shapes[i].tool == T_COUNTER && a->shapes[i].number > n)
            n = a->shapes[i].number;
    return n + 1;
}

double text_size_for(double width) { return 10.0 + width * 2.5; }

static double luminance(Rgb c) { return 0.299 * c.r + 0.587 * c.g + 0.114 * c.b; }

static void ellipse_path(cairo_t *cr, Rect r)
{
    if (r.w < 1 || r.h < 1) return;
    cairo_save(cr);
    cairo_translate(cr, r.x + r.w / 2.0, r.y + r.h / 2.0);
    cairo_scale(cr, r.w / 2.0, r.h / 2.0);
    cairo_new_path(cr);
    cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI);
    cairo_restore(cr);
}

/* Pixel ops read and write the target surface itself, so pixelate and invert
 * act on everything drawn beneath them. (ox, oy) maps screen to target space. */
static void pixelate(cairo_surface_t *t, Rect r, int block, double ox, double oy)
{
    cairo_surface_flush(t);
    unsigned char *data = cairo_image_surface_get_data(t);
    int stride = cairo_image_surface_get_stride(t);
    int tw = cairo_image_surface_get_width(t), th = cairo_image_surface_get_height(t);
    int x0 = r.x - (int)ox, y0 = r.y - (int)oy;
    int x1 = x0 + r.w, y1 = y0 + r.h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > tw) x1 = tw;
    if (y1 > th) y1 = th;
    if (block < 2) block = 2;
    for (int by = y0; by < y1; by += block)
        for (int bx = x0; bx < x1; bx += block) {
            int ex = bx + block < x1 ? bx + block : x1;
            int ey = by + block < y1 ? by + block : y1;
            unsigned long sr = 0, sg = 0, sb = 0, n = 0;
            for (int y = by; y < ey; y++) {
                uint32_t *row = (uint32_t *)(data + y * stride);
                for (int x = bx; x < ex; x++) {
                    uint32_t p = row[x];
                    sr += (p >> 16) & 255; sg += (p >> 8) & 255; sb += p & 255; n++;
                }
            }
            if (!n) continue;
            uint32_t avg = 0xff000000u | ((sr / n) << 16) | ((sg / n) << 8) | (sb / n);
            for (int y = by; y < ey; y++) {
                uint32_t *row = (uint32_t *)(data + y * stride);
                for (int x = bx; x < ex; x++) row[x] = avg;
            }
        }
    cairo_surface_mark_dirty(t);
}

static void draw_arrow(cairo_t *cr, Pt a, Pt b, double w)
{
    double ang = atan2(b.y - a.y, b.x - a.x);
    double head = 10 + w * 3;
    double len = hypot(b.x - a.x, b.y - a.y);
    if (head > len) head = len;
    Pt base = {b.x - cos(ang) * head * 0.8, b.y - sin(ang) * head * 0.8};
    cairo_move_to(cr, a.x, a.y);
    cairo_line_to(cr, base.x, base.y);
    cairo_stroke(cr);
    double spread = 0.45;
    cairo_move_to(cr, b.x, b.y);
    cairo_line_to(cr, b.x - cos(ang - spread) * head, b.y - sin(ang - spread) * head);
    cairo_line_to(cr, b.x - cos(ang + spread) * head, b.y - sin(ang + spread) * head);
    cairo_close_path(cr);
    cairo_fill(cr);
}

static void draw_text(cairo_t *cr, const Shape *s)
{
    if (!s->text || !*s->text) return;
    double size = text_size_for(s->width);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_font_extents_t fe;
    cairo_font_extents(cr, &fe);
    const char *p = s->text;
    double y = s->pts[0].y + fe.ascent;
    char line[4096];
    while (1) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len >= sizeof line) len = sizeof line - 1;
        memcpy(line, p, len);
        line[len] = 0;
        cairo_move_to(cr, s->pts[0].x, y);
        cairo_show_text(cr, line);
        if (!nl) break;
        p = nl + 1;
        y += fe.height;
    }
}

static void draw_counter(cairo_t *cr, const Shape *s)
{
    double r = 10 + s->width * 1.5;
    Pt c = s->pts[0];
    Rgb ink = luminance(s->color) > 0.55 ? (Rgb){0, 0, 0} : (Rgb){1, 1, 1};
    cairo_arc(cr, c.x, c.y, r + 1.5, 0, 2 * M_PI);
    cairo_set_source_rgb(cr, ink.r, ink.g, ink.b);
    cairo_fill(cr);
    cairo_arc(cr, c.x, c.y, r, 0, 2 * M_PI);
    cairo_set_source_rgb(cr, s->color.r, s->color.g, s->color.b);
    cairo_fill(cr);
    char num[16];
    snprintf(num, sizeof num, "%d", s->number);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, r * 1.1);
    cairo_text_extents_t te;
    cairo_text_extents(cr, num, &te);
    cairo_move_to(cr, c.x - te.width / 2 - te.x_bearing, c.y - te.height / 2 - te.y_bearing);
    cairo_set_source_rgb(cr, ink.r, ink.g, ink.b);
    cairo_show_text(cr, num);
}

void shape_render(cairo_t *cr, cairo_surface_t *target, const Shape *s, double ox, double oy)
{
    if (s->npts == 0) return;
    cairo_save(cr);
    cairo_translate(cr, -ox, -oy);
    cairo_set_source_rgb(cr, s->color.r, s->color.g, s->color.b);
    cairo_set_line_width(cr, s->width);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    Pt a = s->pts[0], b = s->pts[s->npts - 1];
    Rect r = rect_norm(a, b);

    switch (s->tool) {
    case T_PENCIL:
    case T_MARKER:
        if (s->tool == T_MARKER) {
            cairo_set_source_rgba(cr, s->color.r, s->color.g, s->color.b, 0.35);
            cairo_set_line_width(cr, s->width * 3 + 8);
        }
        cairo_move_to(cr, a.x, a.y);
        if (s->npts == 1) cairo_line_to(cr, a.x + 0.01, a.y);
        for (int i = 1; i < s->npts; i++) cairo_line_to(cr, s->pts[i].x, s->pts[i].y);
        cairo_stroke(cr);
        break;
    case T_LINE:
        cairo_move_to(cr, a.x, a.y);
        cairo_line_to(cr, b.x, b.y);
        cairo_stroke(cr);
        break;
    case T_ARROW:
        draw_arrow(cr, a, b, s->width);
        break;
    case T_RECT:
        cairo_set_line_join(cr, CAIRO_LINE_JOIN_MITER);
        cairo_rectangle(cr, r.x, r.y, r.w, r.h);
        cairo_stroke(cr);
        break;
    case T_FRECT:
        cairo_rectangle(cr, r.x, r.y, r.w, r.h);
        cairo_fill(cr);
        break;
    case T_CIRCLE:
        ellipse_path(cr, r);
        cairo_stroke(cr);
        break;
    case T_TEXT:
        draw_text(cr, s);
        break;
    case T_COUNTER:
        draw_counter(cr, s);
        break;
    case T_PIXEL:
        cairo_restore(cr);
        pixelate(target, r, (int)(4 + s->width * 2), ox, oy);
        return;
    case T_INVERT:
        cairo_set_operator(cr, CAIRO_OPERATOR_DIFFERENCE);
        cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_rectangle(cr, r.x, r.y, r.w, r.h);
        cairo_fill(cr);
        break;
    default:
        break;
    }
    cairo_restore(cr);
}

void shape_measure_label(const Shape *s, char *buf, int n)
{
    buf[0] = 0;
    if (s->npts < 2) return;
    Pt a = s->pts[0], b = s->pts[s->npts - 1];
    switch (s->tool) {
    case T_LINE:
    case T_ARROW: {
        double deg = atan2(-(b.y - a.y), b.x - a.x) * 180 / M_PI;
        snprintf(buf, n, "%.0f px  %.0f\xc2\xb0", hypot(b.x - a.x, b.y - a.y), deg);
        break;
    }
    case T_RECT: case T_FRECT: case T_CIRCLE: case T_PIXEL: case T_INVERT: {
        Rect r = rect_norm(a, b);
        snprintf(buf, n, "%d \xc3\x97 %d", r.w, r.h);
        break;
    }
    default:
        break;
    }
}
