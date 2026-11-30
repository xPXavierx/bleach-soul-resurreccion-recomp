/* Bleach Controls.exe - edits bin\controls.ini (keyboard + controller mapping)
 * and shows a live test of what the game will receive. */
#include "ps_hid.h"
#include <commctrl.h>
#include <shellapi.h>
#include <stddef.h>

#define IDC_TAB        100
#define IDC_LISTKB     101
#define IDC_LISTPAD    102
#define IDC_SET        103
#define IDC_SETALT     104
#define IDC_CLEAR      105
#define IDC_RESET      106
#define IDC_SAVE       107
#define IDC_SAVEPLAY   108
#define IDC_CLOSE      109
#define IDC_PADVIEW    110
#define IDC_STATUS     111
#define IDC_GROUP      112
#define IDC_HINT       2900
#define IDC_TESTVIB    2400
#define TIMER_VIB      2   /* >= 2000: sits on the tab page (white background) */
#define TIMER_POLL     1

static HINSTANCE g_inst;
static HWND g_main, g_tab, g_listKb, g_listPad, g_set, g_setAlt, g_clear, g_hint, g_padview, g_status;
static HFONT g_font, g_fontSym, g_fontSmall;
static int g_dpi = 96, g_page = 0, g_dirty = 0;
static PadConfig g_cfg;
static wchar_t g_dir[MAX_PATH], g_bin[MAX_PATH], g_ini[MAX_PATH], g_launcher[MAX_PATH];
static int g_layer_ok;

#define S(x) MulDiv((x), g_dpi, 96)

/* ---- real XInput (for the live test and for binding pad buttons) ------ */
static DWORD (WINAPI *x_GetState)(DWORD, XSTATE*);
static DWORD (WINAPI *x_SetState)(DWORD, XVIB*);
static XSTATE g_phys[8]; static int g_phys_ok[8]; static DWORD g_probe[4]; static int g_kind[8], g_bt[8];
static int g_slot = -1, g_kb_active = 0;
static XGAMEPAD g_out;

static void load_xinput(void)
{
    wchar_t p[MAX_PATH];
    UINT n = GetSystemDirectoryW(p, MAX_PATH);
    wcscpy(p + n, L"\\xinput1_4.dll");
    HMODULE h = LoadLibraryW(p);
    if (!h) h = LoadLibraryW(L"xinput9_1_0.dll");
    if (h) { x_GetState = (void*)GetProcAddress(h, "XInputGetState"); x_SetState = (void*)GetProcAddress(h, "XInputSetState"); }
}

static void poll_pads(void)
{
    DWORD now = GetTickCount();
    g_slot = -1;
    for (int i = 0; i < 4; i++) {
        if (x_GetState && (g_phys_ok[i] || now - g_probe[i] >= 1000)) {
            XSTATE st;
            if (x_GetState((DWORD)i, &st) == ERROR_SUCCESS) { g_phys[i] = st; g_phys_ok[i] = 1; }
            else { g_phys_ok[i] = 0; g_probe[i] = now; }
        }
        if (g_phys_ok[i] && g_slot < 0) g_slot = i;
    }
    for (int k = 0; k < PS_MAX; k++) {
        int i = 4 + k;
        g_phys_ok[i] = g_cfg.ps_enabled && ps_get(k, &g_phys[i].Gamepad, &g_kind[i], &g_bt[i]);
        if (g_phys_ok[i] && g_slot < 0) g_slot = i;
    }
}

static void pad_name(int slot, wchar_t* t, int n)
{
    if (slot < 4) _snwprintf(t, n, L"Xbox-style (XInput %d)", slot + 1);
    else _snwprintf(t, n, L"%ls (%ls)", g_kind[slot] == 5 ? L"DualSense" : L"DualShock 4",
                    g_bt[slot] ? L"Bluetooth" : L"USB");
}

