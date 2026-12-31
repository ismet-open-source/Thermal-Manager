/*
 * Thermal Manager v0.3.0 — Windows C Edition (Win32 API)
 * Zero external runtime dependencies
 */

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "campfire_win.h"
#include "i18n.h"

#define WM_TRAYICON       (WM_USER + 1)
#define ID_TIMER_ANIM     1
#define ID_TRAY_OPEN      1001
#define ID_TRAY_QUIT      1002

#define IDC_TABBAR        1999
#define IDC_CANVAS        2000
#define IDC_LBL_STATUS    2001
#define IDC_LBL_INFO1     2002
#define IDC_LBL_INFO2     2003
#define IDC_BTN_WARM      2004
#define IDC_BTN_COOL      2005
#define IDC_LBL_COUNTDOWN 2006
#define IDC_BTN_CANCEL    2007

#define IDC_LBL_LANG      2010
#define IDC_COMBO_LANG    2011
#define IDC_CHK_DARK      2012
#define IDC_CHK_ANIM      2013
#define IDC_LBL_WARN      2014
#define IDC_EDIT_WARN     2015
#define IDC_UD_WARN       2016
#define IDC_LBL_CRIT      2017
#define IDC_EDIT_CRIT     2018
#define IDC_UD_CRIT       2019
#define IDC_LBL_DANGER    2020
#define IDC_EDIT_DANGER   2021
#define IDC_UD_DANGER     2022
#define IDC_CHK_SHUTDOWN  2023
#define IDC_CHK_DRYRUN    2024
#define IDC_BTN_QUIT      2025
#define IDC_LBL_HINT      2026

#define CLIENT_W          380
#define CLIENT_H          470
#define TABBAR_H          40

typedef struct {
    int lang_idx;
    int dark_mode;
    int animate;
    int shutdown_enabled;
    int dry_run;
    int quitting;
    int active_tab;
    float warn_c, crit_c, danger_c;
    int danger_ticks, countdown_s;
    int sim_offset;
    int cpu_load_pct;
    float temp_c;
    FireSim fire;
} State;

static State g = {
    0, 1, 1, 0, 1, 0, 0,
    70.0f, 85.0f, 95.0f,
    0, -1, 0, 20, 45.6f, {0}
};

static NOTIFYICONDATAW g_nid;
static HICON g_tray_icon = NULL;
static HICON g_app_icon = NULL;
static UINT g_msg_taskbar_created = 0;

static HWND g_hwnd = NULL;
static HWND g_tabbar = NULL;
static HWND g_canvas = NULL;
static HWND g_lbl_status, g_lbl_info1, g_lbl_info2, g_btn_warm, g_btn_cool, g_lbl_cd, g_btn_cancel;
static HWND g_lbl_lang, g_combo_lang, g_chk_dark, g_chk_anim;
static HWND g_lbl_warn, g_edit_warn, g_ud_warn;
static HWND g_lbl_crit, g_edit_crit, g_ud_crit;
static HWND g_lbl_danger, g_edit_danger, g_ud_danger;
static HWND g_chk_sd, g_chk_dry, g_lbl_hint, g_btn_quit;

static HBRUSH g_dark_br = NULL;
static HBRUSH g_card_br = NULL;
static HBRUSH g_light_br = NULL;
static HBRUSH g_light_card_br = NULL;
static HFONT g_font_ui = NULL;
static HFONT g_font_bold = NULL;
static HFONT g_font_small = NULL;

static int g_tab0_right = 100;
static int g_tab1_right = 200;
static int g_updating_ui = 0;
static int g_cancel_visible = 0;

static void utf8_to_w(const char *s, wchar_t *out, int cap) {
    if (!out || cap <= 0) return;
    if (!s || s[0] == '\0') { out[0] = L'\0'; return; }
    int written = MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
    if (written == 0) out[0] = L'\0';
}

static void set_text_if_changed(HWND h, const wchar_t *txt) {
    if (!h || !txt) return;
    wchar_t cur[256];
    cur[0] = L'\0';
    GetWindowTextW(h, cur, 256);
    if (wcscmp(cur, txt) != 0) {
        SetWindowTextW(h, txt);
    }
}

static void format_temp_w(float val, wchar_t *out, int cap) {
    swprintf(out, (size_t)cap, L"%.1f\u00B0C", val);
    for (int i = 0; out[i] != L'\0'; ++i) {
        if (out[i] == L'.') out[i] = L',';
    }
}

static const LocaleEntry *L(void) {
    if (g.lang_idx < 0 || g.lang_idx >= LOCALE_COUNT) return &LOCALES[0];
    return &LOCALES[g.lang_idx];
}

static void apply_titlebar_theme(HWND hwnd, int dark) {
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT (WINAPI *DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);
    DwmSetWindowAttributeFn fn =
        (DwmSetWindowAttributeFn)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (fn) {
        BOOL use_dark = dark ? TRUE : FALSE;
        /* 20: Win11 / Win10 2004+, 19: older Win10 */
        if (FAILED(fn(hwnd, 20, &use_dark, sizeof(use_dark)))) {
            fn(hwnd, 19, &use_dark, sizeof(use_dark));
        }
    }
    FreeLibrary(dwm);
}

