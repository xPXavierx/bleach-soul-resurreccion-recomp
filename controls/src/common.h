/* Shared between xinput1_4.dll (the input layer the game loads) and
 * "Bleach Controls.exe" (the editor), so the editor's live test shows exactly
 * what the game will receive.
 *
 * The game (BleachRecomp.exe) reads pads only through XInputGetState /
 * XInputSetState from XINPUT1_4.dll and converts XInput -> PS3 with a fixed
 * table (A=Cross, B=Circle, X=Square, Y=Triangle, LB/RB=L1/R1, LT/RT=L2/R2,
 * LS/RS=L3/R3, Back=Select, Start=Start) and a fixed 7849 stick deadzone.
 * This layer produces the XInput state that table turns into the PS3 buttons
 * the user asked for. */
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>

/* XInput types, declared here so the proxy does not clash with xinput.h. */
#define XB_DUP    0x0001
#define XB_DDOWN  0x0002
#define XB_DLEFT  0x0004
#define XB_DRIGHT 0x0008
#define XB_START  0x0010
#define XB_BACK   0x0020
#define XB_LTHUMB 0x0040
#define XB_RTHUMB 0x0080
#define XB_LB     0x0100
#define XB_RB     0x0200
#define XB_GUIDE  0x0400   /* PS button (PlayStation pads only) */
#define XB_TOUCH  0x0800   /* touchpad click (PlayStation pads only) */
#define XB_A      0x1000
#define XB_B      0x2000
#define XB_X      0x4000
#define XB_Y      0x8000

typedef struct { WORD wButtons; BYTE bLeftTrigger, bRightTrigger;
                 SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY; } XGAMEPAD;
typedef struct { DWORD dwPacketNumber; XGAMEPAD Gamepad; } XSTATE;
typedef struct { WORD wLeftMotorSpeed, wRightMotorSpeed; } XVIB;
typedef struct { BYTE Type, SubType; WORD Flags; XGAMEPAD Gamepad; XVIB Vibration; } XCAPS;
typedef struct { BYTE BatteryType, BatteryLevel; } XBATTERY;

#define GAME_DZ 7849   /* PAD_STICK_DEADZONE in the game's cellPad.c */

/* ---- PS3 inputs ------------------------------------------------------- */
enum {
    A_CROSS, A_CIRCLE, A_SQUARE, A_TRIANGLE, A_L1, A_R1, A_L2, A_R2,
    A_L3, A_R3, A_START, A_SELECT, A_DUP, A_DDOWN, A_DLEFT, A_DRIGHT,
    A_PAD_COUNT,                              /* first 16: controller-mappable */
    A_LUP = A_PAD_COUNT, A_LDOWN, A_LLEFT, A_LRIGHT,
    A_RUP, A_RDOWN, A_RLEFT, A_RRIGHT, A_WALK,
    A_COUNT
};

static const wchar_t* const ACTION_KEY[A_COUNT] = {
    L"Cross", L"Circle", L"Square", L"Triangle", L"L1", L"R1", L"L2", L"R2",
    L"L3", L"R3", L"Start", L"Select", L"DpadUp", L"DpadDown", L"DpadLeft", L"DpadRight",
    L"LStickUp", L"LStickDown", L"LStickLeft", L"LStickRight",
    L"RStickUp", L"RStickDown", L"RStickLeft", L"RStickRight", L"Walk" };

static const wchar_t* const ACTION_LABEL[A_COUNT] = {
    L"Cross  \x2715", L"Circle  \x25CB", L"Square  \x25A1", L"Triangle  \x25B3",
    L"L1", L"R1", L"L2", L"R2",
    L"L3  (left stick click)", L"R3  (right stick click)", L"Start", L"Select",
    L"D-pad Up", L"D-pad Down", L"D-pad Left", L"D-pad Right",
    L"Left stick Up  (move)", L"Left stick Down  (move)", L"Left stick Left  (move)", L"Left stick Right  (move)",
    L"Right stick Up  (camera)", L"Right stick Down  (camera)", L"Right stick Left  (camera)", L"Right stick Right  (camera)",
    L"Walk  (hold: slower movement)" };