/* ---- option controls -------------------------------------------------- */
typedef struct { int id; const wchar_t* text; size_t off; int y; } CheckDef;
static const CheckDef CHECKS[] = {
    {2001, L"Use keyboard",                                           offsetof(PadConfig, kb_enabled),    44},
    {2002, L"Keyboard keeps working while a controller is connected", offsetof(PadConfig, kb_with_pad),   66},
    {2003, L"Use controller",                                         offsetof(PadConfig, pad_enabled),   88},
    {2010, L"Read PlayStation controllers directly (DS4 / DualSense)", offsetof(PadConfig, ps_enabled),  110},
    {2011, L"Touchpad click also presses Select",                     offsetof(PadConfig, touch_select), 132},
    {2004, L"Vibration",                                              offsetof(PadConfig, vibration),    156},
    {2012, L"Rumble boost (light rumble also uses the big motor)",    offsetof(PadConfig, rumble_boost), 232},
    {2005, L"Swap left and right sticks",                             offsetof(PadConfig, swap_sticks),  362},
    {2006, L"Invert left stick Y",                                    offsetof(PadConfig, inv_ly),       384},
    {2007, L"Invert right stick Y (camera)",                          offsetof(PadConfig, inv_ry),       406},
    {2008, L"D-pad also moves the left stick",                        offsetof(PadConfig, dpad_to_stick),428},
    {2009, L"Left stick also presses the D-pad (menus)",              offsetof(PadConfig, stick_to_dpad),450},
};
typedef struct { int id; const wchar_t* text; size_t off; int lo, hi, y; const wchar_t* unit; } SliderDef;
static const SliderDef SLIDERS[] = {
    {2101, L"Vibration strength",  offsetof(PadConfig, vib_strength), 0, 100, 180, L"%"},
    {2106, L"Min. rumble length",  offsetof(PadConfig, rumble_min_ms),0, 500, 204, L" ms"},
    {2102, L"Left stick deadzone", offsetof(PadConfig, dz_left),      0,  90, 256, L"%"},
    {2103, L"Right stick deadzone",offsetof(PadConfig, dz_right),     0,  90, 282, L"%"},
    {2104, L"Trigger threshold",   offsetof(PadConfig, trig_thr),     0,  90, 308, L"%"},
    {2105, L"Walk key speed",      offsetof(PadConfig, walk_pct),    10,  90, 334, L"%"},
};
#define NCHECK  (int)(sizeof CHECKS / sizeof CHECKS[0])
#define NSLIDER (int)(sizeof SLIDERS / sizeof SLIDERS[0])
static HWND g_testVib;
static HWND g_checks[NCHECK], g_sliders[NSLIDER], g_sliderLbl[NSLIDER], g_sliderVal[NSLIDER];
#define CFGI(off) (*(int*)((char*)&g_cfg + (off)))

/* ---- capture state ---------------------------------------------------- */
static int g_cap = 0;          /* 0 none, 1 key, 2 pad button */
static int g_capAct, g_capSlot;
static BYTE g_prevKeys[256];
static WORD g_prevBtns; static int g_prevLT, g_prevRT;

static HWND mk(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id)
{
    HWND hw = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | style,
                              S(x), S(y), S(w), S(h), g_main, (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(hw, WM_SETFONT, (WPARAM)g_font, TRUE);
    return hw;
}

static void set_dirty(int d)
{
    g_dirty = d;
    SetWindowTextW(g_main, d ? L"Bleach Controls *" : L"Bleach Controls");
}

static void set_status(const wchar_t* extra)
{
    wchar_t t[1024];
    _snwprintf(t, 1024, L"%ls\r\n\r\nSettings file:\r\n%ls%ls%ls",
               g_layer_ok ? L"Input layer: installed (bin\\xinput1_4.dll)."
                          : L"Input layer NOT found: bin\\xinput1_4.dll is missing, so the game ignores these settings.",
               g_ini, extra ? L"\r\n\r\n" : L"", extra ? extra : L"");
    SetWindowTextW(g_status, t);
}

/* ---- list views ------------------------------------------------------- */
static void kb_row(int a)
{
    for (int s = 0; s < 2; s++) {
        wchar_t t[64];
        if (g_cap == 1 && g_capAct == a && g_capSlot == s) wcscpy(t, L"Press a key\x2026");
        else if (!g_cfg.keys[a][s]) wcscpy(t, L"\x2014");
        else vk_name(g_cfg.keys[a][s], t, 64);
        ListView_SetItemText(g_listKb, a, 1 + s, t);
    }
}
static void pad_row(int a)
{
    wchar_t t[64];
    if (g_cap == 2 && g_capAct == a) wcscpy(t, L"Press a controller button\x2026");
    else wcscpy(t, SRC_LABEL[g_cfg.src[a]]);
    ListView_SetItemText(g_listPad, a, 1, t);
}

static void add_col(HWND lv, int i, const wchar_t* t, int w)
{
    LVCOLUMNW c = {0};
    c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)t; c.cx = S(w);
    ListView_InsertColumn(lv, i, &c);
}

static void fill_lists(void)
{
    ListView_DeleteAllItems(g_listKb);
    ListView_DeleteAllItems(g_listPad);
    for (int a = 0; a < A_COUNT; a++) {
        LVITEMW it = {0};
        it.mask = LVIF_TEXT; it.iItem = a; it.pszText = (LPWSTR)ACTION_LABEL[a];
        ListView_InsertItem(g_listKb, &it);
        kb_row(a);
    }
    for (int a = 0; a < A_PAD_COUNT; a++) {
        LVITEMW it = {0};
        it.mask = LVIF_TEXT; it.iItem = a; it.pszText = (LPWSTR)ACTION_LABEL[a];
        ListView_InsertItem(g_listPad, &it);
        pad_row(a);
    }
}

