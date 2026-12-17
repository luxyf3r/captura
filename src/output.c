/* Final image: crop + annotations, then clipboard / file / viewer / pin. */
#include "app.h"
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cairo/cairo-xlib.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

cairo_surface_t *output_render(App *a)
{
    Rect s = a->sel;
    cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_RGB24, s.w, s.h);
    cairo_t *cr = cairo_create(img);
    cairo_set_source_surface(cr, a->shot, -s.x, -s.y);
    cairo_paint(cr);
    for (int i = 0; i < a->nshapes; i++)
        shape_render(cr, img, &a->shapes[i], s.x, s.y);
    cairo_destroy(cr);
    cairo_surface_flush(img);
    return img;
}

static void spawn(char *const argv[])
{
    pid_t pid = fork();
    if (pid == 0) {
        if (fork() == 0) {
            setsid();
            execvp(argv[0], argv);
            _exit(127);
        }
        _exit(0);
    }
    if (pid > 0) waitpid(pid, NULL, 0);
}

static void notify(const char *title, const char *body)
{
    char *argv[] = {"notify-send", "-a", "Captura", "-i", "camera-photo", (char *)title, (char *)body, NULL};
    spawn(argv);
}

static cairo_status_t write_fp(void *closure, const unsigned char *data, unsigned int len)
{
    return fwrite(data, 1, len, (FILE *)closure) == len ? CAIRO_STATUS_SUCCESS : CAIRO_STATUS_WRITE_ERROR;
}

/* xclip forks a tiny daemon that serves the selection after we exit. */
bool output_copy(cairo_surface_t *img)
{
    FILE *p = popen("xclip -selection clipboard -t image/png -i", "w");
    if (!p) return false;
    cairo_status_t st = cairo_surface_write_to_png_stream(img, write_fp, p);
    int rc = pclose(p);
    return st == CAIRO_STATUS_SUCCESS && rc == 0;
}

static void pictures_dir(char *out, int n)
{
    out[0] = 0;
    FILE *p = popen("xdg-user-dir PICTURES 2>/dev/null", "r");
    if (p) {
        if (fgets(out, n, p)) out[strcspn(out, "\n")] = 0;
        pclose(p);
    }
    if (!out[0]) snprintf(out, n, "%s/Pictures", getenv("HOME") ? getenv("HOME") : "/tmp");
}

bool output_save(cairo_surface_t *img, char *path_out, int n)
{
    char dir[1024];
    pictures_dir(dir, sizeof dir);
    strncat(dir, "/Capturas", sizeof dir - strlen(dir) - 1);
    mkdir(dir, 0755);
    time_t t = time(NULL);
    char stamp[64];
    strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", localtime(&t));
    snprintf(path_out, n, "%s/Captura_%s.png", dir, stamp);
    for (int i = 2; access(path_out, F_OK) == 0 && i < 100; i++)
        snprintf(path_out, n, "%s/Captura_%s_%d.png", dir, stamp, i);
    bool ok = cairo_surface_write_to_png(img, path_out) == CAIRO_STATUS_SUCCESS;
    if (ok) notify("Captura guardada", path_out);
    else notify("No se pudo guardar la captura", strerror(errno));
    return ok;
}

void output_open(cairo_surface_t *img)
{
    char path[256];
    snprintf(path, sizeof path, "/tmp/captura-%ld.png", (long)time(NULL));
    if (cairo_surface_write_to_png(img, path) != CAIRO_STATUS_SUCCESS) return;
    char *argv[] = {"xdg-open", path, NULL};
    spawn(argv);
}

/* ---------- pin: a floating always-on-top copy, in its own process ---------- */