/* XInput bit the game turns into each PS3 button (L2/R2 are triggers). */
static const WORD ACTION_XBIT[A_PAD_COUNT] = {
    XB_A, XB_B, XB_X, XB_Y, XB_LB, XB_RB, 0, 0,
    XB_LTHUMB, XB_RTHUMB, XB_START, XB_BACK, XB_DUP, XB_DDOWN, XB_DLEFT, XB_DRIGHT };

/* ---- Physical controller buttons (sources) ---------------------------- */
enum { S_NONE, S_A, S_B, S_X, S_Y, S_LB, S_RB, S_LT, S_RT, S_LS, S_RS,
       S_BACK, S_START, S_DUP, S_DDOWN, S_DLEFT, S_DRIGHT, S_PS, S_TOUCH, S_COUNT };

static const wchar_t* const SRC_KEY[S_COUNT] = {
    L"None", L"A", L"B", L"X", L"Y", L"LB", L"RB", L"LT", L"RT", L"LS", L"RS",
    L"Back", L"Start", L"DpadUp", L"DpadDown", L"DpadLeft", L"DpadRight", L"PS", L"Touchpad" };

static const wchar_t* const SRC_LABEL[S_COUNT] = {
    L"(none)", L"A / Cross  (bottom)", L"B / Circle  (right)", L"X / Square  (left)", L"Y / Triangle  (top)",
    L"LB / L1", L"RB / R1", L"LT / L2  (trigger)", L"RT / R2  (trigger)",
    L"Left stick click / L3", L"Right stick click / R3", L"Back / View / Share / Create", L"Start / Menu / Options",
    L"D-pad Up", L"D-pad Down", L"D-pad Left", L"D-pad Right",
    L"PS button  (PlayStation only)", L"Touchpad click  (PlayStation only)" };

static const WORD SRC_XBIT[S_COUNT] = {
    0, XB_A, XB_B, XB_X, XB_Y, XB_LB, XB_RB, 0, 0, XB_LTHUMB, XB_RTHUMB,
    XB_BACK, XB_START, XB_DUP, XB_DDOWN, XB_DLEFT, XB_DRIGHT, XB_GUIDE, XB_TOUCH };

static const BYTE DEFAULT_SRC[A_PAD_COUNT] = {
    S_A, S_B, S_X, S_Y, S_LB, S_RB, S_LT, S_RT, S_LS, S_RS,
    S_START, S_BACK, S_DUP, S_DDOWN, S_DLEFT, S_DRIGHT };

/* ---- Config ----------------------------------------------------------- */
typedef struct {
    int kb_enabled, kb_with_pad, pad_enabled, vibration, vib_strength;
    int dz_left, dz_right, trig_thr, walk_pct;            /* percent */
    int swap_sticks, inv_ly, inv_ry, dpad_to_stick, stick_to_dpad;
    int ps_enabled, touch_select;
    int rumble_min_ms, rumble_boost;
    BYTE keys[A_COUNT][2];
    BYTE src[A_PAD_COUNT];
} PadConfig;

