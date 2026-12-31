#include "campfire_win.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRAY_SIZE 32

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

typedef struct {
    float x, y;
} Pt;

static float clamp01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static uint8_t to_u8(float v) {
    return (uint8_t)(clamp01(v) * 255.0f + 0.5f);
}

static float r01(void) {
    return (float)rand() / (float)RAND_MAX;
}

static void reset_smoke(SmokePuff *p, int stagger) {
    p->x = (r01() - 0.5f) * 0.28f;
    p->y = stagger ? r01() * 0.95f : 0.0f;
    p->vx = (r01() - 0.5f) * 0.08f;
    p->vy = 0.24f + r01() * 0.20f;
    p->r = 0.055f + r01() * 0.055f;
    p->life = stagger ? (1.0f - p->y) : 1.0f;
}

static void reset_spark(Spark *s, int stagger) {
    s->x = (r01() - 0.5f) * 0.32f;
    s->y = stagger ? r01() * 0.9f : 0.0f;
    s->vx = (r01() - 0.5f) * 0.16f;
    s->vy = 0.55f + r01() * 0.45f;
    s->life = stagger ? (1.0f - s->y) : 1.0f;
}

void fire_sim_init(FireSim *sim) {
    static int seeded = 0;
    if (!seeded) {
        srand((unsigned int)GetTickCount());
        seeded = 1;
    }
    sim->phase = 0.0f;
    for (int i = 0; i < MAX_SMOKE; ++i) reset_smoke(&sim->smoke[i], 1);
    for (int i = 0; i < MAX_SPARKS; ++i) reset_spark(&sim->sparks[i], 1);
    sim->initialized = 1;
}

void fire_sim_step(FireSim *sim, float dt, float heat, int animate) {
    if (!sim->initialized) fire_sim_init(sim);
    if (!animate) return;

    sim->phase += dt * (2.6f + heat * 3.8f);
    for (int i = 0; i < MAX_SMOKE; ++i) {
        SmokePuff *p = &sim->smoke[i];
        p->y += p->vy * dt * (0.7f + heat * 0.6f);
        p->x += (p->vx + sinf(sim->phase * 0.8f + (float)i) * 0.06f) * dt;
        p->r += dt * 0.045f;
        p->life -= dt * 0.42f;
        if (p->life <= 0.0f || p->y > 1.05f) reset_smoke(p, 0);
    }
    for (int i = 0; i < MAX_SPARKS; ++i) {
        Spark *s = &sim->sparks[i];
        s->y += s->vy * dt * (0.65f + heat * 0.9f);
        s->x += (s->vx + cosf(sim->phase * 1.6f + (float)i * 2.1f) * 0.08f) * dt;
        s->life -= dt * 0.78f;
        if (s->life <= 0.0f || s->y > 1.0f) reset_spark(s, 0);
    }
}

/* Straight-alpha Porter-Duff over blending (compatible with both opaque canvas & ARGB tray icon) */
static void blend_px_rgba(uint32_t *dst, float sr, float sg, float sb, float sa) {
    if (sa <= 0.001f) return;
    if (sa > 1.0f) sa = 1.0f;
    uint32_t p = *dst;
    float da = (float)((p >> 24) & 0xFFu) / 255.0f;
    float dr = (float)((p >> 16) & 0xFFu) / 255.0f;
    float dg = (float)((p >> 8) & 0xFFu) / 255.0f;
    float db = (float)(p & 0xFFu) / 255.0f;

    float inv = 1.0f - sa;
    float out_a = sa + da * inv;
    float out_r = 0.0f, out_g = 0.0f, out_b = 0.0f;
    if (out_a > 0.0001f) {
        out_r = (sr * sa + dr * da * inv) / out_a;
        out_g = (sg * sa + dg * da * inv) / out_a;
        out_b = (sb * sa + db * da * inv) / out_a;
    }
    *dst = ((uint32_t)to_u8(out_a) << 24) |
           ((uint32_t)to_u8(out_r) << 16) |
           ((uint32_t)to_u8(out_g) << 8) |
           (uint32_t)to_u8(out_b);
}

