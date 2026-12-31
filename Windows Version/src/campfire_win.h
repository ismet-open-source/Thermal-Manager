#ifndef CAMPFIRE_WIN_H
#define CAMPFIRE_WIN_H

#include <windows.h>

#define MAX_SMOKE 14
#define MAX_SPARKS 10

typedef struct {
    float x, y, vx, vy, r, life;
} SmokePuff;

typedef struct {
    float x, y, vx, vy, life;
} Spark;

typedef struct {
    float phase;
    SmokePuff smoke[MAX_SMOKE];
    Spark sparks[MAX_SPARKS];
    int initialized;
} FireSim;

void fire_sim_init(FireSim *sim);
void fire_sim_step(FireSim *sim, float dt, float heat, int animate);
void fire_draw_gdi(HDC hdc, const FireSim *sim, RECT rc, float temp_c,
                   float warn_c, float crit_c, float danger_c, int dark_mode);
HICON fire_create_tray_icon(const FireSim *sim, float temp_c,
                            float warn_c, float crit_c, float danger_c);

#endif
