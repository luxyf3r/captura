/* ~/.config/captura/config: plain "key = value" lines, rewritten on exit. */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void config_path(char *out, int n, bool mkdirs)
{
    const char *xdg = getenv("XDG_CONFIG_HOME");
    char dir[900];
    if (xdg && *xdg) snprintf(dir, sizeof dir, "%s/captura", xdg);
    else snprintf(dir, sizeof dir, "%s/.config/captura", getenv("HOME") ? getenv("HOME") : ".");
    if (mkdirs) mkdir(dir, 0755);
    snprintf(out, n, "%s/config", dir);
}

void config_load(App *a)
{
    a->tool = T_NONE;
    a->color = (Rgb){1, 0, 0};
    a->width = 3;
    a->dim = 0.25;
    char path[1024];
    config_path(path, sizeof path, false);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        double r, g, b, v;
        int t;
        if (sscanf(line, " color = %lf %lf %lf", &r, &g, &b) == 3) a->color = (Rgb){r, g, b};
        else if (sscanf(line, " width = %lf", &v) == 1 && v >= 1 && v <= 60) a->width = v;
        else if (sscanf(line, " dim = %lf", &v) == 1 && v >= 0 && v <= 1) a->dim = v;
        else if (sscanf(line, " tool = %d", &t) == 1 && t >= T_NONE && t < TOOL_COUNT) a->tool = t;
    }
    fclose(f);
}

void config_save(App *a)
{
    char path[1024];
    config_path(path, sizeof path, true);
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "# captura\n");
    fprintf(f, "# dim: opacity of the area outside the selection (0 = none, 1 = black)\n");
    fprintf(f, "dim = %.2f\n", a->dim);
    fprintf(f, "color = %.3f %.3f %.3f\n", a->color.r, a->color.g, a->color.b);
    fprintf(f, "width = %.0f\n", a->width);
    fprintf(f, "tool = %d\n", a->tool == T_MOVE ? T_NONE : a->tool);
    fclose(f);
}