static void fill_circle_aa(uint32_t *px, int w, int h, float cx, float cy, float r,
                           float sr, float sg, float sb, float sa) {
    if (r <= 0.0f || sa <= 0.001f) return;
    int x0 = (int)floorf(cx - r - 1.0f);
    int x1 = (int)ceilf(cx + r + 1.0f);
    int y0 = (int)floorf(cy - r - 1.0f);
    int y1 = (int)ceilf(cy + r + 1.0f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= w) x1 = w - 1;
    if (y1 >= h) y1 = h - 1;

    for (int y = y0; y <= y1; ++y) {
        float dy = ((float)y + 0.5f) - cy;
        uint32_t *row = px + y * w;
        for (int x = x0; x <= x1; ++x) {
            float dx = ((float)x + 0.5f) - cx;
            float d = sqrtf(dx * dx + dy * dy);
            float cov = clamp01(r + 0.5f - d);
            if (cov > 0.0f) {
                blend_px_rgba(&row[x], sr, sg, sb, sa * cov);
            }
        }
    }
}

/* Anti-aliased polygon filler using 4-subrow coverage accumulation */
static void fill_poly_aa(uint32_t *px, int w, int h, const Pt *pts, int npts,
                         float *cov, float sr, float sg, float sb, float sa) {
    if (npts < 3 || sa <= 0.001f || !cov) return;

    float min_yf = pts[0].y, max_yf = pts[0].y;
    for (int i = 1; i < npts; ++i) {
        if (pts[i].y < min_yf) min_yf = pts[i].y;
        if (pts[i].y > max_yf) max_yf = pts[i].y;
    }
    int y0 = (int)floorf(min_yf);
    int y1 = (int)ceilf(max_yf);
    if (y0 < 0) y0 = 0;
    if (y1 >= h) y1 = h - 1;

    float xs[64];
    for (int y = y0; y <= y1; ++y) {
        memset(cov, 0, (size_t)w * sizeof(float));
        int touched_min = w, touched_max = -1;

        for (int sub = 0; sub < 4; ++sub) {
            float fy = (float)y + ((float)sub + 0.5f) * 0.25f;
            int nx = 0;
            for (int i = 0; i < npts; ++i) {
                int j = (i + 1) % npts;
                float ay = pts[i].y, by = pts[j].y;
                if ((ay <= fy && by > fy) || (by <= fy && ay > fy)) {
                    float t = (fy - ay) / (by - ay);
                    float xi = pts[i].x + t * (pts[j].x - pts[i].x);
                    if (nx < 64) xs[nx++] = xi;
                }
            }
            /* Insertion sort crossings */
            for (int i = 1; i < nx; ++i) {
                float key = xs[i];
                int k = i - 1;
                while (k >= 0 && xs[k] > key) {
                    xs[k + 1] = xs[k];
                    k--;
                }
                xs[k + 1] = key;
            }
            for (int k = 0; k + 1 < nx; k += 2) {
                float lx = xs[k], rx = xs[k + 1];
                if (rx <= 0.0f || lx >= (float)w || rx <= lx) continue;
                if (lx < 0.0f) lx = 0.0f;
                if (rx > (float)w) rx = (float)w;

                int ix0 = (int)floorf(lx);
                int ix1 = (int)floorf(rx);
                if (ix0 < touched_min) touched_min = ix0;
                if (ix1 > touched_max) touched_max = (ix1 < w) ? ix1 : (w - 1);

                if (ix0 == ix1) {
                    if (ix0 >= 0 && ix0 < w) cov[ix0] += (rx - lx) * 0.25f;
                } else {
                    if (ix0 >= 0 && ix0 < w) cov[ix0] += ((float)(ix0 + 1) - lx) * 0.25f;
                    for (int ix = ix0 + 1; ix < ix1; ++ix) {
                        if (ix >= 0 && ix < w) cov[ix] += 0.25f;
                    }
                    if (ix1 >= 0 && ix1 < w) cov[ix1] += (rx - (float)ix1) * 0.25f;
                }
            }
        }

        if (touched_max >= touched_min) {
            uint32_t *row = px + y * w;
            for (int x = touched_min; x <= touched_max; ++x) {
                if (cov[x] > 0.001f) {
                    blend_px_rgba(&row[x], sr, sg, sb, sa * clamp01(cov[x]));
                }
            }
        }
    }
}