static void sync_options(void)
{
    for (int i = 0; i < NCHECK; i++)
        SendMessageW(g_checks[i], BM_SETCHECK, CFGI(CHECKS[i].off) ? BST_CHECKED : BST_UNCHECKED, 0);
    for (int i = 0; i < NSLIDER; i++) {
        SendMessageW(g_sliders[i], TBM_SETPOS, TRUE, CFGI(SLIDERS[i].off));
        wchar_t t[16]; _snwprintf(t, 16, L"%d%ls", CFGI(SLIDERS[i].off), SLIDERS[i].unit);
        SetWindowTextW(g_sliderVal[i], t);
    }
}

static void show_page(int p)
{
    g_page = p;
    ShowWindow(g_listKb,  p == 0 ? SW_SHOW : SW_HIDE);
    ShowWindow(g_listPad, p == 1 ? SW_SHOW : SW_HIDE);
    ShowWindow(g_set,     p <= 1 ? SW_SHOW : SW_HIDE);
    ShowWindow(g_setAlt,  p == 0 ? SW_SHOW : SW_HIDE);
    ShowWindow(g_clear,   p <= 1 ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hint,    p <= 1 ? SW_SHOW : SW_HIDE);
    SetWindowTextW(g_set, p == 0 ? L"Set key" : L"Set button");
    for (int i = 0; i < NCHECK; i++) ShowWindow(g_checks[i], p == 2 ? SW_SHOW : SW_HIDE);
    ShowWindow(g_testVib, p == 2 ? SW_SHOW : SW_HIDE);
    for (int i = 0; i < NSLIDER; i++) {
        ShowWindow(g_sliders[i],   p == 2 ? SW_SHOW : SW_HIDE);
        ShowWindow(g_sliderLbl[i], p == 2 ? SW_SHOW : SW_HIDE);
        ShowWindow(g_sliderVal[i], p == 2 ? SW_SHOW : SW_HIDE);
    }
}

/* ---- capture ---------------------------------------------------------- */
static void cap_end(void)
{
    int mode = g_cap, a = g_capAct;
    g_cap = 0;
    if (mode == 1) kb_row(a); else if (mode == 2) pad_row(a);
    set_status(NULL);
}

static void cap_begin(int mode, int act, int slot)
{
    if (g_cap) cap_end();
    if (act < 0) return;
    if (mode == 2 && act >= A_PAD_COUNT) return;
    g_cap = mode; g_capAct = act; g_capSlot = slot;
    for (int vk = 0; vk < 256; vk++) g_prevKeys[vk] = (GetAsyncKeyState(vk) & 0x8000) ? 1 : 0;
    poll_pads();
    if (g_slot >= 0) {
        g_prevBtns = g_phys[g_slot].Gamepad.wButtons;
        g_prevLT = g_phys[g_slot].Gamepad.bLeftTrigger > 128;
        g_prevRT = g_phys[g_slot].Gamepad.bRightTrigger > 128;
    } else { g_prevBtns = 0; g_prevLT = g_prevRT = 0; }
    SetFocus(mode == 1 ? g_listKb : g_listPad);
    if (mode == 1) {
        kb_row(act);
        set_status(L"Press the key (or Mouse2-5) for this input. Esc cancels.");
    } else {
        pad_row(act);
        set_status(g_slot >= 0 ? L"Press a button or trigger on your controller. Esc cancels."
                               : L"No controller found. Connect one (or cancel with Esc).");
    }
}

