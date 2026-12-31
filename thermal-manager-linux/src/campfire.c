#include "campfire.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static double rand01(void) {
    return (double)rand() / (double)RAND_MAX;
}

static void reset_smoke(SmokePuff *p, int stagger) {
    p->x = (rand01() - 0.5) * 0.28;
    p->y = stagger ? rand01() * 0.95 : 0.0;
    p->vx = (rand01() - 0.5) * 0.08;
    p->vy = 0.24 + rand01() * 0.20;
    p->r = 0.055 + rand01() * 0.055;
    p->life = stagger ? (1.0 - p->y) : 1.0;
}

static void reset_spark(Spark *s, int stagger) {
    s->x = (rand01() - 0.5) * 0.32;
    s->y = stagger ? rand01() * 0.9 : 0.0;
    s->vx = (rand01() - 0.5) * 0.16;
    s->vy = 0.55 + rand01() * 0.45;
    s->life = stagger ? (1.0 - s->y) : 1.0;
}

void fire_sim_init(FireSim *sim) {
    sim->phase = 0.0;
    for (int i = 0; i < MAX_SMOKE; ++i) reset_smoke(&sim->smoke[i], 1);
    for (int i = 0; i < MAX_SPARKS; ++i) reset_spark(&sim->sparks[i], 1);
    sim->initialized = 1;
}

void fire_sim_step(FireSim *sim, double dt, double heat, int animate) {
    if (!sim->initialized) fire_sim_init(sim);
    if (!animate) return;

    double speed = 2.6 + heat * 3.8;
    sim->phase += dt * speed;

    for (int i = 0; i < MAX_SMOKE; ++i) {
        SmokePuff *p = &sim->smoke[i];
        p->y += p->vy * dt * (0.7 + heat * 0.6);
        p->x += (p->vx + sin(sim->phase * 0.8 + i) * 0.06) * dt;
        p->r += dt * 0.045;
        p->life -= dt * 0.42;
        if (p->life <= 0.0 || p->y > 1.05) reset_smoke(p, 0);
    }

    for (int i = 0; i < MAX_SPARKS; ++i) {
        Spark *s = &sim->sparks[i];
        s->y += s->vy * dt * (0.65 + heat * 0.9);
        s->x += (s->vx + cos(sim->phase * 1.6 + i * 2.1) * 0.08) * dt;
        s->life -= dt * 0.78;
        if (s->life <= 0.0 || s->y > 1.0) reset_spark(s, 0);
    }
}

static void draw_organic_tongue(cairo_t *cr, double cx, double base_y,
                                double width, double height, double sway,
                                double phase, double seed) {
    double tip_x = cx + sway + sin(phase + seed) * width * 0.18;
    double tip_y = base_y - height;
    double left_ctrl1_x = cx - width * 1.05;
    double left_ctrl1_y = base_y - height * 0.25;
    double left_ctrl2_x = cx - width * 0.50 + cos(phase * 1.3 + seed) * width * 0.14;
    double left_ctrl2_y = base_y - height * 0.68;

    double right_ctrl1_x = cx + width * 0.55 + sin(phase * 1.1 + seed) * width * 0.14;
    double right_ctrl1_y = base_y - height * 0.65;
    double right_ctrl2_x = cx + width * 1.05;
    double right_ctrl2_y = base_y - height * 0.24;

    cairo_move_to(cr, cx - width * 0.52, base_y);
    cairo_curve_to(cr, left_ctrl1_x, left_ctrl1_y, left_ctrl2_x, left_ctrl2_y, tip_x, tip_y);
    cairo_curve_to(cr, right_ctrl1_x, right_ctrl1_y, right_ctrl2_x, right_ctrl2_y, cx + width * 0.52, base_y);
    cairo_close_path(cr);
}

static void draw_logs(cairo_t *cr, double cx, double base_y, double scale, double heat) {
    double lw = 38.0 * scale;
    double lh = 8.5 * scale;

    /* Back shadow logs */
    cairo_save(cr);
    cairo_translate(cr, cx, base_y + 4.0 * scale);
    cairo_rotate(cr, -0.22);
    cairo_set_source_rgb(cr, 0.24, 0.11, 0.06);
    cairo_rectangle(cr, -lw, -lh * 0.5, lw * 2.0, lh);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.34, 0.16, 0.09);
    cairo_rectangle(cr, -lw, -lh * 0.5, lw * 2.0, lh * 0.32);
    cairo_fill(cr);
    cairo_restore(cr);

    cairo_save(cr);
    cairo_translate(cr, cx, base_y + 4.0 * scale);
    cairo_rotate(cr, 0.22);
    cairo_set_source_rgb(cr, 0.30, 0.13, 0.07);
    cairo_rectangle(cr, -lw, -lh * 0.5, lw * 2.0, lh);
    cairo_fill(cr);
    /* Subtle glowing ember edge facing fire */
    cairo_set_source_rgba(cr, 0.95, 0.42, 0.10, 0.35 + heat * 0.55);
    cairo_rectangle(cr, -lw * 0.45, -lh * 0.5, lw * 0.90, lh * 0.26);
    cairo_fill(cr);
    cairo_restore(cr);
}