static void eval_cubic(Pt p0, Pt p1, Pt p2, Pt p3, float t, Pt *out) {
    float u = 1.0f - t;
    float uu = u * u, tt = t * t;
    float uuu = uu * u, ttt = tt * t;
    out->x = uuu * p0.x + 3.0f * uu * t * p1.x + 3.0f * u * tt * p2.x + ttt * p3.x;
    out->y = uuu * p0.y + 3.0f * uu * t * p1.y + 3.0f * u * tt * p2.y + ttt * p3.y;
}

static void draw_organic_tongue(uint32_t *px, int w, int h, float *cov,
                                float cx, float base_y, float width, float height,
                                float sway, float phase, float seed,
                                float sr, float sg, float sb, float sa) {
    const int SEG = 14;
    Pt pts[32]; /* 15 + 14 = 29 vertices */
    int n = 0;

    Pt p0 = { cx - width * 0.52f, base_y };
    Pt tip = { cx + sway + sinf(phase + seed) * width * 0.18f, base_y - height };
    Pt l1 = { cx - width * 1.05f, base_y - height * 0.25f };
    Pt l2 = { cx - width * 0.50f + cosf(phase * 1.3f + seed) * width * 0.14f, base_y - height * 0.68f };
    Pt r1 = { cx + width * 0.55f + sinf(phase * 1.1f + seed) * width * 0.14f, base_y - height * 0.65f };
    Pt r2 = { cx + width * 1.05f, base_y - height * 0.24f };
    Pt p3 = { cx + width * 0.52f, base_y };

    for (int i = 0; i <= SEG; ++i) {
        eval_cubic(p0, l1, l2, tip, (float)i / (float)SEG, &pts[n++]);
    }
    for (int i = 1; i <= SEG; ++i) {
        eval_cubic(tip, r1, r2, p3, (float)i / (float)SEG, &pts[n++]);
    }
    fill_poly_aa(px, w, h, pts, n, cov, sr, sg, sb, sa);
}

static void build_rot_rect(Pt out[4], float cx, float cy,
                           float x0, float y0, float x1, float y1, float angle) {
    float c = cosf(angle), s = sinf(angle);
    float lx[4] = { x0, x1, x1, x0 };
    float ly[4] = { y0, y0, y1, y1 };
    for (int i = 0; i < 4; ++i) {
        out[i].x = cx + lx[i] * c - ly[i] * s;
        out[i].y = cy + lx[i] * s + ly[i] * c;
    }
}

static void draw_logs(uint32_t *px, int w, int h, float *cov,
                      float cx, float base_y, float scale, float heat) {
    float lw = 38.0f * scale;
    float lh = 8.5f * scale;
    float cy = base_y + 4.0f * scale;
    Pt rect[4];

    /* Back log */
    build_rot_rect(rect, cx, cy, -lw, -lh * 0.5f, lw, lh * 0.5f, -0.22f);
    fill_poly_aa(px, w, h, rect, 4, cov, 0.24f, 0.11f, 0.06f, 1.0f);
    build_rot_rect(rect, cx, cy, -lw, -lh * 0.5f, lw, -lh * 0.18f, -0.22f);
    fill_poly_aa(px, w, h, rect, 4, cov, 0.34f, 0.16f, 0.09f, 1.0f);

    /* Front log + glowing ember edge */
    build_rot_rect(rect, cx, cy, -lw, -lh * 0.5f, lw, lh * 0.5f, 0.22f);
    fill_poly_aa(px, w, h, rect, 4, cov, 0.30f, 0.13f, 0.07f, 1.0f);
    build_rot_rect(rect, cx, cy, -lw * 0.45f, -lh * 0.5f, lw * 0.45f, -lh * 0.24f, 0.22f);
    fill_poly_aa(px, w, h, rect, 4, cov, 0.95f, 0.42f, 0.10f, 0.35f + heat * 0.55f);
}

