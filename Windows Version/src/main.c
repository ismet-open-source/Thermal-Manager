/*
 * Thermal Manager v0.2.0 — Windows C Edition (Win32 API)
 * Signed Release Build — Zero external dependencies
 */

#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <stdio.h>
#include <math.h>
#include "campfire_win.h"
#include "i18n.h"

#define WM_TRAYICON       (WM_USER + 1)
#define ID_TIMER_ANIM     1
#define ID_TRAY_OPEN      1001
#define ID_TRAY_QUIT      1002

#define IDC_TAB           2000
#define IDC_LBL_STATUS    2001
#define IDC_BTN_WARM      2002
#define IDC_BTN_COOL      2003
#define IDC_LBL_COUNTDOWN 2004
#define IDC_BTN_CANCEL    2005
#define IDC_COMBO_LANG    2010
#define IDC_CHK_DARK      2011
#define IDC_CHK_ANIM      2012
#define IDC_CHK_SHUTDOWN  2013
#define IDC_CHK_DRYRUN    2014
#define IDC_BTN_QUIT      2015
#define IDC_LBL_LANG      2016
#define IDC_LBL_HINT      2017

typedef struct {
    int lang_idx;
    int dark_mode;
    int animate;
    int shutdown_enabled;
    int dry_run;
    int quitting;
    float warn_c, crit_c, danger_c;
    int danger_ticks, countdown_s;
    int sim_offset;
    float temp_c;
    FireSim fire;
} State;

static State g = { 0, 1, 1, 0, 1, 0, 70.0f, 85.0f, 95.0f, 0, -1, 0, 44.0f, {0} };
static NOTIFYICONDATAW g_nid;
static HICON g_tray_icon = NULL;
static HWND g_hwnd, g_tab;
static HWND g_lbl_status, g_btn_warm, g_btn_cool, g_lbl_cd, g_btn_cancel;
static HWND g_lbl_lang, g_combo_lang, g_chk_dark, g_chk_anim, g_chk_sd, g_chk_dry, g_lbl_hint, g_btn_quit;
static HBRUSH g_dark_br = NULL;

static void utf8_to_w(const char *s, wchar_t *out, int cap) {
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
}

static const LocaleEntry *L(void) {
    if (g.lang_idx < 0 || g.lang_idx >= LOCALE_COUNT) return &LOCALES[0];
    return &LOCALES[g.lang_idx];
}

static float sample_temp(void) {
    static ULONGLONG pI = 0, pK = 0, pU = 0;
    FILETIME fI, fK, fU;
    float load = 0.25f;
    if (GetSystemTimes(&fI, &fK, &fU)) {
        ULONGLONG i = ((ULONGLONG)fI.dwHighDateTime << 32) | fI.dwLowDateTime;
        ULONGLONG k = ((ULONGLONG)fK.dwHighDateTime << 32) | fK.dwLowDateTime;
        ULONGLONG u = ((ULONGLONG)fU.dwHighDateTime << 32) | fU.dwLowDateTime;
        if (pI != 0) {
            ULONGLONG tot = (k - pK) + (u - pU);
            if (tot > 0) load = 1.0f - (float)(i - pI) / (float)tot;
        }
        pI = i; pK = k; pU = u;
    }
    float t = 36.0f + load * 48.0f + (float)g.sim_offset;
    if (t < 25.0f) t = 25.0f;
    if (t > 110.0f) t = 110.0f;
    return t;
}

static void update_tab_visibility(void) {
    int sel = TabCtrl_GetCurSel(g_tab);
    int mon = (sel == 0) ? SW_SHOW : SW_HIDE;
    int set = (sel == 1) ? SW_SHOW : SW_HIDE;
    ShowWindow(g_lbl_status, mon);
    ShowWindow(g_btn_warm, mon);
    ShowWindow(g_btn_cool, mon);
    ShowWindow(g_lbl_cd, mon);
    ShowWindow(g_btn_cancel, (sel == 0 && g.countdown_s >= 0) ? SW_SHOW : SW_HIDE);

    ShowWindow(g_lbl_lang, set);
    ShowWindow(g_combo_lang, set);
    ShowWindow(g_chk_dark, set);
    ShowWindow(g_chk_anim, set);
    ShowWindow(g_chk_sd, set);
    ShowWindow(g_chk_dry, set);
    ShowWindow(g_lbl_hint, set);
    ShowWindow(g_btn_quit, set);
    InvalidateRect(g_hwnd, NULL, TRUE);
}

