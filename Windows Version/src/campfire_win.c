#include "campfire_win.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define TRAY_SIZE 32

static float r01(void) { return (float)rand() / (float)RAND_MAX; }

static void reset_smoke(SmokePuff *p, int stagger) {
    p->x = (r01() - 0.5f) * 0.30f;
    p->y = stagger ? r01() * 0.9f : 0.0f;
    p->vx = (r01() - 0.5f) * 0.08f;
    p->vy = 0.24f + r01() * 0.20f;
    p->r = 0.055f + r01() * 0.055f;
    p->life = stagger ? (1.0f - p->y) : 1.0f;
}

static void reset_spark(Spark *s, int stagger) {
    s->x = (r01() - 0.5f) * 0.34f;
    s->y = stagger ? r01() * 0.9f : 0.0f;
    s->vx = (r01() - 0.5f) * 0.16f;
    s->vy = 0.55f + r01() * 0.45f;
    s->life = stagger ? (1.0f - s->y) : 1.0f;
}

void fire_sim_init(FireSim *sim) {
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
        p->x += (p->vx + sinf(sim->phase * 0.8f + i) * 0.06f) * dt;
        p->r += dt * 0.045f;
        p->life -= dt * 0.42f;
        if (p->life <= 0.0f || p->y > 1.05f) reset_smoke(p, 0);
    }
    for (int i = 0; i < MAX_SPARKS; ++i) {
        Spark *s = &sim->sparks[i];
        s->y += s->vy * dt * (0.65f + heat * 0.9f);
        s->x += (s->vx + cosf(sim->phase * 1.6f + i * 2.1f) * 0.08f) * dt;
        s->life -= dt * 0.78f;
        if (s->life <= 0.0f || s->y > 1.0f) reset_spark(s, 0);
    }
}

static void draw_flame_poly(HDC hdc, float cx, float base_y, float w, float h,
                            float phase, float seed, COLORREF col) {
    POINT pts[9];
    float sway = sinf(phase + seed) * w * 0.16f;
    pts[0].x = (LONG)(cx - w * 0.55f); pts[0].y = (LONG)base_y;
    pts[1].x = (LONG)(cx - w * 0.66f); pts[1].y = (LONG)(base_y - h * 0.30f);
    pts[2].x = (LONG)(cx - w * 0.38f + cosf(phase * 1.2f + seed) * w * 0.12f); pts[2].y = (LONG)(base_y - h * 0.64f);
    pts[3].x = (LONG)(cx - w * 0.12f + sway * 0.7f); pts[3].y = (LONG)(base_y - h * 0.86f);
    pts[4].x = (LONG)(cx + sway); pts[4].y = (LONG)(base_y - h);
    pts[5].x = (LONG)(cx + w * 0.14f + sway * 0.6f); pts[5].y = (LONG)(base_y - h * 0.82f);
    pts[6].x = (LONG)(cx + w * 0.40f + sinf(phase * 1.1f + seed) * w * 0.12f); pts[6].y = (LONG)(base_y - h * 0.60f);
    pts[7].x = (LONG)(cx + w * 0.66f); pts[7].y = (LONG)(base_y - h * 0.28f);
    pts[8].x = (LONG)(cx + w * 0.55f); pts[8].y = (LONG)base_y;

    HBRUSH br = CreateSolidBrush(col);
    HPEN pen = CreatePen(PS_NULL, 0, col);
    HGDIOBJ oldB = SelectObject(hdc, br);
    HGDIOBJ oldP = SelectObject(hdc, pen);
    Polygon(hdc, pts, 9);
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(br);
    DeleteObject(pen);
}