static void cap_poll(void)
{
    if (!this_process_focused()) return;
    for (int vk = 1; vk < 256; vk++) {
        int down = (GetAsyncKeyState(vk) & 0x8000) ? 1 : 0;
        int edge = down && !g_prevKeys[vk];
        g_prevKeys[vk] = (BYTE)down;
        if (!edge || !g_cap) continue;
        if (vk == VK_ESCAPE) { cap_end(); return; }
        if (g_cap != 1) continue;
        if (vk == VK_LBUTTON || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;
        g_cfg.keys[g_capAct][g_capSlot] = (BYTE)vk;
        if (g_capSlot == 1 && g_cfg.keys[g_capAct][0] == vk) g_cfg.keys[g_capAct][1] = 0;
        set_dirty(1);
        cap_end();
        return;
    }
    if (g_cap == 2 && g_slot >= 0) {
        XGAMEPAD* p = &g_phys[g_slot].Gamepad;
        WORD now = p->wButtons, edge = now & ~g_prevBtns;
        int lt = p->bLeftTrigger > 128, rt = p->bRightTrigger > 128;
        int src = 0;
        if (lt && !g_prevLT) src = S_LT;
        else if (rt && !g_prevRT) src = S_RT;
        else for (int s = 1; s < S_COUNT; s++) if (SRC_XBIT[s] && (edge & SRC_XBIT[s])) { src = s; break; }
        g_prevBtns = now; g_prevLT = lt; g_prevRT = rt;
        if (src) { g_cfg.src[g_capAct] = (BYTE)src; set_dirty(1); cap_end(); }
    }
}

/* ---- live test view --------------------------------------------------- */
#define C_ON     RGB(236, 118, 24)
#define C_ON_D   RGB(190, 88, 10)
#define C_OFF    RGB(232, 232, 236)
#define C_EDGE   RGB(190, 190, 198)
#define C_TEXT   RGB(40, 40, 48)
#define C_DIM    RGB(110, 110, 120)

static RECT RR(int x, int y, int w, int h) { RECT r = { S(x), S(y), S(x + w), S(y + h) }; return r; }

static void chip(HDC dc, RECT r, const wchar_t* t, int on, HFONT f)
{
    HBRUSH br = CreateSolidBrush(on ? C_ON : C_OFF);
    HPEN pen = CreatePen(PS_SOLID, 1, on ? C_ON_D : C_EDGE);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, S(8), S(8));
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(br); DeleteObject(pen);
    SetTextColor(dc, on ? RGB(255, 255, 255) : C_TEXT);
    SelectObject(dc, f);
    DrawTextW(dc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void bar(HDC dc, RECT r, const wchar_t* t, int v)
{
    HBRUSH bg = CreateSolidBrush(C_OFF), fg = CreateSolidBrush(C_ON);
    FillRect(dc, &r, bg);
    RECT f = r; f.right = r.left + (r.right - r.left) * v / 255; FillRect(dc, &f, fg);
    FrameRect(dc, &r, (HBRUSH)GetStockObject(GRAY_BRUSH));
    DeleteObject(bg); DeleteObject(fg);
    SetTextColor(dc, v > 140 ? RGB(255, 255, 255) : C_TEXT);
    SelectObject(dc, g_fontSmall);
    DrawTextW(dc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void stick(HDC dc, int cx, int cy, int rad, SHORT sx, SHORT sy, int click, const wchar_t* label)
{
    HBRUSH br = CreateSolidBrush(click ? RGB(253, 220, 190) : RGB(246, 246, 248));
    HPEN pen = CreatePen(PS_SOLID, S(2), click ? C_ON : C_EDGE);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pen);
    Ellipse(dc, S(cx - rad), S(cy - rad), S(cx + rad), S(cy + rad));
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(br); DeleteObject(pen);
    float x = game_axis(sx), y = game_axis(sy);
    int dx = S(cx) + (int)(x * S(rad - 7)), dy = S(cy) - (int)(y * S(rad - 7));
    HBRUSH dot = CreateSolidBrush((x || y) ? C_ON : C_DIM);
    ob = SelectObject(dc, dot); op = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, dx - S(7), dy - S(7), dx + S(7), dy + S(7));
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(dot);
    RECT r = RR(cx - 50, cy + rad + 2, 100, 16);
    SetTextColor(dc, C_DIM); SelectObject(dc, g_fontSmall);
    DrawTextW(dc, label, -1, &r, DT_CENTER | DT_SINGLELINE);
}

static void paint_pad(HWND hw)
{
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(hw, &ps);
    RECT cr; GetClientRect(hw, &cr);
    HDC dc = CreateCompatibleDC(wdc);
    HBITMAP bm = CreateCompatibleBitmap(wdc, cr.right, cr.bottom);
    HGDIOBJ obm = SelectObject(dc, bm);
    FillRect(dc, &cr, (HBRUSH)GetStockObject(WHITE_BRUSH));
    SetBkMode(dc, TRANSPARENT);

    WORD b = g_out.wButtons;
    bar(dc, RR(14, 8, 84, 16), L"L2", g_out.bLeftTrigger);
    bar(dc, RR(182, 8, 84, 16), L"R2", g_out.bRightTrigger);
    chip(dc, RR(14, 28, 84, 22), L"L1", b & XB_LB, g_font);
    chip(dc, RR(182, 28, 84, 22), L"R1", b & XB_RB, g_font);
    chip(dc, RR(100, 64, 38, 20), L"Select", b & XB_BACK, g_fontSmall);
    chip(dc, RR(142, 64, 38, 20), L"Start", b & XB_START, g_fontSmall);
    if (g_slot >= 4 && g_cfg.pad_enabled) {     /* raw PS-only buttons, before mapping */
        WORD raw = g_phys[g_slot].Gamepad.wButtons;
        chip(dc, RR(100, 40, 80, 18), L"Touchpad", raw & XB_TOUCH, g_fontSmall);
        chip(dc, RR(122, 90, 36, 18), L"PS", raw & XB_GUIDE, g_fontSmall);
    }
    chip(dc, RR(41, 66, 30, 26), L"\x25B2", b & XB_DUP, g_fontSym);
    chip(dc, RR(11, 94, 30, 26), L"\x25C0", b & XB_DLEFT, g_fontSym);
    chip(dc, RR(71, 94, 30, 26), L"\x25B6", b & XB_DRIGHT, g_fontSym);
    chip(dc, RR(41, 122, 30, 26), L"\x25BC", b & XB_DDOWN, g_fontSym);
    chip(dc, RR(209, 66, 30, 26), L"\x25B3", b & XB_Y, g_fontSym);
    chip(dc, RR(179, 94, 30, 26), L"\x25A1", b & XB_X, g_fontSym);
    chip(dc, RR(239, 94, 30, 26), L"\x25CB", b & XB_B, g_fontSym);
    chip(dc, RR(209, 122, 30, 26), L"\x2715", b & XB_A, g_fontSym);
    stick(dc, 88, 205, 42, g_out.sThumbLX, g_out.sThumbLY, b & XB_LTHUMB, L"Left stick / L3");
    stick(dc, 192, 205, 42, g_out.sThumbRX, g_out.sThumbRY, b & XB_RTHUMB, L"Right stick / R3");

    wchar_t t[256];
    RECT r = RR(10, 270, 260, 36);
    SetTextColor(dc, C_TEXT); SelectObject(dc, g_fontSmall);
    wchar_t pn[64] = L"none found";
    if (g_slot >= 0) pad_name(g_slot, pn, 64);
    _snwprintf(t, 256, L"Controller: %ls\nKeyboard: %ls",
        !g_cfg.pad_enabled ? L"off" : pn,
        !g_cfg.kb_enabled ? L"off" :
        (g_slot >= 0 && g_cfg.pad_enabled && !g_cfg.kb_with_pad) ? L"off while a controller is connected" :
        g_kb_active ? L"active" : L"click this window to test keys");
    DrawTextW(dc, t, -1, &r, DT_CENTER | DT_WORDBREAK);
    if (g_slot >= 4) {                           /* raw report, for troubleshooting */
        PsDev* d = &g_ps[g_slot - 4];
        BYTE rw[16]; DWORD rl;
        EnterCriticalSection(&g_ps_cs); memcpy(rw, d->raw, 16); rl = d->raw_len; LeaveCriticalSection(&g_ps_cs);
        XGAMEPAD* g = &g_phys[g_slot].Gamepad;
        wchar_t h[200]; int k = _snwprintf(h, 200, L"raw(%lu):", (unsigned long)rl);
        for (int i = 0; i < 12; i++) k += _snwprintf(h + k, 200 - k, L" %02X", rw[i]);
        _snwprintf(h + k, 200 - k, L"\nin: LX %d LY %d RX %d RY %d", g->sThumbLX, g->sThumbLY, g->sThumbRX, g->sThumbRY);
        RECT r2 = RR(0, 306, 280, 32);
        SetTextColor(dc, C_DIM);
        DrawTextW(dc, h, -1, &r2, DT_CENTER | DT_WORDBREAK);
    }

    BitBlt(wdc, 0, 0, cr.right, cr.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, obm); DeleteObject(bm); DeleteDC(dc);
    EndPaint(hw, &ps);
}

static LRESULT CALLBACK PadViewProc(HWND hw, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PAINT) { paint_pad(hw); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW(hw, m, w, l);
}

static void tick(void)
{
    poll_pads();
    if (g_cap) cap_poll();
    int pad = g_cfg.pad_enabled && g_slot >= 0;
    g_kb_active = g_cfg.kb_enabled && (!pad || g_cfg.kb_with_pad) && this_process_focused() && !g_cap;
    XGAMEPAD o;
    map_compute(&g_cfg, pad ? &g_phys[g_slot].Gamepad : NULL, g_kb_active, &o);
    static int first = 1;
    if (first || memcmp(&o, &g_out, sizeof o)) { g_out = o; InvalidateRect(g_padview, NULL, FALSE); }
    static int lastSlot = -2, lastKb = -1;
    if (g_slot != lastSlot || g_kb_active != lastKb) { lastSlot = g_slot; lastKb = g_kb_active; InvalidateRect(g_padview, NULL, FALSE); }
    static int n = 0;
    if (g_slot >= 4 && ++n % 6 == 0) InvalidateRect(g_padview, NULL, FALSE);
    first = 0;
}

/* ---- save / paths ----------------------------------------------------- */
static int do_save(void)
{
    ini_for_write(g_bin, g_ini, MAX_PATH);
    if (!cfg_save(g_ini, &g_cfg)) {
        wchar_t m[600]; _snwprintf(m, 600, L"Could not write\n%ls", g_ini);
        MessageBoxW(g_main, m, L"Bleach Controls", MB_ICONERROR);
        return 0;
    }
    set_dirty(0);
    set_status(L"Saved. A running game picks up the change within a second.");
    return 1;
}

static int file_exists(const wchar_t* p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

static void find_paths(void)
{
    GetModuleFileNameW(NULL, g_dir, MAX_PATH);
    wchar_t* s = wcsrchr(g_dir, L'\\'); if (s) *s = 0;
    wchar_t t[MAX_PATH];
    _snwprintf(t, MAX_PATH, L"%ls\\bin\\BleachRecomp.exe", g_dir);
    if (file_exists(t)) _snwprintf(g_bin, MAX_PATH, L"%ls\\bin", g_dir);
    else {
        _snwprintf(t, MAX_PATH, L"%ls\\BleachRecomp.exe", g_dir);
        if (file_exists(t)) wcscpy(g_bin, g_dir);
        else _snwprintf(g_bin, MAX_PATH, L"%ls\\bin", g_dir);
    }
    ini_for_read(g_bin, g_ini, MAX_PATH);
    _snwprintf(t, MAX_PATH, L"%ls\\xinput1_4.dll", g_bin);
    g_layer_ok = file_exists(t);
    _snwprintf(g_launcher, MAX_PATH, L"%ls\\Bleach Launcher.exe", g_dir);
    if (!file_exists(g_launcher)) {
        wchar_t up[MAX_PATH]; wcscpy(up, g_bin);
        wchar_t* q = wcsrchr(up, L'\\'); if (q) *q = 0;
        _snwprintf(g_launcher, MAX_PATH, L"%ls\\Bleach Launcher.exe", up);
    }
}

/* ---- main window ------------------------------------------------------ */
static void create_ui(void)
{
    g_tab = mk(WC_TABCONTROLW, L"", 0, 10, 10, 470, 472, IDC_TAB);
    TCITEMW ti = {0}; ti.mask = TCIF_TEXT;
    ti.pszText = L"Keyboard";   TabCtrl_InsertItem(g_tab, 0, &ti);
    ti.pszText = L"Controller"; TabCtrl_InsertItem(g_tab, 1, &ti);
    ti.pszText = L"Options";    TabCtrl_InsertItem(g_tab, 2, &ti);

    DWORD lvs = LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_BORDER | WS_TABSTOP;
    g_listKb = mk(WC_LISTVIEWW, L"", lvs, 22, 42, 446, 390, IDC_LISTKB);
    g_listPad = mk(WC_LISTVIEWW, L"", lvs, 22, 42, 446, 390, IDC_LISTPAD);
    DWORD ex = LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER;
    ListView_SetExtendedListViewStyle(g_listKb, ex);
    ListView_SetExtendedListViewStyle(g_listPad, ex);
    add_col(g_listKb, 0, L"PS3 input", 220); add_col(g_listKb, 1, L"Key", 100); add_col(g_listKb, 2, L"Alt key", 100);
    add_col(g_listPad, 0, L"PS3 input", 200); add_col(g_listPad, 1, L"Your controller button", 220);

    g_set    = mk(L"BUTTON", L"Set key",     BS_PUSHBUTTON | WS_TABSTOP, 22, 442, 90, 28, IDC_SET);
    g_setAlt = mk(L"BUTTON", L"Set alt key", BS_PUSHBUTTON | WS_TABSTOP, 116, 442, 90, 28, IDC_SETALT);
    g_clear  = mk(L"BUTTON", L"Clear",       BS_PUSHBUTTON | WS_TABSTOP, 210, 442, 70, 28, IDC_CLEAR);
    g_hint   = mk(L"STATIC", L"Double-click a cell to change it.\nEsc cancels.", SS_LEFT, 290, 442, 180, 32, IDC_HINT);

    for (int i = 0; i < NCHECK; i++)
        g_checks[i] = mk(L"BUTTON", CHECKS[i].text, BS_AUTOCHECKBOX | WS_TABSTOP, 26, CHECKS[i].y,
                         CHECKS[i].id == 2004 ? 150 : 430, 22, CHECKS[i].id);
    g_testVib = mk(L"BUTTON", L"Test vibration", BS_PUSHBUTTON | WS_TABSTOP, 300, 153, 130, 24, IDC_TESTVIB);
    for (int i = 0; i < NSLIDER; i++) {
        int y = SLIDERS[i].y;
        g_sliderLbl[i] = mk(L"STATIC", SLIDERS[i].text, SS_LEFT, 26, y + 3, 150, 20, 2200 + i);
        g_sliders[i] = mk(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 176, y, 220, 24, SLIDERS[i].id);
        SendMessageW(g_sliders[i], TBM_SETRANGE, TRUE, MAKELPARAM(SLIDERS[i].lo, SLIDERS[i].hi));
        SendMessageW(g_sliders[i], TBM_SETPAGESIZE, 0, SLIDERS[i].hi > 100 ? 50 : 5);
        g_sliderVal[i] = mk(L"STATIC", L"", SS_LEFT, 402, y + 3, 60, 20, 2300 + i);
    }

    mk(L"BUTTON", L"Live test", BS_GROUPBOX, 492, 6, 298, 372, IDC_GROUP);
    g_padview = mk(L"BleachPadView", L"", 0, 502, 28, 280, 340, IDC_PADVIEW);
    g_status = mk(L"STATIC", L"", SS_LEFT, 494, 388, 296, 96, IDC_STATUS);

    mk(L"BUTTON", L"Reset to defaults", BS_PUSHBUTTON | WS_TABSTOP, 10, 494, 130, 30, IDC_RESET);
    mk(L"BUTTON", L"Save",              BS_DEFPUSHBUTTON | WS_TABSTOP, 520, 494, 80, 30, IDC_SAVE);
    mk(L"BUTTON", L"Save && Play",      BS_PUSHBUTTON | WS_TABSTOP, 606, 494, 100, 30, IDC_SAVEPLAY);
    mk(L"BUTTON", L"Close",             BS_PUSHBUTTON | WS_TABSTOP, 712, 494, 78, 30, IDC_CLOSE);

    /* tab control and group box under everything else */
    SetWindowPos(g_tab, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    SetWindowPos(GetDlgItem(g_main, IDC_GROUP), HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);

    fill_lists();
    sync_options();
    show_page(0);
    set_status(NULL);
}

static int g_vibSlot = -1;
static void vibrate(int on)
{
    int slot = on ? g_slot : g_vibSlot;
    if (slot < 0) return;
    g_vibSlot = on ? slot : -1;
    /* A typical in-game hit (from the game's own requests): big motor ~12%,
     * small motor on -- with strength and boost applied like in the game. */
    WORD big = 0, small = 0;
    if (on) rumble_levels(&g_cfg, 7710, 65535, &big, &small);
    if (slot >= 4) ps_rumble(slot - 4, big, small);
    else if (x_SetState) { XVIB x = { big, small }; x_SetState((DWORD)slot, &x); }
}

static int selected_row(void)
{
    HWND lv = g_page == 0 ? g_listKb : g_listPad;
    return ListView_GetNextItem(lv, -1, LVNI_SELECTED);
}

static int confirm_close(void)
{
    if (!g_dirty) return 1;
    int r = MessageBoxW(g_main, L"Save your changes?", L"Bleach Controls", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL) return 0;
    if (r == IDYES) return do_save();
    return 1;
}

static LRESULT CALLBACK MainProc(HWND hw, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_CREATE:
        g_main = hw;
        create_ui();
        SetTimer(hw, TIMER_POLL, 15, NULL);
        return 0;
    case WM_TIMER:
        if (w == TIMER_POLL) tick();
        if (w == TIMER_VIB) { KillTimer(hw, TIMER_VIB); vibrate(0); }
        return 0;
    case WM_SYSCOMMAND:
        if (g_cap && (w & 0xFFF0) == SC_KEYMENU) return 0;   /* Alt/F10 while binding */
        break;
    case WM_CTLCOLORSTATIC: {
        int id = GetDlgCtrlID((HWND)l);
        if (id >= 2000) {
            SetBkMode((HDC)w, TRANSPARENT);
            return (LRESULT)GetStockObject(WHITE_BRUSH);
        }
        break;
    }
    case WM_NOTIFY: {
        NMHDR* n = (NMHDR*)l;
        if (n->idFrom == IDC_TAB && n->code == TCN_SELCHANGE) {
            if (g_cap) cap_end();
            show_page(TabCtrl_GetCurSel(g_tab));
        } else if ((n->idFrom == IDC_LISTKB || n->idFrom == IDC_LISTPAD) && n->code == NM_DBLCLK) {
            NMITEMACTIVATE* ia = (NMITEMACTIVATE*)l;
            if (ia->iItem >= 0) {
                if (n->idFrom == IDC_LISTKB) cap_begin(1, ia->iItem, ia->iSubItem == 2 ? 1 : 0);
                else cap_begin(2, ia->iItem, 0);
            }
        }
        return 0;
    }
    case WM_HSCROLL:
        for (int i = 0; i < NSLIDER; i++) if ((HWND)l == g_sliders[i]) {
            int v = (int)SendMessageW(g_sliders[i], TBM_GETPOS, 0, 0);
            if (v != CFGI(SLIDERS[i].off)) { CFGI(SLIDERS[i].off) = v; set_dirty(1); }
            wchar_t t[16]; _snwprintf(t, 16, L"%d%ls", v, SLIDERS[i].unit); SetWindowTextW(g_sliderVal[i], t);
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(w);
        for (int i = 0; i < NCHECK; i++) if (id == CHECKS[i].id) {
            CFGI(CHECKS[i].off) = SendMessageW(g_checks[i], BM_GETCHECK, 0, 0) == BST_CHECKED;
            set_dirty(1);
            return 0;
        }
        switch (id) {
        case IDC_SET:    cap_begin(g_page == 0 ? 1 : 2, selected_row(), 0); break;
        case IDC_SETALT: cap_begin(1, selected_row(), 1); break;
        case IDC_CLEAR: {
            int a = selected_row();
            if (a < 0) break;
            if (g_cap) cap_end();
            if (g_page == 0) { g_cfg.keys[a][0] = g_cfg.keys[a][1] = 0; kb_row(a); }
            else { g_cfg.src[a] = S_NONE; pad_row(a); }
            set_dirty(1);
            break;
        }
        case IDC_RESET:
            if (MessageBoxW(hw, L"Reset all keyboard, controller and option settings to the defaults?",
                            L"Bleach Controls", MB_OKCANCEL | MB_ICONQUESTION) == IDOK) {
                if (g_cap) cap_end();
                cfg_defaults(&g_cfg);
                fill_lists(); sync_options(); set_dirty(1);
            }
            break;
        case IDC_TESTVIB:
            if (g_slot < 0) { set_status(L"No controller connected to vibrate."); break; }
            if (!g_cfg.vibration || !g_cfg.vib_strength) { set_status(L"Vibration is turned off in these options."); break; }
            vibrate(1);
            SetTimer(hw, TIMER_VIB, g_cfg.rumble_min_ms > 40 ? (UINT)g_cfg.rumble_min_ms : 40, NULL);
            set_status(L"Played one in-game hit with the current strength, boost and minimum length.");
            break;
        case IDC_SAVE: do_save(); break;
        case IDC_SAVEPLAY:
            if (do_save()) {
                if (!file_exists(g_launcher)) {
                    MessageBoxW(hw, L"Saved, but \"Bleach Launcher.exe\" was not found next to this program.",
                                L"Bleach Controls", MB_ICONWARNING);
                    break;
                }
                wchar_t dir[MAX_PATH]; wcscpy(dir, g_launcher);
                wchar_t* q = wcsrchr(dir, L'\\'); if (q) *q = 0;
                ShellExecuteW(hw, L"open", g_launcher, L"--play", dir, SW_SHOWNORMAL);
                DestroyWindow(hw);
            }
            break;
        case IDC_CLOSE: if (confirm_close()) DestroyWindow(hw); break;
        }
        return 0;
    }
    case WM_CLOSE:
        if (confirm_close()) DestroyWindow(hw);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hw, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show)
{
    (void)prev; (void)cmd;
    g_inst = inst;
    SetProcessDPIAware();
    HDC sdc = GetDC(NULL); g_dpi = GetDeviceCaps(sdc, LOGPIXELSY); ReleaseDC(NULL, sdc);

    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    g_font      = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_fontSmall = CreateFontW(-S(11), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_fontSym   = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI Symbol");

    find_paths();
    cfg_load(g_ini, &g_cfg);
    load_xinput();
    ps_start();

    WNDCLASSEXW pc = { sizeof pc };
    pc.lpfnWndProc = PadViewProc; pc.hInstance = inst; pc.hCursor = LoadCursor(NULL, IDC_ARROW);
    pc.lpszClassName = L"BleachPadView";
    RegisterClassExW(&pc);

    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = MainProc; wc.hInstance = inst; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = L"BleachControlsMain";
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT r = { 0, 0, S(800), S(534) };
    AdjustWindowRect(&r, style, FALSE);
    HWND hw = CreateWindowExW(0, wc.lpszClassName, L"Bleach Controls", style, CW_USEDEFAULT, CW_USEDEFAULT,
                              r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    ShowWindow(hw, show);
    UpdateWindow(hw);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