static void cfg_defaults(PadConfig* c)
{
    memset(c, 0, sizeof *c);
    c->kb_enabled = 1; c->kb_with_pad = 1; c->pad_enabled = 1;
    c->vibration = 1; c->vib_strength = 100;
    c->dz_left = 24; c->dz_right = 24;   /* = the game's built-in 7849 */
    c->trig_thr = 12;                     /* = the game's built-in 30/255 */
    c->walk_pct = 50;
    c->ps_enabled = 1; c->touch_select = 1;
    c->rumble_min_ms = 200; c->rumble_boost = 1;
    static const BYTE k[A_COUNT][2] = {
        {'Z',0}, {'X',0}, {'A',0}, {'S',0}, {'Q',0}, {'W',0}, {'1',0}, {'2',0},
        {'C',0}, {'V',0}, {VK_RETURN,0}, {VK_TAB,VK_BACK},
        {VK_UP,0}, {VK_DOWN,0}, {VK_LEFT,0}, {VK_RIGHT,0},
        {VK_UP,0}, {VK_DOWN,0}, {VK_LEFT,0}, {VK_RIGHT,0},
        {'I',0}, {'K',0}, {'J',0}, {'L',0}, {VK_LSHIFT,0} };
    memcpy(c->keys, k, sizeof k);
    memcpy(c->src, DEFAULT_SRC, sizeof DEFAULT_SRC);
}

/* ---- Key names -------------------------------------------------------- */
typedef struct { BYTE vk; const wchar_t* name; } KeyName;
static const KeyName KEYNAMES[] = {
    {VK_LBUTTON,L"Mouse1"},{VK_RBUTTON,L"Mouse2"},{VK_MBUTTON,L"Mouse3"},
    {VK_XBUTTON1,L"Mouse4"},{VK_XBUTTON2,L"Mouse5"},
    {VK_BACK,L"Backspace"},{VK_TAB,L"Tab"},{VK_RETURN,L"Enter"},{VK_PAUSE,L"Pause"},
    {VK_CAPITAL,L"CapsLock"},{VK_ESCAPE,L"Esc"},{VK_SPACE,L"Space"},
    {VK_PRIOR,L"PageUp"},{VK_NEXT,L"PageDown"},{VK_END,L"End"},{VK_HOME,L"Home"},
    {VK_LEFT,L"Left"},{VK_UP,L"Up"},{VK_RIGHT,L"Right"},{VK_DOWN,L"Down"},
    {VK_INSERT,L"Insert"},{VK_DELETE,L"Delete"},
    {VK_MULTIPLY,L"NumMultiply"},{VK_ADD,L"NumPlus"},{VK_SUBTRACT,L"NumMinus"},
    {VK_DECIMAL,L"NumDecimal"},{VK_DIVIDE,L"NumDivide"},
    {VK_SHIFT,L"Shift"},{VK_CONTROL,L"Ctrl"},{VK_MENU,L"Alt"},
    {VK_LSHIFT,L"LShift"},{VK_RSHIFT,L"RShift"},{VK_LCONTROL,L"LCtrl"},
    {VK_RCONTROL,L"RCtrl"},{VK_LMENU,L"LAlt"},{VK_RMENU,L"RAlt"},
    {VK_OEM_1,L"Semicolon"},{VK_OEM_PLUS,L"Equals"},{VK_OEM_COMMA,L"Comma"},
    {VK_OEM_MINUS,L"Minus"},{VK_OEM_PERIOD,L"Period"},{VK_OEM_2,L"Slash"},
    {VK_OEM_3,L"Backtick"},{VK_OEM_4,L"LBracket"},{VK_OEM_5,L"Backslash"},
    {VK_OEM_6,L"RBracket"},{VK_OEM_7,L"Quote"},{VK_OEM_102,L"OEM102"},
};

static void vk_name(BYTE vk, wchar_t* out, int n)
{
    if (!vk) { _snwprintf(out, n, L"None"); return; }
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { _snwprintf(out, n, L"%c", vk); return; }
    if (vk >= VK_F1 && vk <= VK_F24) { _snwprintf(out, n, L"F%d", vk - VK_F1 + 1); return; }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) { _snwprintf(out, n, L"Num%d", vk - VK_NUMPAD0); return; }
    for (unsigned i = 0; i < sizeof KEYNAMES / sizeof KEYNAMES[0]; i++)
        if (KEYNAMES[i].vk == vk) { _snwprintf(out, n, L"%ls", KEYNAMES[i].name); return; }
    _snwprintf(out, n, L"0x%02X", vk);
}