static float sample_temp(void) {
    static ULONGLONG pI = 0, pK = 0, pU = 0;
    FILETIME fI, fK, fU;
    float load = 0.20f;
    if (GetSystemTimes(&fI, &fK, &fU)) {
        ULONGLONG i = ((ULONGLONG)fI.dwHighDateTime << 32) | fI.dwLowDateTime;
        ULONGLONG k = ((ULONGLONG)fK.dwHighDateTime << 32) | fK.dwLowDateTime;
        ULONGLONG u = ((ULONGLONG)fU.dwHighDateTime << 32) | fU.dwLowDateTime;
        if (pI != 0) {
            /* On Windows, kernel time includes idle time */
            ULONGLONG tot = (k - pK) + (u - pU);
            if (tot > 0) {
                load = 1.0f - (float)(i - pI) / (float)tot;
            }
        }
        pI = i; pK = k; pU = u;
    }
    if (load < 0.0f) load = 0.0f;
    if (load > 1.0f) load = 1.0f;
    g.cpu_load_pct = (int)(load * 100.0f + 0.5f);

    float t = 36.0f + load * 48.0f + (float)g.sim_offset;
    if (t < 25.0f) t = 25.0f;
    if (t > 110.0f) t = 110.0f;
    return t;
}

static void update_monitor_status(void) {
    const LocaleEntry *loc = L();
    wchar_t w1[128], w2[128], full[256], tbuf[32];

    const char *st = (g.temp_c >= g.danger_c) ? loc->st_danger
                   : (g.temp_c >= g.crit_c)   ? loc->st_critical
                   : (g.temp_c >= g.warn_c)   ? loc->st_warning
                   : loc->st_normal;
    utf8_to_w(loc->lbl_status, w1, 128);
    utf8_to_w(st, w2, 128);
    swprintf(full, 256, L"%ls: %ls", w1, w2);
    set_text_if_changed(g_lbl_status, full);

    format_temp_w(g.temp_c, tbuf, 32);
    if (strcmp(loc->code, "tr") == 0) {
        if (g.sim_offset != 0) {
            swprintf(full, 256, L"CPU Y\u00FCk\u00FC: %%%d  \u2014  ~%ls  (Test: %+d\u00B0C)",
                     g.cpu_load_pct, tbuf, g.sim_offset);
        } else {
            swprintf(full, 256, L"CPU Y\u00FCk\u00FC: %%%d  \u2014  ~%ls",
                     g.cpu_load_pct, tbuf);
        }
        set_text_if_changed(g_lbl_info1, full);
        set_text_if_changed(g_lbl_info2,
            L"Not: Windows'ta s\u00FCr\u00FCc\u00FCs\u00FCz donan\u0131m sens\u00F6r\u00FC yerine CPU y\u00FCk tahmini kullan\u0131l\u0131r.");
    } else {
        if (g.sim_offset != 0) {
            swprintf(full, 256, L"CPU Load: %d%%  \u2014  ~%ls  (Test: %+d\u00B0C)",
                     g.cpu_load_pct, tbuf, g.sim_offset);
        } else {
            swprintf(full, 256, L"CPU Load: %d%%  \u2014  ~%ls",
                     g.cpu_load_pct, tbuf);
        }
        set_text_if_changed(g_lbl_info1, full);
        set_text_if_changed(g_lbl_info2,
            L"Note: Estimated from CPU load (no kernel sensor driver on Windows).");
    }
}

static void update_tab_visibility(void) {
    int mon = (g.active_tab == 0) ? SW_SHOW : SW_HIDE;
    int set = (g.active_tab == 1) ? SW_SHOW : SW_HIDE;
    int show_cancel = (g.active_tab == 0 && g.countdown_s >= 0) ? SW_SHOW : SW_HIDE;
    g_cancel_visible = (g.countdown_s >= 0) ? 1 : 0;

    ShowWindow(g_canvas, mon);
    ShowWindow(g_lbl_status, mon);
    ShowWindow(g_lbl_info1, mon);
    ShowWindow(g_lbl_info2, mon);
    ShowWindow(g_btn_warm, mon);
    ShowWindow(g_btn_cool, mon);
    ShowWindow(g_lbl_cd, mon);
    ShowWindow(g_btn_cancel, show_cancel);

    ShowWindow(g_lbl_lang, set);
    ShowWindow(g_combo_lang, set);
    ShowWindow(g_chk_dark, set);
    ShowWindow(g_chk_anim, set);
    ShowWindow(g_lbl_warn, set);
    ShowWindow(g_edit_warn, set);
    ShowWindow(g_ud_warn, set);
    ShowWindow(g_lbl_crit, set);
    ShowWindow(g_edit_crit, set);
    ShowWindow(g_ud_crit, set);
    ShowWindow(g_lbl_danger, set);
    ShowWindow(g_edit_danger, set);
    ShowWindow(g_ud_danger, set);
    ShowWindow(g_chk_sd, set);
    ShowWindow(g_chk_dry, set);
    ShowWindow(g_lbl_hint, set);
    ShowWindow(g_btn_quit, set);

    InvalidateRect(g_hwnd, NULL, TRUE);
    if (g_tabbar) InvalidateRect(g_tabbar, NULL, FALSE);
}