void fire_draw_cairo(cairo_t *cr, const FireSim *sim, int w, int h,
                     double temp_c, double warn_c, double crit_c, double danger_c,
                     int dark_mode, int show_temp_text) {
    /* Clean solid panel background (no fake neon/airbrush backdrop) */
    if (dark_mode) {
        cairo_set_source_rgb(cr, 0.059, 0.090, 0.165); /* #0F172A deep navy */
    } else {
        cairo_set_source_rgb(cr, 0.118, 0.161, 0.231); /* #1E293B slate blue */
    }
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_fill(cr);

    cairo_set_source_rgb(cr, dark_mode ? 0.20 : 0.28, dark_mode ? 0.25 : 0.33, dark_mode ? 0.33 : 0.41);
    cairo_set_line_width(cr, 1.0);
    cairo_rectangle(cr, 0.5, 0.5, w - 1.0, h - 1.0);
    cairo_stroke(cr);

    double heat = (temp_c - 28.0) / 68.0;
    if (heat < 0.16) heat = 0.16;
    if (heat > 1.0)  heat = 1.0;

    double cx = w * 0.5;
    double scale = (double)h / 180.0;
    double base_y = show_temp_text ? (h - 46.0 * scale) : (h - 14.0 * scale);
    double max_h = (32.0 + heat * 84.0) * scale;
    double max_w = (22.0 + heat * 26.0) * scale;

    /* Brightness rises naturally as flame height grows */
    double bright = 0.72 + heat * 0.45;

    /* 1. Rising smoke wisps above flame */
    for (int i = 0; i < MAX_SMOKE; ++i) {
        const SmokePuff *p = &sim->smoke[i];
        double sx = cx + p->x * w * 0.55;
        double sy = (base_y - max_h * 0.72) - p->y * (base_y - 10.0 * scale) * 0.58;
        double sr = p->r * (w * 0.38);
        double alpha = p->life * (0.14 + heat * 0.14);
        if (alpha > 0.01 && sy > -sr) {
            cairo_set_source_rgba(cr, 0.52, 0.52, 0.54, alpha);
            cairo_arc(cr, sx, sy, sr, 0, 2.0 * M_PI);
            cairo_fill(cr);
        }
    }

    /* 2. Wood logs base */
    draw_logs(cr, cx, base_y, scale * (show_temp_text ? 1.0 : 0.45), heat);

    /* 3. Layered realistic organic flame tongues (back -> front) */
    double r_out = 0.90, g_out = 0.28, b_out = 0.04;
    if (temp_c >= danger_c)    { r_out = 0.96; g_out = 0.12; b_out = 0.05; }
    else if (temp_c >= crit_c) { r_out = 0.95; g_out = 0.22; b_out = 0.04; }
    else if (temp_c >= warn_c) { r_out = 0.95; g_out = 0.36; b_out = 0.05; }

    /* Back side tongues */
    cairo_set_source_rgba(cr, r_out * bright, g_out * 0.85, b_out, 0.95);
    draw_organic_tongue(cr, cx - max_w * 0.38, base_y, max_w * 0.52, max_h * 0.76, -4.0 * scale, sim->phase, 1.2);
    cairo_fill(cr);
    draw_organic_tongue(cr, cx + max_w * 0.38, base_y, max_w * 0.52, max_h * 0.73, 4.0 * scale, sim->phase, 2.7);
    cairo_fill(cr);

    /* Main outer flame body */
    cairo_set_source_rgba(cr, r_out * bright > 1.0 ? 1.0 : r_out * bright, g_out * bright > 1.0 ? 1.0 : g_out * bright, b_out, 0.98);
    draw_organic_tongue(cr, cx, base_y, max_w * 0.92, max_h, 0.0, sim->phase, 0.0);
    cairo_fill(cr);

    /* Mid golden-amber tongues (brighter as temperature rises) */
    double mg = (0.62 + heat * 0.22);
    cairo_set_source_rgba(cr, 1.0, mg, 0.08 + heat * 0.08, 0.96);
    draw_organic_tongue(cr, cx - max_w * 0.18, base_y, max_w * 0.44, max_h * 0.66, -1.5 * scale, sim->phase * 1.2, 0.8);
    cairo_fill(cr);
    draw_organic_tongue(cr, cx + max_w * 0.18, base_y, max_w * 0.44, max_h * 0.64, 1.5 * scale, sim->phase * 1.15, 2.0);
    cairo_fill(cr);
    draw_organic_tongue(cr, cx, base_y, max_w * 0.62, max_h * 0.78, 0.0, sim->phase * 1.25, 0.4);
    cairo_fill(cr);

    /* Inner white-yellow incandescent core (intensifies sharply with height/heat) */
    cairo_set_source_rgba(cr, 1.0, 0.90 + heat * 0.10, 0.36 + heat * 0.56, 0.96);
    draw_organic_tongue(cr, cx, base_y, max_w * 0.34, max_h * (0.40 + heat * 0.16), 0.0, sim->phase * 1.4, 1.7);
    cairo_fill(cr);

    /* 4. Rising hot embers / sparks */
    int spark_n = (int)(2 + heat * (MAX_SPARKS - 2));
    for (int i = 0; i < spark_n; ++i) {
        const Spark *sp = &sim->sparks[i];
        double ex = cx + sp->x * w * 0.45;
        double ey = (base_y - max_h * 0.55) - sp->y * max_h * 0.85;
        double er = (1.3 + heat * 1.0) * scale;
        if (sp->life > 0.05 && ey > 2.0) {
            cairo_set_source_rgba(cr, 1.0, 0.78, 0.22, sp->life);
            cairo_arc(cr, ex, ey, er, 0, 2.0 * M_PI);
            cairo_fill(cr);
        }
    }

    /* 5. Crisp temperature text right beneath the campfire */
    if (show_temp_text) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.1f°C", temp_c);
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 22.0 * scale);
        cairo_text_extents_t ext;
        cairo_text_extents(cr, buf, &ext);
        cairo_set_source_rgb(cr, 0.886, 0.910, 0.941); /* #E2E8F0 soft white */
        cairo_move_to(cr, cx - ext.width * 0.5, h - 12.0 * scale);
        cairo_show_text(cr, buf);
    }
}