static void pin_run(cairo_surface_t *img, int x, int y)
{
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) return;
    int scr = DefaultScreen(dpy);
    int iw = cairo_image_surface_get_width(img), ih = cairo_image_surface_get_height(img);
    double zoom = 1.0;
    int w = iw, h = ih;

    XSetWindowAttributes at = {0};
    at.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | KeyPressMask | StructureNotifyMask;
    Window win = XCreateWindow(dpy, RootWindow(dpy, scr), x, y, w, h, 0, CopyFromParent,
                               InputOutput, CopyFromParent, CWEventMask, &at);
    XStoreName(dpy, win, "Captura fijada");
    XClassHint ch = {"captura-pin", "Captura"};
    XSetClassHint(dpy, win, &ch);
    XSizeHints sh = {0};
    sh.flags = USPosition | PPosition;
    sh.x = x;
    sh.y = y;
    XSetWMNormalHints(dpy, win, &sh);
    struct { unsigned long flags, functions, decorations; long input; unsigned long status; } mwm = {2, 0, 0, 0, 0};
    Atom motif = XInternAtom(dpy, "_MOTIF_WM_HINTS", False);
    XChangeProperty(dpy, win, motif, motif, 32, PropModeReplace, (unsigned char *)&mwm, 5);
    Atom state = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom above = XInternAtom(dpy, "_NET_WM_STATE_ABOVE", False);
    XChangeProperty(dpy, win, state, XA_ATOM, 32, PropModeReplace, (unsigned char *)&above, 1);
    Atom del = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(dpy, win, &del, 1);
    XMapWindow(dpy, win);
    XMoveWindow(dpy, win, x, y);

    cairo_surface_t *xs = cairo_xlib_surface_create(dpy, win, DefaultVisual(dpy, scr), w, h);
    bool drag = false;
    int gx = 0, gy = 0, wx = x, wy = y;
    Time last_click = 0;
    for (;;) {
        XEvent ev;
        XNextEvent(dpy, &ev);
        bool redraw = false;
        if (ev.type == Expose && ev.xexpose.count == 0) redraw = true;
        else if (ev.type == ConfigureNotify) {
            wx = ev.xconfigure.x;
            wy = ev.xconfigure.y;
        } else if (ev.type == ClientMessage && (Atom)ev.xclient.data.l[0] == del) break;
        else if (ev.type == KeyPress) {
            KeySym ks = XLookupKeysym(&ev.xkey, 0);
            if (ks == XK_Escape || ks == XK_q) break;
            if (ks == XK_c && (ev.xkey.state & ControlMask)) output_copy(img);
        } else if (ev.type == ButtonPress) {
            int b = ev.xbutton.button;
            if (b == 1) {
                if (ev.xbutton.time - last_click < 350) break;
                last_click = ev.xbutton.time;
                drag = true;
                gx = ev.xbutton.x_root - wx;
                gy = ev.xbutton.y_root - wy;
            } else if (b == 2 || b == 3) {
                break;
            } else if (b == 4 || b == 5) {
                zoom *= b == 4 ? 1.1 : 1 / 1.1;
                if (zoom < 0.1) zoom = 0.1;
                if (zoom > 6) zoom = 6;
                w = (int)lround(iw * zoom) > 8 ? (int)lround(iw * zoom) : 8;
                h = (int)lround(ih * zoom) > 8 ? (int)lround(ih * zoom) : 8;
                XResizeWindow(dpy, win, w, h);
                cairo_xlib_surface_set_size(xs, w, h);
                redraw = true;
            }
        } else if (ev.type == ButtonRelease && ev.xbutton.button == 1) {
            drag = false;
        } else if (ev.type == MotionNotify && drag) {
            while (XCheckTypedWindowEvent(dpy, win, MotionNotify, &ev)) {}
            wx = ev.xmotion.x_root - gx;
            wy = ev.xmotion.y_root - gy;
            XMoveWindow(dpy, win, wx, wy);
        }
        if (redraw) {
            cairo_t *cr = cairo_create(xs);
            cairo_scale(cr, (double)w / iw, (double)h / ih);
            cairo_set_source_surface(cr, img, 0, 0);
            cairo_pattern_set_filter(cairo_get_source(cr), zoom < 1 ? CAIRO_FILTER_GOOD : CAIRO_FILTER_FAST);
            cairo_paint(cr);
            cairo_identity_matrix(cr);
            cairo_rectangle(cr, 0.5, 0.5, w - 1, h - 1);
            cairo_set_source_rgb(cr, 0.62, 0.2, 0.8);
            cairo_set_line_width(cr, 1);
            cairo_stroke(cr);
            cairo_destroy(cr);
            cairo_surface_flush(xs);
            XFlush(dpy);
        }
    }
    cairo_surface_destroy(xs);
    XCloseDisplay(dpy);
}

void output_pin(App *a, cairo_surface_t *img)
{
    int x = a->sel.x, y = a->sel.y;
    pid_t pid = fork();
    if (pid != 0) return;
    /* Child: drop the parent's X connection without talking on it. */
    close(ConnectionNumber(a->dpy));
    cairo_surface_destroy(a->shot);
    cairo_surface_destroy(a->base);
    cairo_surface_destroy(a->frame);
    setsid();
    pin_run(img, x, y);
    _exit(0);
}
