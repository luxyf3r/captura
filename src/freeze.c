/* Freezing the screen: one copy of the root window, taken before the overlay. */
#include "app.h"
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <cairo/cairo-xlib.h>
#include <stdio.h>
#include <unistd.h>

/* Time for the compositor to take the screen back from a fullscreen game. */
#ifndef SETTLE_MS
#define SETTLE_MS 120
#endif

static int ignore_error(Display *dpy, XErrorEvent *e)
{
    (void)dpy;
    (void)e;
    return 0;
}

/* Reads a list property of 32-bit items. Returns the count; XFree(*out). */
static unsigned long prop_list(App *a, Window w, const char *name, Atom type, unsigned long **out)
{
    Atom real;
    int fmt;
    unsigned long n = 0, left;
    unsigned char *data = NULL;
    *out = NULL;
    if (XGetWindowProperty(a->dpy, w, XInternAtom(a->dpy, name, False), 0, 4096, False, type,
                           &real, &fmt, &n, &left, &data) != Success || !data) return 0;
    *out = (unsigned long *)data;
    return fmt == 32 ? n : 0;
}

static bool is_fullscreen(App *a, Window w)
{
    Atom full = XInternAtom(a->dpy, "_NET_WM_STATE_FULLSCREEN", False);
    unsigned long *v, n = prop_list(a, w, "_NET_WM_STATE", XA_ATOM, &v);
    bool found = false;
    for (unsigned long i = 0; i < n; i++) found |= v[i] == full;
    if (v) XFree(v);
    return found;
}

/* The focused window or the topmost one: a game that was just launched can
 * cover the screen without having the focus. */
static bool fullscreen_app_on_top(App *a)
{
    Window cand[2] = {None, None};
    unsigned long *v, n;
    if ((n = prop_list(a, a->root, "_NET_ACTIVE_WINDOW", XA_WINDOW, &v))) cand[0] = v[0];
    if (v) XFree(v);
    if ((n = prop_list(a, a->root, "_NET_CLIENT_LIST_STACKING", XA_WINDOW, &v))) cand[1] = v[n - 1];
    if (v) XFree(v);

    /* Either window can vanish between the two requests. */
    XErrorHandler old = XSetErrorHandler(ignore_error);
    bool full = (cand[0] && is_fullscreen(a, cand[0])) || (cand[1] && is_fullscreen(a, cand[1]));
    XSync(a->dpy, False);
    XSetErrorHandler(old);
    return full;
}

/* A fullscreen game can bypass the compositor and flip its own buffers straight
 * to the screen. Reading the root then races with the game drawing, and tiles it
 * has just cleared come out as black bands. Any window above the game makes the
 * compositor step back in, so put an invisible pixel there and let it settle.
 * It stays mapped until exit: removing it before the overlay is up would hand
 * the screen back to the game. */
static void force_compositing(App *a)
{
    char cm[32];
    snprintf(cm, sizeof cm, "_NET_WM_CM_S%d", a->scr);
    XVisualInfo vi;
    if (!XGetSelectionOwner(a->dpy, XInternAtom(a->dpy, cm, False)) || !fullscreen_app_on_top(a) ||
        !XMatchVisualInfo(a->dpy, a->scr, 32, TrueColor, &vi)) return;
    XSetWindowAttributes at = {0};
    at.override_redirect = True;
    at.colormap = XCreateColormap(a->dpy, a->root, vi.visual, AllocNone);
    Window w = XCreateWindow(a->dpy, a->root, 0, 0, 1, 1, 0, vi.depth, InputOutput, vi.visual,
                             CWOverrideRedirect | CWColormap | CWBackPixel | CWBorderPixel, &at);
    XMapRaised(a->dpy, w);
    XSync(a->dpy, False);
    usleep(SETTLE_MS * 1000);
}

cairo_surface_t *freeze_screen(App *a)
{
    force_compositing(a);
    cairo_surface_t *rs = cairo_xlib_surface_create(a->dpy, a->root, a->visual, a->W, a->H);
    cairo_surface_t *shot = cairo_image_surface_create(CAIRO_FORMAT_RGB24, a->W, a->H);
    cairo_t *cr = cairo_create(shot);
    cairo_set_source_surface(cr, rs, 0, 0);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_destroy(rs);
    return shot;
}