GdkPixbuf *fire_render_tray_pixbuf(const FireSim *sim, int size, double temp_c,
                                   double warn_c, double crit_c, double danger_c) {
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(surf);

    /* Transparent background for taskbar/tray */
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    double heat = (temp_c - 28.0) / 68.0;
    if (heat < 0.18) heat = 0.18;
    if (heat > 1.0)  heat = 1.0;

    double cx = size * 0.5;
    double base_y = size - 5.0;
    double max_h = 8.0 + heat * (size - 14.0);
    double max_w = 7.0 + heat * (size * 0.34);
    double bright = 0.78 + heat * 0.32;

    /* Tiny smoke wisp at top */
    const SmokePuff *p = &sim->smoke[0];
    cairo_set_source_rgba(cr, 0.65, 0.65, 0.68, p->life * 0.45);
    cairo_arc(cr, cx + p->x * 10.0, base_y - max_h - 2.0 - p->y * 4.0, 2.2, 0, 2.0 * M_PI);
    cairo_fill(cr);

    /* Tiny crossed logs */
    cairo_set_line_width(cr, 3.0);
    cairo_set_source_rgb(cr, 0.42, 0.18, 0.10);
    cairo_move_to(cr, cx - 9.0, base_y + 1.0);
    cairo_line_to(cr, cx + 9.0, base_y + 3.5);
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, 0.28, 0.11, 0.06);
    cairo_move_to(cr, cx + 9.0, base_y + 1.0);
    cairo_line_to(cr, cx - 9.0, base_y + 3.5);
    cairo_stroke(cr);

    double r_out = 0.92, g_out = 0.30, b_out = 0.05;
    if (temp_c >= danger_c)    { r_out = 0.98; g_out = 0.12; b_out = 0.05; }
    else if (temp_c >= crit_c) { r_out = 0.96; g_out = 0.22; b_out = 0.04; }
    else if (temp_c >= warn_c) { r_out = 0.96; g_out = 0.38; b_out = 0.06; }

    cairo_set_source_rgba(cr, r_out * bright > 1.0 ? 1.0 : r_out * bright,
                              g_out * bright > 1.0 ? 1.0 : g_out * bright, b_out, 1.0);
    draw_organic_tongue(cr, cx, base_y, max_w, max_h, 0.0, sim->phase, 0.0);
    cairo_fill(cr);

    cairo_set_source_rgba(cr, 1.0, 0.68 + heat * 0.20, 0.10, 1.0);
    draw_organic_tongue(cr, cx, base_y, max_w * 0.64, max_h * 0.74, 0.0, sim->phase * 1.25, 0.8);
    cairo_fill(cr);

    cairo_set_source_rgba(cr, 1.0, 0.94, 0.45 + heat * 0.45, 1.0);
    draw_organic_tongue(cr, cx, base_y, max_w * 0.35, max_h * 0.45, 0.0, sim->phase * 1.4, 1.5);
    cairo_fill(cr);

    cairo_destroy(cr);
    GdkPixbuf *pb = gdk_pixbuf_get_from_surface(surf, 0, 0, size, size);
    cairo_surface_destroy(surf);
    return pb;
}