static BYTE vk_parse(const wchar_t* s)
{
    while (*s == L' ' || *s == L'\t') s++;
    wchar_t t[32]; int n = 0;
    while (s[n] && n < 31) { t[n] = s[n]; n++; }
    while (n > 0 && (t[n-1] == L' ' || t[n-1] == L'\t' || t[n-1] == L'\r' || t[n-1] == L'\n')) n--;
    t[n] = 0;
    if (!n || !_wcsicmp(t, L"None")) return 0;
    if (n == 1) {
        wchar_t ch = towupper(t[0]);
        if ((ch >= L'A' && ch <= L'Z') || (ch >= L'0' && ch <= L'9')) return (BYTE)ch;
    }
    if ((t[0] == L'F' || t[0] == L'f') && n <= 3) {
        int f = _wtoi(t + 1); if (f >= 1 && f <= 24) return (BYTE)(VK_F1 + f - 1);
    }
    if (!_wcsnicmp(t, L"Num", 3) && n == 4 && t[3] >= L'0' && t[3] <= L'9')
        return (BYTE)(VK_NUMPAD0 + (t[3] - L'0'));
    if (!_wcsnicmp(t, L"0x", 2)) return (BYTE)wcstoul(t, NULL, 16);
    for (unsigned i = 0; i < sizeof KEYNAMES / sizeof KEYNAMES[0]; i++)
        if (!_wcsicmp(KEYNAMES[i].name, t)) return KEYNAMES[i].vk;
    return 0;
}

static int src_parse(const wchar_t* s)
{
    while (*s == L' ') s++;
    for (int i = 0; i < S_COUNT; i++) if (!_wcsicmp(SRC_KEY[i], s)) return i;
    return -1;
}

/* ---- Where controls.ini lives ------------------------------------------
 * The installer puts the game in Program Files, which players cannot write,
 * so settings go to the launcher's per-user data folder
 * (%LOCALAPPDATA%\BleachSoulResurreccion\controls.ini). A portable copy
 * whose bin\ is writable keeps them in bin\controls.ini. Reading prefers the
 * data folder when it has one. */
#define DATA_ID L"BleachSoulResurreccion"

static void appdata_ini(wchar_t* out, int n)
{
    wchar_t la[MAX_PATH];
    DWORD k = GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH);
    if (!k || k >= MAX_PATH) { out[0] = 0; return; }
    _snwprintf(out, n, L"%ls\\%ls\\controls.ini", la, DATA_ID);
}