void fire_draw_gdi(HDC hdc, const FireSim *sim, RECT rc, float temp_c,
                   float warn_c, float crit_c, float danger_c, int dark_mode) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 2 || h <= 2) return;

    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; /* top-down */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void *bits = NULL;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP hBmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    float *cov = (float *)malloc((size_t)w * sizeof(float));
    if (!memDC || !hBmp || !bits || !cov) {
        if (cov) free(cov);
        if (hBmp) DeleteObject(hBmp);
        if (memDC) DeleteDC(memDC);
        return;
    }

    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, hBmp);
    uint32_t *px = (uint32_t *)bits;

    /* Solid dark slate panel background + 1px border (matches Linux Cairo theme) */
    uint32_t bg = dark_mode ? 0xFF0F172Au : 0xFF1E293Bu;
    uint32_t border = dark_mode ? 0xFF334155u : 0xFF475569u;
    int total = w * h;
    for (int i = 0; i < total; ++i) px[i] = bg;
    for (int x = 0; x < w; ++x) {
        px[x] = border;
        px[(h - 1) * w + x] = border;
    }
    for (int y = 0; y < h; ++y) {
        px[y * w] = border;
        px[y * w + (w - 1)] = border;
    }

    float heat = (temp_c - 28.0f) / 68.0f;
    if (heat < 0.16f) heat = 0.16f;
    if (heat > 1.0f)  heat = 1.0f;

    float cx = (float)w * 0.5f;
    float scale = (float)h / 180.0f;
    float base_y = (float)h - 46.0f * scale;
    float max_h = (32.0f + heat * 84.0f) * scale;
    float max_w = (22.0f + heat * 26.0f) * scale;
    float bright = 0.72f + heat * 0.45f;

    /* 1. Soft translucent rising smoke wisps */
    for (int i = 0; i < MAX_SMOKE; ++i) {
        const SmokePuff *p = &sim->smoke[i];
        float sx = cx + p->x * (float)w * 0.55f;
        float sy = (base_y - max_h * 0.72f) - p->y * (base_y - 10.0f * scale) * 0.58f;
        float sr = p->r * ((float)w * 0.38f);
        float alpha = p->life * (0.14f + heat * 0.14f);
        if (alpha > 0.01f && sy > -sr) {
            fill_circle_aa(px, w, h, sx, sy, sr, 0.52f, 0.52f, 0.54f, alpha);
        }
    }

    /* 2. Crossed firewood logs */
    draw_logs(px, w, h, cov, cx, base_y, scale, heat);

    /* 3. Layered organic flame tongues */
    float r_out = 0.90f, g_out = 0.28f, b_out = 0.04f;
    if (temp_c >= danger_c)    { r_out = 0.96f; g_out = 0.12f; b_out = 0.05f; }
    else if (temp_c >= crit_c) { r_out = 0.95f; g_out = 0.22f; b_out = 0.04f; }
    else if (temp_c >= warn_c) { r_out = 0.95f; g_out = 0.36f; b_out = 0.05f; }

    draw_organic_tongue(px, w, h, cov, cx - max_w * 0.38f, base_y, max_w * 0.52f, max_h * 0.76f,
                        -4.0f * scale, sim->phase, 1.2f, clamp01(r_out * bright), g_out * 0.85f, b_out, 0.95f);
    draw_organic_tongue(px, w, h, cov, cx + max_w * 0.38f, base_y, max_w * 0.52f, max_h * 0.73f,
                        4.0f * scale, sim->phase, 2.7f, clamp01(r_out * bright), g_out * 0.85f, b_out, 0.95f);

    draw_organic_tongue(px, w, h, cov, cx, base_y, max_w * 0.92f, max_h,
                        0.0f, sim->phase, 0.0f, clamp01(r_out * bright), clamp01(g_out * bright), b_out, 0.98f);

    float mg = 0.62f + heat * 0.22f;
    float mb = 0.08f + heat * 0.08f;
    draw_organic_tongue(px, w, h, cov, cx - max_w * 0.18f, base_y, max_w * 0.44f, max_h * 0.66f,
                        -1.5f * scale, sim->phase * 1.2f, 0.8f, 1.0f, mg, mb, 0.96f);
    draw_organic_tongue(px, w, h, cov, cx + max_w * 0.18f, base_y, max_w * 0.44f, max_h * 0.64f,
                        1.5f * scale, sim->phase * 1.15f, 2.0f, 1.0f, mg, mb, 0.96f);
    draw_organic_tongue(px, w, h, cov, cx, base_y, max_w * 0.62f, max_h * 0.78f,
                        0.0f, sim->phase * 1.25f, 0.4f, 1.0f, mg, mb, 0.96f);

    draw_organic_tongue(px, w, h, cov, cx, base_y, max_w * 0.34f, max_h * (0.40f + heat * 0.16f),
                        0.0f, sim->phase * 1.4f, 1.7f, 1.0f, 0.90f + heat * 0.10f, 0.36f + heat * 0.56f, 0.96f);

    /* 4. Rising hot embers / sparks */
    int spark_n = (int)(2 + heat * (MAX_SPARKS - 2));
    for (int i = 0; i < spark_n; ++i) {
        const Spark *sp = &sim->sparks[i];
        float ex = cx + sp->x * (float)w * 0.45f;
        float ey = (base_y - max_h * 0.55f) - sp->y * max_h * 0.85f;
        float er = (1.3f + heat * 1.0f) * scale;
        if (sp->life > 0.05f && ey > 2.0f) {
            fill_circle_aa(px, w, h, ex, ey, er, 1.0f, 0.78f, 0.22f, sp->life);
        }
    }

    /* 5. Temperature text underneath the campfire (with comma decimal for Turkish-style readout) */
    wchar_t tbuf[32];
    swprintf(tbuf, 32, L"%.1f\u00B0C", temp_c);
    for (int i = 0; tbuf[i] != L'\0'; ++i) {
        if (tbuf[i] == L'.') tbuf[i] = L',';
    }

    int font_h = (int)(23.0f * scale);
    if (font_h < 15) font_h = 15;
    HFONT font = CreateFontW(font_h, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HFONT oldFont = (HFONT)SelectObject(memDC, font);
    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, RGB(226, 232, 240));
    RECT tr = { 0, (LONG)(h - 34.0f * scale), w, (LONG)(h - 6.0f * scale) };
    DrawTextW(memDC, tbuf, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    /* Single flicker-free blit to destination */
    BitBlt(hdc, rc.left, rc.top, w, h, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldFont);
    DeleteObject(font);
    SelectObject(memDC, oldBmp);
    DeleteObject(hBmp);
    DeleteDC(memDC);
    free(cov);
}