static void refresh_texts(void) {
    const LocaleEntry *loc = L();
    wchar_t w1[128], w2[128], full[256];
    TCITEMW tie; ZeroMemory(&tie, sizeof(tie)); tie.mask = TCIF_TEXT;
    utf8_to_w(loc->tab_monitor, w1, 128); tie.pszText = w1; TabCtrl_SetItemW(g_tab, 0, &tie);
    utf8_to_w(loc->tab_settings, w1, 128); tie.pszText = w1; TabCtrl_SetItemW(g_tab, 1, &tie);

    const char *st = (g.temp_c >= g.danger_c) ? loc->st_danger
                   : (g.temp_c >= g.crit_c)   ? loc->st_critical
                   : (g.temp_c >= g.warn_c)   ? loc->st_warning
                   : loc->st_normal;
    utf8_to_w(loc->lbl_status, w1, 128);
    utf8_to_w(st, w2, 128);
    swprintf(full, 256, L"%s: %s", w1, w2);
    SetWindowTextW(g_lbl_status, full);

    utf8_to_w(loc->lbl_lang, w1, 128);      SetWindowTextW(g_lbl_lang, w1);
    utf8_to_w(loc->lbl_dark, w1, 128);      SetWindowTextW(g_chk_dark, w1);
    utf8_to_w(loc->lbl_anim, w1, 128);      SetWindowTextW(g_chk_anim, w1);
    utf8_to_w(loc->lbl_shutdown, w1, 128);  SetWindowTextW(g_chk_sd, w1);
    utf8_to_w(loc->lbl_dryrun, w1, 128);    SetWindowTextW(g_chk_dry, w1);
    utf8_to_w(loc->lbl_tray_hint, w1, 128); SetWindowTextW(g_lbl_hint, w1);
    utf8_to_w(loc->btn_cancel_sd, w1, 128); SetWindowTextW(g_btn_cancel, w1);
    utf8_to_w(loc->menu_quit, w1, 128);     SetWindowTextW(g_btn_quit, w1);
}

static void update_tray(void) {
    HICON ic = fire_create_tray_icon(&g.fire, g.temp_c, g.warn_c, g.crit_c, g.danger_c);
    if (ic) {
        g_nid.hIcon = ic;
        swprintf(g_nid.szTip, 128, L"Thermal Manager — %.1f°C", g.temp_c);
        Shell_NotifyIconW(NIM_MODIFY, &g_nid);
        if (g_tray_icon) DestroyIcon(g_tray_icon);
        g_tray_icon = ic;
    }
}

