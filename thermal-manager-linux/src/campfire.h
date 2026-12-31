#ifndef CAMPFIRE_H
#define CAMPFIRE_H

#include <cairo.h>
#include <gdk/gdk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#define MAX_SMOKE 14
#define MAX_SPARKS 10

typedef struct {
    double x, y, vx, vy, r, life;
} SmokePuff;

typedef struct {
    double x, y, vx, vy, life;
} Spark;

typedef struct {
    double phase;
    SmokePuff smoke[MAX_SMOKE];
    Spark sparks[MAX_SPARKS];
    int initialized;
} FireSim;

void fire_sim_init(FireSim *sim);
void fire_sim_step(FireSim *sim, double dt, double heat, int animate);
void fire_draw_cairo(cairo_t *cr, const FireSim *sim, int w, int h,
                     double temp_c, double warn_c, double crit_c, double danger_c,
                     int dark_mode, int show_temp_text);
GdkPixbuf *fire_render_tray_pixbuf(const FireSim *sim, int size, double temp_c,
                                   double warn_c, double crit_c, double danger_c);

#endif