static void refresh_texts(void) {
    const LocaleEntry *loc = L();
    wchar_t w1[128];

    update_monitor_status();

    utf8_to_w(loc->lbl_lang, w1, 128);       set_text_if_changed(g_lbl_lang, w1);
    utf8_to_w(loc->lbl_dark, w1, 128);       set_text_if_changed(g_chk_dark, w1);
    utf8_to_w(loc->lbl_anim, w1, 128);       set_text_if_changed(g_chk_anim, w1);
    utf8_to_w(loc->lbl_warn_lim, w1, 128);   set_text_if_changed(g_lbl_warn, w1);
    utf8_to_w(loc->lbl_crit_lim, w1, 128);   set_text_if_changed(g_lbl_crit, w1);
    utf8_to_w(loc->lbl_danger_lim, w1, 128); set_text_if_changed(g_lbl_danger, w1);
    utf8_to_w(loc->lbl_shutdown, w1, 128);   set_text_if_changed(g_chk_sd, w1);
    utf8_to_w(loc->lbl_dryrun, w1, 128);     set_text_if_changed(g_chk_dry, w1);
    utf8_to_w(loc->lbl_tray_hint, w1, 128);  set_text_if_changed(g_lbl_hint, w1);
    utf8_to_w(loc->btn_cancel_sd, w1, 128);  set_text_if_changed(g_btn_cancel, w1);
    utf8_to_w(loc->menu_quit, w1, 128);      set_text_if_changed(g_btn_quit, w1);

    if (g_tabbar) InvalidateRect(g_tabbar, NULL, FALSE);
}

static void sync_threshold_edit(HWND edit, HWND ud, int val) {
    wchar_t buf[16];
    swprintf(buf, 16, L"%d", val);
    g_updating_ui = 1;
    SetWindowTextW(edit, buf);
    SendMessageW(ud, UDM_SETPOS32, 0, (LPARAM)val);
    g_updating_ui = 0;
}

static void read_threshold_edit(HWND edit, int min_v, int max_v, float *target, int clamp_back) {
    if (g_updating_ui) return;
    wchar_t buf[32];
    buf[0] = L'\0';
    GetWindowTextW(edit, buf, 32);
    int len = (int)wcslen(buf);
    if (len == 0) {
        if (clamp_back) {
            HWND ud = (edit == g_edit_warn) ? g_ud_warn : (edit == g_edit_crit) ? g_ud_crit : g_ud_danger;
            sync_threshold_edit(edit, ud, (int)(*target));
        }
        return;
    }
    int v = _wtoi(buf);
    if (v >= min_v && v <= max_v) {
        *target = (float)v;
        update_monitor_status();
    } else if (clamp_back) {
        if (v < min_v) v = min_v;
        if (v > max_v) v = max_v;
        *target = (float)v;
        HWND ud = (edit == g_edit_warn) ? g_ud_warn : (edit == g_edit_crit) ? g_ud_crit : g_ud_danger;
        sync_threshold_edit(edit, ud, v);
        update_monitor_status();
    }
}

static void update_tray(void) {
    HICON ic = fire_create_tray_icon(&g.fire, g.temp_c, g.warn_c, g.crit_c, g.danger_c);
    if (ic) {
        wchar_t tbuf[32];
        format_temp_w(g.temp_c, tbuf, 32);
        g_nid.hIcon = ic;
        swprintf(g_nid.szTip, 128, L"Thermal Manager \u2014 %ls", tbuf);
        Shell_NotifyIconW(NIM_MODIFY, &g_nid);
        if (g_tray_icon) DestroyIcon(g_tray_icon);
        g_tray_icon = ic;
    }
}

static void show_tray_menu(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);
    wchar_t wo[128], wq[128];
    utf8_to_w(L()->menu_open, wo, 128);
    utf8_to_w(L()->menu_quit, wq, 128);
    HMENU m = CreatePopupMenu();
    if (!m) return;
    AppendMenuW(m, MF_STRING, ID_TRAY_OPEN, wo);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_TRAY_QUIT, wq);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
    DestroyMenu(m);
}

static void apply_font(HWND h, HFONT f) {
    if (h && f) SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE);
}