void fire_draw_gdi(HDC hdc, const FireSim *sim, RECT rc, float temp_c,
                   float warn_c, float crit_c, float danger_c, int dark_mode) {
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    COLORREF bg = dark_mode ? RGB(15, 23, 42) : RGB(30, 41, 59);
    HBRUSH bgBr = CreateSolidBrush(bg);
    FillRect(hdc, &rc, bgBr);
    DeleteObject(bgBr);

    HPEN border = CreatePen(PS_SOLID, 1, dark_mode ? RGB(51, 65, 85) : RGB(71, 85, 105));
    HGDIOBJ oldP = SelectObject(hdc, border);
    HGDIOBJ oldB = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(border);

    float heat = (temp_c - 28.0f) / 68.0f;
    if (heat < 0.16f) heat = 0.16f;
    if (heat > 1.0f)  heat = 1.0f;

    float cx = rc.left + w * 0.5f;
    float base_y = rc.bottom - 44.0f;
    float max_h = 26.0f + heat * 78.0f;
    float max_w = 20.0f + heat * 24.0f;

    /* Rising smoke puffs */
    for (int i = 0; i < MAX_SMOKE; ++i) {
        const SmokePuff *p = &sim->smoke[i];
        int sx = (int)(cx + p->x * w * 0.45f);
        int sy = (int)((base_y - max_h * 0.72f) - p->y * (h * 0.42f));
        int sr = (int)(p->r * w * 0.25f);
        if (sr < 2) sr = 2;
        int shade = dark_mode ? (int)(62 + p->life * 44) : (int)(85 + p->life * 55);
        HBRUSH sb = CreateSolidBrush(RGB(shade, shade, shade + 4));
        HPEN sp = CreatePen(PS_NULL, 0, 0);
        HGDIOBJ ob = SelectObject(hdc, sb), op = SelectObject(hdc, sp);
        Ellipse(hdc, sx - sr, sy - sr, sx + sr, sy + sr);
        SelectObject(hdc, ob); SelectObject(hdc, op);
        DeleteObject(sb); DeleteObject(sp);
    }

    /* Crossed firewood logs */
    HPEN log1 = CreatePen(PS_SOLID, 9, RGB(78, 34, 18));
    HPEN log2 = CreatePen(PS_SOLID, 9, RGB(108, 48, 24));
    HGDIOBJ op = SelectObject(hdc, log1);
    MoveToEx(hdc, (int)(cx - 38), (int)(base_y + 1), NULL);
    LineTo(hdc, (int)(cx + 38), (int)(base_y + 11));
    SelectObject(hdc, log2);
    MoveToEx(hdc, (int)(cx + 38), (int)(base_y + 1), NULL);
    LineTo(hdc, (int)(cx - 38), (int)(base_y + 11));
    SelectObject(hdc, op);
    DeleteObject(log1); DeleteObject(log2);

    COLORREF outer = RGB(228, 86, 18);
    if (temp_c >= danger_c)    outer = RGB(240, 34, 24);
    else if (temp_c >= crit_c) outer = RGB(236, 58, 16);
    else if (temp_c >= warn_c) outer = RGB(242, 98, 18);

    int mg = (int)(160 + heat * 56);
    int cb = (int)(96 + heat * 135);
    COLORREF mid  = RGB(255, mg > 255 ? 255 : mg, 24);
    COLORREF core = RGB(255, 242, cb > 255 ? 255 : cb);

    /* Layered organic flame tongues */
    draw_flame_poly(hdc, cx - max_w * 0.36f, base_y, max_w * 0.50f, max_h * 0.72f, sim->phase, 1.3f, outer);
    draw_flame_poly(hdc, cx + max_w * 0.36f, base_y, max_w * 0.50f, max_h * 0.70f, sim->phase, 2.5f, outer);
    draw_flame_poly(hdc, cx, base_y, max_w * 0.90f, max_h, sim->phase, 0.0f, outer);
    draw_flame_poly(hdc, cx, base_y, max_w * 0.60f, max_h * 0.76f, sim->phase * 1.25f, 0.6f, mid);
    draw_flame_poly(hdc, cx, base_y, max_w * 0.32f, max_h * (0.40f + heat * 0.14f), sim->phase * 1.4f, 1.7f, core);

    /* Rising sparks */
    int spark_n = (int)(2 + heat * (MAX_SPARKS - 2));
    for (int i = 0; i < spark_n; ++i) {
        const Spark *sp = &sim->sparks[i];
        int ex = (int)(cx + sp->x * w * 0.38f);
        int ey = (int)((base_y - max_h * 0.5f) - sp->y * max_h * 0.85f);
        if (sp->life > 0.1f && ey > rc.top + 4) {
            HBRUSH eb = CreateSolidBrush(RGB(255, 200, 60));
            HPEN ep = CreatePen(PS_NULL, 0, 0);
            HGDIOBJ ob = SelectObject(hdc, eb), opp = SelectObject(hdc, ep);
            Ellipse(hdc, ex - 2, ey - 2, ex + 2, ey + 2);
            SelectObject(hdc, ob); SelectObject(hdc, opp);
            DeleteObject(eb); DeleteObject(ep);
        }
    }

    /* Crisp °C readout directly underneath the campfire */
    wchar_t tbuf[32];
    swprintf(tbuf, 32, L"%.1f°C", temp_c);
    HFONT font = CreateFontW(22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HGDIOBJ oldF = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(226, 232, 240));
    RECT tr = { rc.left, rc.bottom - 34, rc.right, rc.bottom - 6 };
    DrawTextW(hdc, tbuf, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldF);
    DeleteObject(font);
}