static int file_present(const wchar_t* p) { return p[0] && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

static int dir_writable(const wchar_t* dir)
{
    wchar_t t[MAX_PATH];
    _snwprintf(t, MAX_PATH, L"%ls\\.controls-write-test", dir);
    HANDLE h = CreateFileW(t, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    CloseHandle(h);
    return 1;
}

static void ini_for_read(const wchar_t* bin, wchar_t* out, int n)
{
    wchar_t a[MAX_PATH];
    appdata_ini(a, MAX_PATH);
    if (file_present(a)) _snwprintf(out, n, L"%ls", a);
    else _snwprintf(out, n, L"%ls\\controls.ini", bin);
}

static void ini_for_write(const wchar_t* bin, wchar_t* out, int n)
{
    wchar_t a[MAX_PATH];
    appdata_ini(a, MAX_PATH);
    if (!file_present(a) && dir_writable(bin)) { _snwprintf(out, n, L"%ls\\controls.ini", bin); return; }
    if (a[0]) {
        wchar_t d[MAX_PATH]; wcscpy(d, a);
        wchar_t* s = wcsrchr(d, L'\\'); if (s) *s = 0;
        CreateDirectoryW(d, NULL);
    }
    _snwprintf(out, n, L"%ls", a[0] ? a : L"controls.ini");
}

/* ---- INI load / save -------------------------------------------------- */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void cfg_load(const wchar_t* path, PadConfig* c)
{
    cfg_defaults(c);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return;
#define GI(name, field, lo, hi) c->field = clampi(GetPrivateProfileIntW(L"General", name, c->field, path), lo, hi)
    GI(L"KeyboardEnabled", kb_enabled, 0, 1);
    GI(L"KeyboardWithController", kb_with_pad, 0, 1);
    GI(L"ControllerEnabled", pad_enabled, 0, 1);
    GI(L"Vibration", vibration, 0, 1);
    GI(L"VibrationStrength", vib_strength, 0, 100);
    GI(L"LeftStickDeadzone", dz_left, 0, 90);
    GI(L"RightStickDeadzone", dz_right, 0, 90);
    GI(L"TriggerThreshold", trig_thr, 0, 90);
    GI(L"WalkSpeed", walk_pct, 10, 90);
    GI(L"SwapSticks", swap_sticks, 0, 1);
    GI(L"InvertLeftY", inv_ly, 0, 1);
    GI(L"InvertRightY", inv_ry, 0, 1);
    GI(L"DpadMovesLeftStick", dpad_to_stick, 0, 1);
    GI(L"LeftStickPressesDpad", stick_to_dpad, 0, 1);
    GI(L"PlayStationControllers", ps_enabled, 0, 1);
    GI(L"TouchpadIsSelect", touch_select, 0, 1);
    GI(L"RumbleMinLength", rumble_min_ms, 0, 500);
    GI(L"RumbleBoost", rumble_boost, 0, 1);
#undef GI
    wchar_t buf[128];
    for (int a = 0; a < A_COUNT; a++) {
        if (!GetPrivateProfileStringW(L"Keyboard", ACTION_KEY[a], L"\x01", buf, 128, path)) {
            c->keys[a][0] = c->keys[a][1] = 0; continue;       /* "Cross=" -> unbound */
        }
        if (buf[0] == 1) continue;                            /* missing -> default */
        wchar_t* comma = wcschr(buf, L',');
        if (comma) *comma = 0;
        c->keys[a][0] = vk_parse(buf);
        c->keys[a][1] = comma ? vk_parse(comma + 1) : 0;
    }
    for (int a = 0; a < A_PAD_COUNT; a++) {
        if (!GetPrivateProfileStringW(L"Controller", ACTION_KEY[a], L"\x01", buf, 128, path)) {
            c->src[a] = S_NONE; continue;
        }
        if (buf[0] == 1) continue;
        int s = src_parse(buf);
        if (s >= 0) c->src[a] = (BYTE)s;
    }
}

static int cfg_save(const wchar_t* path, const PadConfig* c)
{
    FILE* f = _wfopen(path, L"wb");
    if (!f) return 0;
    fprintf(f, "; BLEACH: Soul Resurreccion - controls\r\n"
               "; Edit with \"Bleach Controls.exe\" (or by hand). The game's bin\\xinput1_4.dll reads this\r\n"
               "; file and picks up changes while the game is running.\r\n\r\n[General]\r\n");
    fprintf(f, "KeyboardEnabled=%d\r\nKeyboardWithController=%d\r\nControllerEnabled=%d\r\n"
               "Vibration=%d\r\nVibrationStrength=%d\r\n"
               "; percent\r\nLeftStickDeadzone=%d\r\nRightStickDeadzone=%d\r\nTriggerThreshold=%d\r\nWalkSpeed=%d\r\n"
               "SwapSticks=%d\r\nInvertLeftY=%d\r\nInvertRightY=%d\r\n"
               "DpadMovesLeftStick=%d\r\nLeftStickPressesDpad=%d\r\n"
               "; read DualShock 4 / DualSense directly (USB or Bluetooth)\r\nPlayStationControllers=%d\r\nTouchpadIsSelect=%d\r\n"
               "; milliseconds a rumble lasts at least; boost = small motor also drives the big one\r\n"
               "RumbleMinLength=%d\r\nRumbleBoost=%d\r\n",
            c->kb_enabled, c->kb_with_pad, c->pad_enabled, c->vibration, c->vib_strength,
            c->dz_left, c->dz_right, c->trig_thr, c->walk_pct,
            c->swap_sticks, c->inv_ly, c->inv_ry, c->dpad_to_stick, c->stick_to_dpad,
            c->ps_enabled, c->touch_select, c->rumble_min_ms, c->rumble_boost);
    fprintf(f, "\r\n[Keyboard]\r\n; up to two keys per PS3 input, comma separated. None = unbound.\r\n");
    for (int a = 0; a < A_COUNT; a++) {
        wchar_t k0[32], k1[32];
        vk_name(c->keys[a][0], k0, 32); vk_name(c->keys[a][1], k1, 32);
        if (c->keys[a][1]) fprintf(f, "%ls=%ls, %ls\r\n", ACTION_KEY[a], k0, k1);
        else               fprintf(f, "%ls=%ls\r\n", ACTION_KEY[a], k0);
    }
    fprintf(f, "\r\n[Controller]\r\n; PS3 button = the button on your (XInput) controller that presses it.\r\n"
               "; Xbox names; on a PlayStation pad A=Cross B=Circle X=Square Y=Triangle LB/RB=L1/R1\r\n"
               "; LT/RT=L2/R2 LS/RS=L3/R3 Back=Share/Create Start=Options, plus PS and Touchpad.\r\n"
               "; A B X Y LB RB LT RT LS RS Back Start DpadUp DpadDown DpadLeft DpadRight PS Touchpad None\r\n");
    for (int a = 0; a < A_PAD_COUNT; a++)
        fprintf(f, "%ls=%ls\r\n", ACTION_KEY[a], SRC_KEY[c->src[a]]);
    fclose(f);
    return 1;
}

/* ---- Mapping ---------------------------------------------------------- */
static float stick_in(SHORT raw, int dzpct)
{
    float a = raw < 0 ? -(float)raw : (float)raw;
    float dz = dzpct * 327.67f;
    if (a <= dz) return 0.f;
    float n = (a - dz) / (32767.f - dz);
    if (n > 1.f) n = 1.f;
    return raw < 0 ? -n : n;
}

/* Inverse of the game's own deadzone step, so `n` is what the game ends up with. */
static SHORT stick_out(float n)
{
    if (n > -0.0005f && n < 0.0005f) return 0;
    float a = n < 0 ? -n : n;
    if (a > 1.f) a = 1.f;
    int v = (int)(GAME_DZ + 1 + a * (32767 - GAME_DZ - 1) + 0.5f);
    if (v > 32767) v = 32767;
    return (SHORT)(n < 0 ? -v : v);
}

/* The value the game sees for a stick axis (for the live test view). */
static float game_axis(SHORT raw)
{
    if (raw > GAME_DZ)  return (raw - GAME_DZ) / (float)(32767 - GAME_DZ);
    if (raw < -GAME_DZ) return (raw + GAME_DZ) / (float)(32767 - GAME_DZ);
    return 0.f;
}

static int key_down(BYTE vk) { return vk && (GetAsyncKeyState(vk) & 0x8000); }
static int act_down(const PadConfig* c, int a) { return key_down(c->keys[a][0]) || key_down(c->keys[a][1]); }
static void take_bigger(float* dst, float v) { if (fabsf(v) > fabsf(*dst)) *dst = v; }

/* pad: physical controller state or NULL. kb: read the keyboard now. */
static void map_compute(const PadConfig* c, const XGAMEPAD* pad, int kb, XGAMEPAD* out)
{
    WORD b = 0; int lt = 0, rt = 0;
    float lx = 0, ly = 0, rx = 0, ry = 0;
    int thr = c->trig_thr * 255 / 100;

    if (pad) {
        for (int o = 0; o < A_PAD_COUNT; o++) {
            int s = c->src[o], v;
            if (!s) continue;
            if (s == S_LT)      v = pad->bLeftTrigger  > thr ? pad->bLeftTrigger  : 0;
            else if (s == S_RT) v = pad->bRightTrigger > thr ? pad->bRightTrigger : 0;
            else                v = (pad->wButtons & SRC_XBIT[s]) ? 255 : 0;
            if (!v) continue;
            if (o == A_L2)      { if (v > lt) lt = v; }
            else if (o == A_R2) { if (v > rt) rt = v; }
            else b |= ACTION_XBIT[o];
        }
        float plx = stick_in(pad->sThumbLX, c->dz_left),  ply = stick_in(pad->sThumbLY, c->dz_left);
        float prx = stick_in(pad->sThumbRX, c->dz_right), pry = stick_in(pad->sThumbRY, c->dz_right);
        if (c->inv_ly) ply = -ply;
        if (c->inv_ry) pry = -pry;
        if (c->swap_sticks) { float t; t = plx; plx = prx; prx = t; t = ply; ply = pry; pry = t; }
        lx = plx; ly = ply; rx = prx; ry = pry;
        if (c->touch_select && (pad->wButtons & XB_TOUCH)) b |= XB_BACK;
    }

    if (kb) {
        for (int o = 0; o < A_PAD_COUNT; o++) {
            if (!act_down(c, o)) continue;
            if (o == A_L2) lt = 255; else if (o == A_R2) rt = 255; else b |= ACTION_XBIT[o];
        }
        float m = act_down(c, A_WALK) ? c->walk_pct / 100.f : 1.f;
        take_bigger(&lx, (float)(act_down(c, A_LRIGHT) - act_down(c, A_LLEFT)) * m);
        take_bigger(&ly, (float)(act_down(c, A_LUP)    - act_down(c, A_LDOWN)) * m);
        take_bigger(&rx, (float)(act_down(c, A_RRIGHT) - act_down(c, A_RLEFT)));
        take_bigger(&ry, (float)(act_down(c, A_RUP)    - act_down(c, A_RDOWN)));
    }

    if (c->dpad_to_stick) {
        take_bigger(&lx, (float)(!!(b & XB_DRIGHT) - !!(b & XB_DLEFT)));
        take_bigger(&ly, (float)(!!(b & XB_DUP)    - !!(b & XB_DDOWN)));
    }
    if (c->stick_to_dpad) {
        if (lx <= -0.5f) b |= XB_DLEFT;  if (lx >= 0.5f) b |= XB_DRIGHT;
        if (ly >= 0.5f)  b |= XB_DUP;    if (ly <= -0.5f) b |= XB_DDOWN;
    }

    out->wButtons = b;
    out->bLeftTrigger = (BYTE)lt; out->bRightTrigger = (BYTE)rt;
    out->sThumbLX = stick_out(lx); out->sThumbLY = stick_out(ly);
    out->sThumbRX = stick_out(rx); out->sThumbRY = stick_out(ry);
}

/* Motor levels actually sent: strength %, and with boost the small (light,
 * on/off) PS3 motor also drives the big one, since the light motor alone is
 * barely felt on modern pads. */
static void rumble_levels(const PadConfig* c, WORD big, WORD small, WORD* ob, WORD* os)
{
    unsigned pct = c->vibration ? (unsigned)c->vib_strength : 0;
    unsigned b = big, s = small;
    if (c->rumble_boost && s * 3 / 4 > b) b = s * 3 / 4;
    *ob = (WORD)(b * pct / 100); *os = (WORD)(s * pct / 100);
}

static int this_process_focused(void)
{
    HWND fg = GetForegroundWindow();
    if (!fg) return 0;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}