static LRESULT CALLBACK TabBarProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;

        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP hBmp = CreateCompatibleBitmap(hdc, w, h);
        HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, hBmp);

        COLORREF col_header = g.dark_mode ? RGB(30, 41, 59)  : RGB(226, 232, 240);
        COLORREF col_active = g.dark_mode ? RGB(15, 23, 42)  : RGB(241, 245, 249);
        COLORREF col_border = g.dark_mode ? RGB(51, 65, 85)  : RGB(203, 213, 225);
        COLORREF col_accent = g.dark_mode ? RGB(56, 189, 248) : RGB(2, 132, 199);
        COLORREF col_txt_in = g.dark_mode ? RGB(148, 163, 184) : RGB(71, 85, 105);

        HBRUSH brHeader = CreateSolidBrush(col_header);
        HBRUSH brActive = CreateSolidBrush(col_active);
        HBRUSH brBorder = CreateSolidBrush(col_border);
        HBRUSH brAccent = CreateSolidBrush(col_accent);

        FillRect(memDC, &rc, brHeader);
        RECT line = { 0, h - 1, w, h };
        FillRect(memDC, &line, brBorder);

        wchar_t t0[64], t1[64];
        utf8_to_w(L()->tab_monitor, t0, 64);
        utf8_to_w(L()->tab_settings, t1, 64);

        HFONT f0 = (g.active_tab == 0) ? g_font_bold : g_font_ui;
        HFONT f1 = (g.active_tab == 1) ? g_font_bold : g_font_ui;
        SIZE s0 = {0}, s1 = {0};

        HGDIOBJ oldF = SelectObject(memDC, f0);
        GetTextExtentPoint32W(memDC, t0, (int)wcslen(t0), &s0);
        int w0 = s0.cx + 36;
        if (w0 < 92) w0 = 92;
        if (w0 > w / 2) w0 = w / 2;

        SelectObject(memDC, f1);
        GetTextExtentPoint32W(memDC, t1, (int)wcslen(t1), &s1);
        int w1 = s1.cx + 36;
        if (w1 < 92) w1 = 92;
        if (w0 + w1 > w) w1 = w - w0;

        g_tab0_right = w0;
        g_tab1_right = w0 + w1;

        SetBkMode(memDC, TRANSPARENT);

        RECT r0 = { 0, 0, w0, h };
        if (g.active_tab == 0) {
            FillRect(memDC, &r0, brActive);
            RECT acc = { 0, h - 2, w0, h };
            FillRect(memDC, &acc, brAccent);
        }
        SelectObject(memDC, f0);
        SetTextColor(memDC, (g.active_tab == 0) ? col_accent : col_txt_in);
        DrawTextW(memDC, t0, -1, &r0, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        RECT r1 = { w0, 0, w0 + w1, h };
        if (g.active_tab == 1) {
            FillRect(memDC, &r1, brActive);
            RECT acc = { w0, h - 2, w0 + w1, h };
            FillRect(memDC, &acc, brAccent);
        }
        SelectObject(memDC, f1);
        SetTextColor(memDC, (g.active_tab == 1) ? col_accent : col_txt_in);
        DrawTextW(memDC, t1, -1, &r1, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);

        SelectObject(memDC, oldF);
        SelectObject(memDC, oldBmp);
        DeleteObject(hBmp);
        DeleteDC(memDC);
        DeleteObject(brHeader);
        DeleteObject(brActive);
        DeleteObject(brBorder);
        DeleteObject(brAccent);

        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = (int)(short)LOWORD(lParam);
        int target = g.active_tab;
        if (x >= 0 && x < g_tab0_right) target = 0;
        else if (x >= g_tab0_right && x < g_tab1_right) target = 1;
        if (target != g.active_tab) {
            g.active_tab = target;
            update_tab_visibility();
        }
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK CanvasProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        fire_draw_gdi(hdc, &g.fire, rc, g.temp_c, g.warn_c, g.crit_c, g.danger_c, g.dark_mode);
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_UPDOWN_CLASS };
        InitCommonControlsEx(&icc);

        g_dark_br       = CreateSolidBrush(RGB(15, 23, 42));
        g_card_br       = CreateSolidBrush(RGB(30, 41, 59));
        g_light_br      = CreateSolidBrush(RGB(241, 245, 249));
        g_light_card_br = CreateSolidBrush(RGB(255, 255, 255));

        g_font_ui = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        g_font_bold = CreateFontW(-13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        g_font_small = CreateFontW(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

        RECT cr;
        GetClientRect(hwnd, &cr);
        int cw = cr.right;
        HINSTANCE hInst = (HINSTANCE)GetWindowLongPtrW(hwnd, GWLP_HINSTANCE);

        g_tabbar = CreateWindowW(L"ThermalTabBarV3", L"", WS_CHILD | WS_VISIBLE,
                                 0, 0, cw, TABBAR_H, hwnd, (HMENU)IDC_TABBAR, hInst, NULL);

        /* ---- Tab 1: Monitor ---- */
        g_canvas = CreateWindowW(L"ThermalCanvasV3", L"", WS_CHILD | WS_VISIBLE,
                                 16, 54, cw - 32, 200, hwnd, (HMENU)IDC_CANVAS, hInst, NULL);

        g_lbl_status = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTER,
                                     16, 264, cw - 32, 24, hwnd, (HMENU)IDC_LBL_STATUS, hInst, NULL);
        g_lbl_info1 = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTER,
                                    16, 294, cw - 32, 20, hwnd, (HMENU)IDC_LBL_INFO1, hInst, NULL);
        g_lbl_info2 = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTER,
                                    16, 318, cw - 32, 34, hwnd, (HMENU)IDC_LBL_INFO2, hInst, NULL);

        g_btn_warm = CreateWindowW(L"BUTTON", L"+10\u00B0C (Test)", WS_CHILD | BS_OWNERDRAW,
                                   44, 358, 138, 32, hwnd, (HMENU)IDC_BTN_WARM, hInst, NULL);
        g_btn_cool = CreateWindowW(L"BUTTON", L"-10\u00B0C (Test)", WS_CHILD | BS_OWNERDRAW,
                                   198, 358, 138, 32, hwnd, (HMENU)IDC_BTN_COOL, hInst, NULL);
        g_lbl_cd = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTER,
                                 16, 398, cw - 32, 22, hwnd, (HMENU)IDC_LBL_COUNTDOWN, hInst, NULL);
        g_btn_cancel = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_OWNERDRAW,
                                     90, 424, 200, 32, hwnd, (HMENU)IDC_BTN_CANCEL, hInst, NULL);

        /* ---- Tab 2: Settings ---- */
        g_lbl_lang = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTERIMAGE,
                                   20, 56, 105, 24, hwnd, (HMENU)IDC_LBL_LANG, hInst, NULL);
        g_combo_lang = CreateWindowW(L"COMBOBOX", L"",
                                     WS_CHILD | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL,
                                     130, 54, cw - 150, 260, hwnd, (HMENU)IDC_COMBO_LANG, hInst, NULL);
        for (int i = 0; i < LOCALE_COUNT; ++i) {
            wchar_t wn[64];
            utf8_to_w(LOCALES[i].name, wn, 64);
            SendMessageW(g_combo_lang, CB_ADDSTRING, 0, (LPARAM)wn);
        }
        SendMessageW(g_combo_lang, CB_SETCURSEL, 0, 0);
        SendMessageW(g_combo_lang, CB_SETITEMHEIGHT, (WPARAM)-1, 22);

        g_chk_dark = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_AUTOCHECKBOX,
                                   20, 94, cw - 40, 24, hwnd, (HMENU)IDC_CHK_DARK, hInst, NULL);
        SendMessageW(g_chk_dark, BM_SETCHECK, BST_CHECKED, 0);

        g_chk_anim = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_AUTOCHECKBOX,
                                   20, 124, cw - 40, 24, hwnd, (HMENU)IDC_CHK_ANIM, hInst, NULL);
        SendMessageW(g_chk_anim, BM_SETCHECK, BST_CHECKED, 0);

        /* Editable thresholds (matching Linux spin buttons) */
        g_lbl_warn = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTERIMAGE,
                                   20, 172, 222, 24, hwnd, (HMENU)IDC_LBL_WARN, hInst, NULL);
        g_edit_warn = CreateWindowW(L"EDIT", L"70", WS_CHILD | WS_BORDER | ES_NUMBER | ES_CENTER,
                                    250, 172, 92, 24, hwnd, (HMENU)IDC_EDIT_WARN, hInst, NULL);
        g_ud_warn = CreateWindowW(UPDOWN_CLASSW, L"", WS_CHILD | UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS,
                                  0, 0, 0, 0, hwnd, (HMENU)IDC_UD_WARN, hInst, NULL);
        SendMessageW(g_ud_warn, UDM_SETBUDDY, (WPARAM)g_edit_warn, 0);
        SendMessageW(g_ud_warn, UDM_SETRANGE32, 40, 100);
        SendMessageW(g_ud_warn, UDM_SETPOS32, 0, (LPARAM)70);

        g_lbl_crit = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTERIMAGE,
                                   20, 204, 222, 24, hwnd, (HMENU)IDC_LBL_CRIT, hInst, NULL);
        g_edit_crit = CreateWindowW(L"EDIT", L"85", WS_CHILD | WS_BORDER | ES_NUMBER | ES_CENTER,
                                    250, 204, 92, 24, hwnd, (HMENU)IDC_EDIT_CRIT, hInst, NULL);
        g_ud_crit = CreateWindowW(UPDOWN_CLASSW, L"", WS_CHILD | UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS,
                                  0, 0, 0, 0, hwnd, (HMENU)IDC_UD_CRIT, hInst, NULL);
        SendMessageW(g_ud_crit, UDM_SETBUDDY, (WPARAM)g_edit_crit, 0);
        SendMessageW(g_ud_crit, UDM_SETRANGE32, 50, 110);
        SendMessageW(g_ud_crit, UDM_SETPOS32, 0, (LPARAM)85);

        g_lbl_danger = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTERIMAGE,
                                     20, 236, 222, 24, hwnd, (HMENU)IDC_LBL_DANGER, hInst, NULL);
        g_edit_danger = CreateWindowW(L"EDIT", L"95", WS_CHILD | WS_BORDER | ES_NUMBER | ES_CENTER,
                                      250, 236, 92, 24, hwnd, (HMENU)IDC_EDIT_DANGER, hInst, NULL);
        g_ud_danger = CreateWindowW(UPDOWN_CLASSW, L"", WS_CHILD | UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS,
                                    0, 0, 0, 0, hwnd, (HMENU)IDC_UD_DANGER, hInst, NULL);
        SendMessageW(g_ud_danger, UDM_SETBUDDY, (WPARAM)g_edit_danger, 0);
        SendMessageW(g_ud_danger, UDM_SETRANGE32, 60, 120);
        SendMessageW(g_ud_danger, UDM_SETPOS32, 0, (LPARAM)95);

        g_chk_sd = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_AUTOCHECKBOX,
                                 20, 284, cw - 40, 24, hwnd, (HMENU)IDC_CHK_SHUTDOWN, hInst, NULL);
        g_chk_dry = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_AUTOCHECKBOX,
                                  20, 314, cw - 40, 24, hwnd, (HMENU)IDC_CHK_DRYRUN, hInst, NULL);
        SendMessageW(g_chk_dry, BM_SETCHECK, BST_CHECKED, 0);

        g_btn_quit = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_OWNERDRAW,
                                   20, 382, cw - 40, 32, hwnd, (HMENU)IDC_BTN_QUIT, hInst, NULL);
        g_lbl_hint = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTER,
                                   20, 424, cw - 40, 34, hwnd, (HMENU)IDC_LBL_HINT, hInst, NULL);

        apply_font(g_lbl_status, g_font_bold);
        apply_font(g_lbl_info1, g_font_ui);
        apply_font(g_lbl_info2, g_font_small);
        apply_font(g_btn_warm, g_font_ui);
        apply_font(g_btn_cool, g_font_ui);
        apply_font(g_lbl_cd, g_font_bold);
        apply_font(g_btn_cancel, g_font_ui);
        apply_font(g_lbl_lang, g_font_ui);
        apply_font(g_combo_lang, g_font_ui);
        apply_font(g_chk_dark, g_font_ui);
        apply_font(g_chk_anim, g_font_ui);
        apply_font(g_lbl_warn, g_font_ui);
        apply_font(g_edit_warn, g_font_ui);
        apply_font(g_lbl_crit, g_font_ui);
        apply_font(g_edit_crit, g_font_ui);
        apply_font(g_lbl_danger, g_font_ui);
        apply_font(g_edit_danger, g_font_ui);
        apply_font(g_chk_sd, g_font_ui);
        apply_font(g_chk_dry, g_font_ui);
        apply_font(g_btn_quit, g_font_ui);
        apply_font(g_lbl_hint, g_font_small);

        apply_titlebar_theme(hwnd, g.dark_mode);
        fire_sim_init(&g.fire);
        g.temp_c = sample_temp();
        refresh_texts();
        update_tab_visibility();
        SetTimer(hwnd, ID_TIMER_ANIM, 70, NULL);
        return 0;
    }
    case WM_ERASEBKGND: {
        RECT r;
        GetClientRect(hwnd, &r);
        FillRect((HDC)wParam, &r, g.dark_mode ? g_dark_br : g_light_br);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (g.active_tab == 1) {
            RECT cr;
            GetClientRect(hwnd, &cr);
            HBRUSH sep = CreateSolidBrush(g.dark_mode ? RGB(51, 65, 85) : RGB(203, 213, 225));
            RECT s1 = { 20, 159, cr.right - 20, 160 };
            RECT s2 = { 20, 271, cr.right - 20, 272 };
            FillRect(hdc, &s1, sep);
            FillRect(hdc, &s2, sep);
            DeleteObject(sep);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *mis = (MEASUREITEMSTRUCT *)lParam;
        if (mis && mis->CtlType == ODT_COMBOBOX) {
            mis->itemHeight = 22;
            return TRUE;
        }
        break;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *dis = (DRAWITEMSTRUCT *)lParam;
        if (!dis) break;

        if (dis->CtlType == ODT_BUTTON) {
            int pressed = (dis->itemState & ODS_SELECTED) != 0;
            int is_cancel = (dis->CtlID == IDC_BTN_CANCEL);
            COLORREF bg, border, fg;
            if (is_cancel) {
                bg     = g.dark_mode ? (pressed ? RGB(153, 27, 27) : RGB(127, 29, 29))
                                     : (pressed ? RGB(254, 202, 202) : RGB(254, 226, 226));
                border = g.dark_mode ? RGB(239, 68, 68) : RGB(220, 38, 38);
                fg     = g.dark_mode ? RGB(254, 226, 226) : RGB(153, 27, 27);
            } else {
                bg     = g.dark_mode ? (pressed ? RGB(51, 65, 85) : RGB(30, 41, 59))
                                     : (pressed ? RGB(226, 232, 240) : RGB(255, 255, 255));
                border = g.dark_mode ? RGB(71, 85, 105) : RGB(203, 213, 225);
                fg     = g.dark_mode ? RGB(226, 232, 240) : RGB(15, 23, 42);
            }

            HBRUSH br = CreateSolidBrush(bg);
            HPEN pen = CreatePen(PS_SOLID, 1, border);
            HGDIOBJ oldB = SelectObject(dis->hDC, br);
            HGDIOBJ oldP = SelectObject(dis->hDC, pen);
            Rectangle(dis->hDC, dis->rcItem.left, dis->rcItem.top, dis->rcItem.right, dis->rcItem.bottom);
            SelectObject(dis->hDC, oldB);
            SelectObject(dis->hDC, oldP);
            DeleteObject(br);
            DeleteObject(pen);

            wchar_t txt[128];
            txt[0] = L'\0';
            GetWindowTextW(dis->hwndItem, txt, 128);
            SetBkMode(dis->hDC, TRANSPARENT);
            SetTextColor(dis->hDC, fg);
            HGDIOBJ oldF = SelectObject(dis->hDC, g_font_ui);
            DrawTextW(dis->hDC, txt, -1, &dis->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dis->hDC, oldF);
            return TRUE;
        }

        if (dis->CtlType == ODT_COMBOBOX) {
            if (dis->itemID == (UINT)-1) return TRUE;
            int selected = ((dis->itemState & ODS_SELECTED) != 0) &&
                           ((dis->itemState & ODS_COMBOBOXEDIT) == 0);
            COLORREF bg = selected
                ? (g.dark_mode ? RGB(2, 132, 199) : RGB(186, 230, 253))
                : (g.dark_mode ? RGB(30, 41, 59)  : RGB(255, 255, 255));
            COLORREF fg = g.dark_mode ? RGB(226, 232, 240) : RGB(15, 23, 42);

            HBRUSH br = CreateSolidBrush(bg);
            FillRect(dis->hDC, &dis->rcItem, br);
            DeleteObject(br);

            wchar_t txt[128];
            txt[0] = L'\0';
            LRESULT len = SendMessageW(dis->hwndItem, CB_GETLBTEXTLEN, dis->itemID, 0);
            if (len > 0 && len < 127) {
                SendMessageW(dis->hwndItem, CB_GETLBTEXT, dis->itemID, (LPARAM)txt);
            }

            RECT tr = dis->rcItem;
            tr.left += 6;
            SetBkMode(dis->hDC, TRANSPARENT);
            SetTextColor(dis->hDC, fg);
            HGDIOBJ oldF = SelectObject(dis->hDC, g_font_ui);
            DrawTextW(dis->hDC, txt, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dis->hDC, oldF);
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLORSTATIC: {
        HDC h = (HDC)wParam;
        HWND ctrl = (HWND)lParam;
        if (ctrl == g_lbl_cd) {
            SetTextColor(h, g.dark_mode ? RGB(248, 113, 113) : RGB(185, 28, 28));
        } else if (ctrl == g_lbl_info2 || ctrl == g_lbl_hint) {
            SetTextColor(h, g.dark_mode ? RGB(148, 163, 184) : RGB(71, 85, 105));
        } else {
            SetTextColor(h, g.dark_mode ? RGB(226, 232, 240) : RGB(15, 23, 42));
        }
        SetBkColor(h, g.dark_mode ? RGB(15, 23, 42) : RGB(241, 245, 249));
        return (LRESULT)(g.dark_mode ? g_dark_br : g_light_br);
    }
    case WM_CTLCOLORBTN: {
        SetBkColor((HDC)wParam, g.dark_mode ? RGB(15, 23, 42) : RGB(241, 245, 249));
        return (LRESULT)(g.dark_mode ? g_dark_br : g_light_br);
    }
    case WM_CTLCOLOREDIT: {
        HDC h = (HDC)wParam;
        SetTextColor(h, g.dark_mode ? RGB(226, 232, 240) : RGB(15, 23, 42));
        SetBkColor(h, g.dark_mode ? RGB(30, 41, 59) : RGB(255, 255, 255));
        return (LRESULT)(g.dark_mode ? g_card_br : g_light_card_br);
    }
    case WM_CTLCOLORLISTBOX: {
        HDC h = (HDC)wParam;
        SetTextColor(h, g.dark_mode ? RGB(226, 232, 240) : RGB(15, 23, 42));
        SetBkColor(h, g.dark_mode ? RGB(30, 41, 59) : RGB(255, 255, 255));
        return (LRESULT)(g.dark_mode ? g_card_br : g_light_card_br);
    }
    case WM_TIMER:
        if (wParam == ID_TIMER_ANIM) {
            static int tick = 0;
            tick++;
            float heat = (g.temp_c - 28.0f) / 68.0f;
            if (heat < 0.16f) heat = 0.16f;
            if (heat > 1.0f)  heat = 1.0f;
            fire_sim_step(&g.fire, 0.07f, heat, g.animate);

            if (tick % 14 == 0) {
                int prev_cd_vis = g_cancel_visible;
                g.temp_c = sample_temp();

                if (g.shutdown_enabled && g.temp_c >= g.danger_c) {
                    if (++g.danger_ticks >= 10 && g.countdown_s < 0) g.countdown_s = 15;
                } else {
                    g.danger_ticks = 0;
                }

                if (g.countdown_s > 0) {
                    g.countdown_s--;
                } else if (g.countdown_s == 0) {
                    g.countdown_s = -1;
                    if (!g.dry_run && g.shutdown_enabled) {
                        ShellExecuteW(NULL, L"open", L"shutdown.exe", L"/s /t 0 /f", NULL, SW_HIDE);
                    }
                }

                if (g.countdown_s >= 0) {
                    wchar_t wp[64], cb[128];
                    utf8_to_w(g.dry_run ? L()->lbl_dry_prefix : L()->lbl_sd_prefix, wp, 64);
                    swprintf(cb, 128, L"%ls: %d s", wp, g.countdown_s);
                    set_text_if_changed(g_lbl_cd, cb);
                } else {
                    set_text_if_changed(g_lbl_cd, L"");
                }

                update_monitor_status();
                int new_cd_vis = (g.countdown_s >= 0) ? 1 : 0;
                if (new_cd_vis != prev_cd_vis) {
                    g_cancel_visible = new_cd_vis;
                    ShowWindow(g_btn_cancel, (g.active_tab == 0 && new_cd_vis) ? SW_SHOW : SW_HIDE);
                }
            }

            if (tick % 2 == 0) update_tray();
            if (IsWindowVisible(hwnd) && g.active_tab == 0 && g_canvas) {
                InvalidateRect(g_canvas, NULL, FALSE);
            }
        }
        return 0;
    case WM_TRAYICON:
        if (lParam == WM_LBUTTONUP) {
            if (IsWindowVisible(hwnd)) {
                ShowWindow(hwnd, SW_HIDE);
            } else {
                ShowWindow(hwnd, SW_SHOW);
                SetForegroundWindow(hwnd);
            }
        } else if (lParam == WM_RBUTTONUP) {
            show_tray_menu(hwnd);
        }
        return 0;
    case WM_COMMAND: {
        WORD id = LOWORD(wParam);
        WORD code = HIWORD(wParam);
        switch (id) {
        case ID_TRAY_OPEN:
            ShowWindow(hwnd, SW_SHOW);
            SetForegroundWindow(hwnd);
            break;
        case ID_TRAY_QUIT:
        case IDC_BTN_QUIT:
            g.quitting = 1;
            DestroyWindow(hwnd);
            break;
        case IDC_BTN_WARM:
            g.sim_offset += 10;
            if (g.sim_offset > 80) g.sim_offset = 80;
            g.temp_c = sample_temp();
            update_monitor_status();
            update_tray();
            if (g_canvas) InvalidateRect(g_canvas, NULL, FALSE);
            break;
        case IDC_BTN_COOL:
            g.sim_offset -= 10;
            if (g.sim_offset < -40) g.sim_offset = -40;
            g.temp_c = sample_temp();
            update_monitor_status();
            update_tray();
            if (g_canvas) InvalidateRect(g_canvas, NULL, FALSE);
            break;
        case IDC_BTN_CANCEL:
            g.countdown_s = -1;
            g.danger_ticks = 0;
            g_cancel_visible = 0;
            set_text_if_changed(g_lbl_cd, L"");
            ShowWindow(g_btn_cancel, SW_HIDE);
            break;
        case IDC_COMBO_LANG:
            if (code == CBN_SELCHANGE) {
                g.lang_idx = (int)SendMessageW(g_combo_lang, CB_GETCURSEL, 0, 0);
                refresh_texts();
            }
            break;
        case IDC_EDIT_WARN:
            if (code == EN_CHANGE)    read_threshold_edit(g_edit_warn, 40, 100, &g.warn_c, 0);
            if (code == EN_KILLFOCUS) read_threshold_edit(g_edit_warn, 40, 100, &g.warn_c, 1);
            break;
        case IDC_EDIT_CRIT:
            if (code == EN_CHANGE)    read_threshold_edit(g_edit_crit, 50, 110, &g.crit_c, 0);
            if (code == EN_KILLFOCUS) read_threshold_edit(g_edit_crit, 50, 110, &g.crit_c, 1);
            break;
        case IDC_EDIT_DANGER:
            if (code == EN_CHANGE)    read_threshold_edit(g_edit_danger, 60, 120, &g.danger_c, 0);
            if (code == EN_KILLFOCUS) read_threshold_edit(g_edit_danger, 60, 120, &g.danger_c, 1);
            break;
        case IDC_CHK_DARK:
            g.dark_mode = (SendMessageW(g_chk_dark, BM_GETCHECK, 0, 0) == BST_CHECKED);
            apply_titlebar_theme(hwnd, g.dark_mode);
            RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
            break;
        case IDC_CHK_ANIM:
            g.animate = (SendMessageW(g_chk_anim, BM_GETCHECK, 0, 0) == BST_CHECKED);
            break;
        case IDC_CHK_SHUTDOWN:
            g.shutdown_enabled = (SendMessageW(g_chk_sd, BM_GETCHECK, 0, 0) == BST_CHECKED);
            if (!g.shutdown_enabled) {
                g.countdown_s = -1;
                g.danger_ticks = 0;
                g_cancel_visible = 0;
                set_text_if_changed(g_lbl_cd, L"");
                ShowWindow(g_btn_cancel, SW_HIDE);
            }
            break;
        case IDC_CHK_DRYRUN:
            g.dry_run = (SendMessageW(g_chk_dry, BM_GETCHECK, 0, 0) == BST_CHECKED);
            break;
        }
        return 0;
    }
    case WM_CLOSE:
        if (!g.quitting) {
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, ID_TIMER_ANIM);
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        if (g_tray_icon) { DestroyIcon(g_tray_icon); g_tray_icon = NULL; }
        if (g_app_icon)  { DestroyIcon(g_app_icon);  g_app_icon = NULL; }
        if (g_dark_br)       { DeleteObject(g_dark_br); g_dark_br = NULL; }
        if (g_card_br)       { DeleteObject(g_card_br); g_card_br = NULL; }
        if (g_light_br)      { DeleteObject(g_light_br); g_light_br = NULL; }
        if (g_light_card_br) { DeleteObject(g_light_card_br); g_light_card_br = NULL; }
        if (g_font_ui)       { DeleteObject(g_font_ui); g_font_ui = NULL; }
        if (g_font_bold)     { DeleteObject(g_font_bold); g_font_bold = NULL; }
        if (g_font_small)    { DeleteObject(g_font_small); g_font_small = NULL; }
        PostQuitMessage(0);
        return 0;
    default:
        if (g_msg_taskbar_created != 0 && msg == g_msg_taskbar_created) {
            Shell_NotifyIconW(NIM_ADD, &g_nid);
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    (void)hPrev; (void)lpCmd; (void)nShow;

    g_msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSW wcTab = {0};
    wcTab.lpfnWndProc = TabBarProc;
    wcTab.hInstance = hInst;
    wcTab.lpszClassName = L"ThermalTabBarV3";
    wcTab.hCursor = LoadCursorW(NULL, IDC_ARROW);
    if (!RegisterClassW(&wcTab)) {
        MessageBoxW(NULL, L"Failed to register tab bar window class.", L"Thermal Manager", MB_ICONERROR);
        return 1;
    }

    WNDCLASSW wcCanvas = {0};
    wcCanvas.lpfnWndProc = CanvasProc;
    wcCanvas.hInstance = hInst;
    wcCanvas.lpszClassName = L"ThermalCanvasV3";
    wcCanvas.hCursor = LoadCursorW(NULL, IDC_ARROW);
    if (!RegisterClassW(&wcCanvas)) {
        MessageBoxW(NULL, L"Failed to register canvas window class.", L"Thermal Manager", MB_ICONERROR);
        return 1;
    }

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"ThermalManagerCWinV3";
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    if (!RegisterClassW(&wc)) {
        MessageBoxW(NULL, L"Failed to register main window class.", L"Thermal Manager", MB_ICONERROR);
        return 1;
    }

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT wr = { 0, 0, CLIENT_W, CLIENT_H };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int win_w = wr.right - wr.left;
    int win_h = wr.bottom - wr.top;
    int pos_x = (GetSystemMetrics(SM_CXSCREEN) - win_w) / 2;
    int pos_y = (GetSystemMetrics(SM_CYSCREEN) - win_h) / 2;
    if (pos_x < 0) pos_x = 0;
    if (pos_y < 0) pos_y = 0;

    g_hwnd = CreateWindowExW(
        0, L"ThermalManagerCWinV3",
        L"Thermal Manager v0.3.0",
        style,
        pos_x, pos_y, win_w, win_h,
        NULL, NULL, hInst, NULL
    );
    if (!g_hwnd) {
        wchar_t err[128];
        swprintf(err, 128, L"Failed to create window (error %lu).", (unsigned long)GetLastError());
        MessageBoxW(NULL, err, L"Thermal Manager", MB_ICONERROR);
        return 1;
    }

    g_app_icon = fire_create_tray_icon(&g.fire, g.temp_c, g.warn_c, g.crit_c, g.danger_c);
    if (g_app_icon) {
        SendMessageW(g_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)g_app_icon);
        SendMessageW(g_hwnd, WM_SETICON, ICON_BIG, (LPARAM)g_app_icon);
    }

    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_tray_icon = fire_create_tray_icon(&g.fire, g.temp_c, g.warn_c, g.crit_c, g.danger_c);
    g_nid.hIcon = g_tray_icon;
    wcsncpy(g_nid.szTip, L"Thermal Manager", 127);
    g_nid.szTip[127] = L'\0';
    Shell_NotifyIconW(NIM_ADD, &g_nid);

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