HICON fire_create_tray_icon(const FireSim *sim, float temp_c,
                            float warn_c, float crit_c, float danger_c) {
    BITMAPV5HEADER bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bV5Size = sizeof(BITMAPV5HEADER);
    bi.bV5Width = TRAY_SIZE;
    bi.bV5Height = -TRAY_SIZE;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void *bits = NULL;
    HDC hdc = GetDC(NULL);
    HBITMAP hColor = CreateDIBSection(hdc, (BITMAPINFO *)&bi, DIB_RGB_COLORS, &bits, NULL, 0);
    ReleaseDC(NULL, hdc);
    if (!hColor || !bits) {
        if (hColor) DeleteObject(hColor);
        return NULL;
    }

    uint32_t *px = (uint32_t *)bits;
    ZeroMemory(px, TRAY_SIZE * TRAY_SIZE * sizeof(uint32_t));
    float cov[TRAY_SIZE];

    float heat = (temp_c - 28.0f) / 68.0f;
    if (heat < 0.18f) heat = 0.18f;
    if (heat > 1.0f)  heat = 1.0f;

    float cx = (float)TRAY_SIZE * 0.5f;
    float base_y = (float)TRAY_SIZE - 5.0f;
    float max_h = 8.0f + heat * ((float)TRAY_SIZE - 14.0f);
    float max_w = 7.0f + heat * ((float)TRAY_SIZE * 0.34f);
    float bright = 0.78f + heat * 0.32f;

    /* Tiny smoke wisp */
    const SmokePuff *p = &sim->smoke[0];
    fill_circle_aa(px, TRAY_SIZE, TRAY_SIZE,
                   cx + p->x * 10.0f, base_y - max_h - 2.0f - p->y * 4.0f, 2.2f,
                   0.65f, 0.65f, 0.68f, p->life * 0.45f);

    /* Crossed logs */
    Pt rect[4];
    build_rot_rect(rect, cx, base_y + 2.0f, -9.5f, -1.5f, 9.5f, 1.5f, 0.14f);
    fill_poly_aa(px, TRAY_SIZE, TRAY_SIZE, rect, 4, cov, 0.42f, 0.18f, 0.10f, 1.0f);
    build_rot_rect(rect, cx, base_y + 2.0f, -9.5f, -1.5f, 9.5f, 1.5f, -0.14f);
    fill_poly_aa(px, TRAY_SIZE, TRAY_SIZE, rect, 4, cov, 0.28f, 0.11f, 0.06f, 1.0f);

    float r_out = 0.92f, g_out = 0.30f, b_out = 0.05f;
    if (temp_c >= danger_c)    { r_out = 0.98f; g_out = 0.12f; b_out = 0.05f; }
    else if (temp_c >= crit_c) { r_out = 0.96f; g_out = 0.22f; b_out = 0.04f; }
    else if (temp_c >= warn_c) { r_out = 0.96f; g_out = 0.38f; b_out = 0.06f; }

    draw_organic_tongue(px, TRAY_SIZE, TRAY_SIZE, cov, cx, base_y, max_w, max_h,
                        0.0f, sim->phase, 0.0f, clamp01(r_out * bright), clamp01(g_out * bright), b_out, 1.0f);
    draw_organic_tongue(px, TRAY_SIZE, TRAY_SIZE, cov, cx, base_y, max_w * 0.64f, max_h * 0.74f,
                        0.0f, sim->phase * 1.25f, 0.8f, 1.0f, 0.68f + heat * 0.20f, 0.10f, 1.0f);
    draw_organic_tongue(px, TRAY_SIZE, TRAY_SIZE, cov, cx, base_y, max_w * 0.35f, max_h * 0.45f,
                        0.0f, sim->phase * 1.4f, 1.5f, 1.0f, 0.94f, 0.45f + heat * 0.45f, 1.0f);

    /* Zeroed monochrome mask prevents random transparent pixels */
    uint8_t mask_bits[TRAY_SIZE * (TRAY_SIZE / 8)];
    ZeroMemory(mask_bits, sizeof(mask_bits));
    HBITMAP hMask = CreateBitmap(TRAY_SIZE, TRAY_SIZE, 1, 1, mask_bits);

    ICONINFO ii;
    ZeroMemory(&ii, sizeof(ii));
    ii.fIcon = TRUE;
    ii.hbmMask = hMask;
    ii.hbmColor = hColor;
    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hColor);
    if (hMask) DeleteObject(hMask);
    return hIcon;
}