static void set_px(uint32_t *px, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (x < 0 || x >= TRAY_SIZE || y < 0 || y >= TRAY_SIZE) return;
    px[y * TRAY_SIZE + x] = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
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

    float heat = (temp_c - 28.0f) / 68.0f;
    if (heat < 0.18f) heat = 0.18f;
    if (heat > 1.0f)  heat = 1.0f;

    uint8_t oR = 230, oG = 86, oB = 18;
    if (temp_c >= danger_c)    { oR = 240; oG = 32; oB = 24; }
    else if (temp_c >= crit_c) { oR = 236; oG = 58; oB = 16; }
    else if (temp_c >= warn_c) { oR = 242; oG = 98; oB = 18; }

    float baseY = 0.80f;
    float maxH = 0.24f + heat * 0.56f;
    for (int y = 0; y < TRAY_SIZE; ++y) {
        for (int x = 0; x < TRAY_SIZE; ++x) {
            float nx = (x + 0.5f) / (float)TRAY_SIZE;
            float ny = (y + 0.5f) / (float)TRAY_SIZE;
            if (ny >= 0.72f && ny <= 0.88f) {
                int b1 = (fabsf(ny - (0.76f + (nx - 0.16f) * 0.14f)) < 0.048f) && nx >= 0.18f && nx <= 0.82f;
                int b2 = (fabsf(ny - (0.85f - (nx - 0.16f) * 0.14f)) < 0.048f) && nx >= 0.18f && nx <= 0.82f;
                if (b1 || b2) { set_px(px, x, y, b1 ? 108 : 76, b1 ? 48 : 34, b1 ? 24 : 18, 255); continue; }
            }
            float dy = baseY - ny;
            if (dy < 0.0f || dy > maxH) continue;
            float t = dy / maxH;
            float sway = sinf(t * 4.5f + sim->phase) * 0.04f * t;
            float dx = fabsf(nx - 0.50f - sway);
            float wO = (0.26f + heat * 0.14f) * powf(1.0f - t, 0.55f);
            float tM = t / 0.76f; if (tM > 1.0f) tM = 1.0f;
            float wM = (0.17f + heat * 0.09f) * powf(1.0f - tM, 0.60f);
            float tC = t / 0.50f; if (tC > 1.0f) tC = 1.0f;
            float wC = (0.10f + heat * 0.05f) * powf(1.0f - tC, 0.70f);
            if (t <= 0.50f && dx <= wC)      set_px(px, x, y, 255, 242, (uint8_t)(100 + heat * 130), 255);
            else if (t <= 0.76f && dx <= wM) set_px(px, x, y, 255, (uint8_t)(165 + heat * 50), 24, 255);
            else if (dx <= wO)               set_px(px, x, y, oR, oG, oB, 255);
        }
    }

    HBITMAP hMask = CreateBitmap(TRAY_SIZE, TRAY_SIZE, 1, 1, NULL);
    ICONINFO ii = { TRUE, 0, 0, hMask, hColor };
    HICON hIcon = CreateIconIndirect(&ii);
    DeleteObject(hColor);
    if (hMask) DeleteObject(hMask);
    return hIcon;
}