static void show_tray_menu(HWND hwnd) {
    POINT pt; GetCursorPos(&pt);
    wchar_t wo[128], wq[128];
    utf8_to_w(L()->menu_open, wo, 128);
    utf8_to_w(L()->menu_quit, wq, 128);
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, ID_TRAY_OPEN, wo);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_TRAY_QUIT, wq);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
    DestroyMenu(m);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_TAB_CLASSES };
        InitCommonControlsEx(&icc);
        g_dark_br = CreateSolidBrush(RGB(15, 23, 42));

        g_tab = CreateWindowW(WC_TABCONTROLW, L"", WS_VISIBLE | WS_CHILD | TCS_TABS,
                              8, 8, 368, 412, hwnd, (HMENU)IDC_TAB, NULL, NULL);
        TCITEMW ti; ZeroMemory(&ti, sizeof(ti)); ti.mask = TCIF_TEXT;
        ti.pszText = L"İzleme"; TabCtrl_InsertItemW(g_tab, 0, &ti);
        ti.pszText = L"Ayarlar"; TabCtrl_InsertItemW(g_tab, 1, &ti);

        /* Monitor tab */
        g_lbl_status = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTER,
                                     24, 248, 336, 26, hwnd, (HMENU)IDC_LBL_STATUS, NULL, NULL);
        g_btn_warm = CreateWindowW(L"BUTTON", L"+10°C (Test)", WS_CHILD,
                                   60, 286, 122, 30, hwnd, (HMENU)IDC_BTN_WARM, NULL, NULL);
        g_btn_cool = CreateWindowW(L"BUTTON", L"-10°C (Test)", WS_CHILD,
                                   196, 286, 122, 30, hwnd, (HMENU)IDC_BTN_COOL, NULL, NULL);
        g_lbl_cd = CreateWindowW(L"STATIC", L"", WS_CHILD | SS_CENTER,
                                 24, 328, 336, 24, hwnd, (HMENU)IDC_LBL_COUNTDOWN, NULL, NULL);
        g_btn_cancel = CreateWindowW(L"BUTTON", L"", WS_CHILD,
                                     102, 356, 180, 30, hwnd, (HMENU)IDC_BTN_CANCEL, NULL, NULL);

        /* Settings tab */
        g_lbl_lang = CreateWindowW(L"STATIC", L"", WS_CHILD, 24, 58, 90, 24, hwnd, (HMENU)IDC_LBL_LANG, NULL, NULL);
        g_combo_lang = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL,
                                     120, 54, 232, 260, hwnd, (HMENU)IDC_COMBO_LANG, NULL, NULL);
        for (int i = 0; i < LOCALE_COUNT; ++i) {
            wchar_t wn[64]; utf8_to_w(LOCALES[i].name, wn, 64);
            SendMessageW(g_combo_lang, CB_ADDSTRING, 0, (LPARAM)wn);
        }
        SendMessageW(g_combo_lang, CB_SETCURSEL, 0, 0);

        g_chk_dark = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_AUTOCHECKBOX, 24, 96, 320, 24, hwnd, (HMENU)IDC_CHK_DARK, NULL, NULL);
        SendMessageW(g_chk_dark, BM_SETCHECK, BST_CHECKED, 0);
        g_chk_anim = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_AUTOCHECKBOX, 24, 128, 320, 24, hwnd, (HMENU)IDC_CHK_ANIM, NULL, NULL);
        SendMessageW(g_chk_anim, BM_SETCHECK, BST_CHECKED, 0);
        g_chk_sd = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_AUTOCHECKBOX, 24, 174, 320, 24, hwnd, (HMENU)IDC_CHK_SHUTDOWN, NULL, NULL);
        g_chk_dry = CreateWindowW(L"BUTTON", L"", WS_CHILD | BS_AUTOCHECKBOX, 24, 206, 320, 24, hwnd, (HMENU)IDC_CHK_DRYRUN, NULL, NULL);
        SendMessageW(g_chk_dry, BM_SETCHECK, BST_CHECKED, 0);
        g_lbl_hint = CreateWindowW(L"STATIC", L"", WS_CHILD, 24, 318, 328, 32, hwnd, (HMENU)IDC_LBL_HINT, NULL, NULL);
        g_btn_quit = CreateWindowW(L"BUTTON", L"", WS_CHILD, 24, 358, 160, 30, hwnd, (HMENU)IDC_BTN_QUIT, NULL, NULL);

        fire_sim_init(&g.fire);
        refresh_texts();
        update_tab_visibility();
        SetTimer(hwnd, ID_TIMER_ANIM, 70, NULL);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (TabCtrl_GetCurSel(g_tab) == 0) {
            RECT rc = { 24, 46, 360, 236 };
            fire_draw_gdi(hdc, &g.fire, rc, g.temp_c, g.warn_c, g.crit_c, g.danger_c, g.dark_mode);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        if (g.dark_mode) {
            HDC h = (HDC)wParam;
            SetTextColor(h, RGB(226, 232, 240));
            SetBkColor(h, RGB(15, 23, 42));
            return (LRESULT)g_dark_br;
        }
        break;
    }
    case WM_ERASEBKGND: {
        RECT r; GetClientRect(hwnd, &r);
        HBRUSH br = g.dark_mode ? g_dark_br : (HBRUSH)(COLOR_WINDOW + 1);
        FillRect((HDC)wParam, &r, br);
        return 1;
    }
    case WM_NOTIFY:
        if (((LPNMHDR)lParam)->idFrom == IDC_TAB && ((LPNMHDR)lParam)->code == TCN_SELCHANGE) {
            update_tab_visibility();
        }
        return 0;
    case WM_TIMER:
        if (wParam == ID_TIMER_ANIM) {
            static int tick = 0; tick++;
            float heat = (g.temp_c - 28.0f) / 68.0f;
            if (heat < 0.16f) heat = 0.16f;
            if (heat > 1.0f)  heat = 1.0f;
            fire_sim_step(&g.fire, 0.07f, heat, g.animate);
            if (tick % 14 == 0) {
                g.temp_c = sample_temp();
                if (g.shutdown_enabled && g.temp_c >= g.danger_c) {
                    if (++g.danger_ticks >= 10 && g.countdown_s < 0) g.countdown_s = 15;
                } else g.danger_ticks = 0;
                if (g.countdown_s > 0) g.countdown_s--;
                else if (g.countdown_s == 0) {
                    g.countdown_s = -1;
                    if (!g.dry_run && g.shutdown_enabled)
                        ShellExecuteW(NULL, L"open", L"shutdown", L"/s /t 0 /f", NULL, SW_HIDE);
                }
                if (g.countdown_s >= 0) {
                    wchar_t wp[64], cb[128];
                    utf8_to_w(g.dry_run ? L()->lbl_dry_prefix : L()->lbl_sd_prefix, wp, 64);
                    swprintf(cb, 128, L"%s: %d s", wp, g.countdown_s);
                    SetWindowTextW(g_lbl_cd, cb);
                } else SetWindowTextW(g_lbl_cd, L"");
                refresh_texts();
                update_tab_visibility();
            }
            if (tick % 2 == 0) update_tray();
            if (IsWindowVisible(hwnd) && TabCtrl_GetCurSel(g_tab) == 0) {
                RECT rc = { 24, 46, 360, 236 };
                InvalidateRect(hwnd, &rc, FALSE);
            }
        }
        return 0;
    case WM_TRAYICON:
        if (lParam == WM_LBUTTONUP) {
            ShowWindow(hwnd, IsWindowVisible(hwnd) ? SW_HIDE : SW_SHOW);
            SetForegroundWindow(hwnd);
        } else if (lParam == WM_RBUTTONUP) {
            show_tray_menu(hwnd);
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case ID_TRAY_OPEN: ShowWindow(hwnd, SW_SHOW); SetForegroundWindow(hwnd); break;
        case ID_TRAY_QUIT:
        case IDC_BTN_QUIT: g.quitting = 1; DestroyWindow(hwnd); break;
        case IDC_BTN_WARM: g.sim_offset += 10; g.temp_c = sample_temp(); refresh_texts(); update_tray(); break;
        case IDC_BTN_COOL: g.sim_offset -= 10; g.temp_c = sample_temp(); refresh_texts(); update_tray(); break;
        case IDC_BTN_CANCEL: g.countdown_s = -1; g.danger_ticks = 0; SetWindowTextW(g_lbl_cd, L""); update_tab_visibility(); break;
        case IDC_COMBO_LANG:
            if (HIWORD(wParam) == CBN_SELCHANGE) {
                g.lang_idx = (int)SendMessageW(g_combo_lang, CB_GETCURSEL, 0, 0);
                refresh_texts();
            }
            break;
        case IDC_CHK_DARK: g.dark_mode = (SendMessageW(g_chk_dark, BM_GETCHECK, 0, 0) == BST_CHECKED); InvalidateRect(hwnd, NULL, TRUE); break;
        case IDC_CHK_ANIM: g.animate = (SendMessageW(g_chk_anim, BM_GETCHECK, 0, 0) == BST_CHECKED); break;
        case IDC_CHK_SHUTDOWN: g.shutdown_enabled = (SendMessageW(g_chk_sd, BM_GETCHECK, 0, 0) == BST_CHECKED); if (!g.shutdown_enabled) g.countdown_s = -1; break;
        case IDC_CHK_DRYRUN: g.dry_run = (SendMessageW(g_chk_dry, BM_GETCHECK, 0, 0) == BST_CHECKED); break;
        }
        return 0;
    case WM_CLOSE:
        if (!g.quitting) { ShowWindow(hwnd, SW_HIDE); return 0; }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, ID_TIMER_ANIM);
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        if (g_tray_icon) DestroyIcon(g_tray_icon);
        if (g_dark_br) DeleteObject(g_dark_br);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    (void)hPrev; (void)lpCmd; (void)nShow;
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"ThermalManagerCWinV2";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassW(&wc);

    g_hwnd = CreateWindowExW(
        0, L"ThermalManagerCWinV2",
        L"Thermal Manager v0.2.0 — Signed Release Build",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 400, 468,
        NULL, NULL, hInst, NULL
    );

    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_tray_icon = fire_create_tray_icon(&g.fire, g.temp_c, g.warn_c, g.crit_c, g.danger_c);
    g_nid.hIcon = g_tray_icon;
    wcscpy(g_nid.szTip, L"Thermal Manager");
    Shell_NotifyIconW(NIM_ADD, &g_nid);

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
