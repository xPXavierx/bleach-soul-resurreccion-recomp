/* xinput1_4.dll - input layer for BleachRecomp.exe.
 *
 * Sits beside the game exe, loads the real XInput from System32 and hands the
 * game a remapped pad: controller buttons/sticks per controls.ini, plus the
 * keyboard merged into port 0 (only while the game window has focus).
 * Port 0 is always reported connected, which also replaces the game's own
 * hard-coded keyboard fallback with the bindings from controls.ini.
 * DualShock 4 / DualSense pads are read directly over HID (ps_hid.h) and
 * come after any XInput pads.
 * controls.ini is re-read automatically when it changes. */
#include <stdarg.h>
#include <stdio.h>
static void dbg(const char* fmt, ...);
#define PS_DEBUG_LOG dbg
#include "ps_hid.h"

static HMODULE s_self, s_real;
static DWORD (WINAPI *r_GetState)(DWORD, XSTATE*);
static DWORD (WINAPI *r_SetState)(DWORD, XVIB*);
static DWORD (WINAPI *r_GetCaps)(DWORD, DWORD, XCAPS*);
static void  (WINAPI *r_Enable)(BOOL);
static DWORD (WINAPI *r_Battery)(DWORD, BYTE, XBATTERY*);
static DWORD (WINAPI *r_Keystroke)(DWORD, DWORD, void*);
static DWORD (WINAPI *r_AudioIds)(DWORD, LPWSTR, UINT*, LPWSTR, UINT*);

static CRITICAL_SECTION s_cs;
static INIT_ONCE s_once = INIT_ONCE_STATIC_INIT;
static PadConfig s_cfg;
static wchar_t s_ini[MAX_PATH], s_bin[MAX_PATH];
static FILETIME s_ini_time;
static double s_ini_check;
static int s_debug;
static wchar_t s_log[MAX_PATH];

/* [General] Debug=1 in controls.ini -> bin\xinput_debug.log */
static void dbg(const char* fmt, ...)
{
    if (!s_debug) return;
    FILE* f = _wfopen(s_log, L"ab");
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputs("\r\n", f);
    fclose(f);
}
static void load_cfg(void)
{
    cfg_load(s_ini, &s_cfg);
    wcscpy(s_log, s_ini);
    { wchar_t* sl = wcsrchr(s_log, L'\\'); wcscpy(sl ? sl + 1 : s_log, L"xinput_debug.log"); }
    s_debug = GetPrivateProfileIntW(L"General", L"Debug", 0, s_ini);
    dbg("config loaded: pad=%d ps=%d vib=%d strength=%d kb=%d", s_cfg.pad_enabled, s_cfg.ps_enabled,
        s_cfg.vibration, s_cfg.vib_strength, s_cfg.kb_enabled);
}

#define NPHYS 8                 /* 0-3 XInput slots, 4-7 PlayStation pads */
static XSTATE s_phys[NPHYS];
static int    s_phys_ok[NPHYS];
static double s_probe[4];
static double s_last_refresh;
static XGAMEPAD s_last_out[4];
/* Rumble hold: the game pulses the motors for a few frames, which at high
 * frame rates is ~30 ms -- too short for a motor to spin up. Keep each pulse
 * going for at least RumbleMinLength ms. */
static double s_rum_until[4];
static int    s_rum_pending_off[4];
static int    s_rum_slot[4] = {-1, -1, -1, -1};
static DWORD  s_packet[4];

static double now_ms(void)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}

static FILETIME ini_time(void)
{
    WIN32_FILE_ATTRIBUTE_DATA d;
    FILETIME z = {0, 0};
    return GetFileAttributesExW(s_ini, GetFileExInfoStandard, &d) ? d.ftLastWriteTime : z;
}

static BOOL CALLBACK init_once(PINIT_ONCE o, PVOID p, PVOID* ctx)
{
    (void)o; (void)p; (void)ctx;
    InitializeCriticalSection(&s_cs);

    wchar_t path[MAX_PATH];
    UINT n = GetSystemDirectoryW(path, MAX_PATH);
    wcscpy(path + n, L"\\xinput1_4.dll");
    s_real = LoadLibraryW(path);
    if (s_real) {
        r_GetState  = (void*)GetProcAddress(s_real, "XInputGetState");
        r_SetState  = (void*)GetProcAddress(s_real, "XInputSetState");
        r_GetCaps   = (void*)GetProcAddress(s_real, "XInputGetCapabilities");
        r_Enable    = (void*)GetProcAddress(s_real, "XInputEnable");
        r_Battery   = (void*)GetProcAddress(s_real, "XInputGetBatteryInformation");
        r_Keystroke = (void*)GetProcAddress(s_real, "XInputGetKeystroke");
        r_AudioIds  = (void*)GetProcAddress(s_real, "XInputGetAudioDeviceIds");
    }

    GetModuleFileNameW(s_self, s_bin, MAX_PATH);
    wchar_t* slash = wcsrchr(s_bin, L'\\');
    if (slash) *slash = 0;
    ini_for_read(s_bin, s_ini, MAX_PATH);
    load_cfg();
    dbg("input layer started, real xinput %s", s_real ? "loaded" : "MISSING");
    s_ini_time = ini_time();
    for (int i = 0; i < 4; i++) s_probe[i] = -1e9;
    ps_start();
    return TRUE;
}

static void ensure_init(void) { InitOnceExecuteOnce(&s_once, init_once, NULL, NULL); }

static void maybe_reload(double now)
{
    if (now - s_ini_check < 500) return;
    s_ini_check = now;
    wchar_t p[MAX_PATH];
    ini_for_read(s_bin, p, MAX_PATH);
    int moved = wcscmp(p, s_ini) != 0;
    if (moved) wcscpy(s_ini, p);
    FILETIME t = ini_time();
    if (moved || CompareFileTime(&t, &s_ini_time)) {
        s_ini_time = t;
        load_cfg();
    }
}

/* Poll connected pads every time; probe empty slots once a second, since
 * XInputGetState on an empty slot is slow. */
static void refresh(double now)
{
    for (int k = 0; k < PS_MAX; k++)
        s_phys_ok[4 + k] = s_cfg.ps_enabled && ps_get(k, &s_phys[4 + k].Gamepad, NULL, NULL);
    s_last_refresh = now;
    if (!r_GetState) return;
    for (int i = 0; i < 4; i++) {
        if (!s_phys_ok[i] && now - s_probe[i] < 1000) continue;
        XSTATE st;
        if (r_GetState((DWORD)i, &st) == ERROR_SUCCESS) { s_phys[i] = st; s_phys_ok[i] = 1; }
        else { s_phys_ok[i] = 0; s_probe[i] = now; }
    }
    s_last_refresh = now;
}

/* Game port -> physical slot: connected pads in slot order. */
static int virt_slot(DWORD port)
{
    if (!s_cfg.pad_enabled) return -1;
    DWORD n = 0;
    for (int i = 0; i < NPHYS; i++)
        if (s_phys_ok[i]) { if (n == port) return i; n++; }
    return -1;
}

static void motors_send(int slot, WORD big, WORD small)
{
    if (slot >= 4) ps_rumble(slot - 4, big, small);
    else if (slot >= 0 && r_SetState) { XVIB v = { big, small }; r_SetState((DWORD)slot, &v); }
}

static void rumble_tick(double now)
{
    for (int p = 0; p < 4; p++)
        if (s_rum_pending_off[p] && now >= s_rum_until[p]) {
            s_rum_pending_off[p] = 0;
            motors_send(s_rum_slot[p], 0, 0);
            dbg("rumble port %d stop (held)", p);
        }
}

DWORD WINAPI XInputGetState(DWORD port, XSTATE* st)
{
    ensure_init();
    if (port >= 4 || !st) return ERROR_BAD_ARGUMENTS;
    DWORD ret = ERROR_SUCCESS;
    EnterCriticalSection(&s_cs);
    double now = now_ms();
    maybe_reload(now);
    rumble_tick(now);
    if (port == 0 || now - s_last_refresh > 8) refresh(now);
    int slot = virt_slot(port);
    { static int last_slot[4] = {-9, -9, -9, -9};
      if (slot != last_slot[port]) { last_slot[port] = slot;
          dbg("GetState port %lu -> %s %d", (unsigned long)port,
              slot < 0 ? "no pad" : slot < 4 ? "xinput slot" : "playstation pad", slot < 4 ? slot : slot - 4); } }
    if (slot < 0 && port != 0) {
        ret = ERROR_DEVICE_NOT_CONNECTED;
    } else {
        int kb = port == 0 && s_cfg.kb_enabled && (slot < 0 || s_cfg.kb_with_pad)
                 && this_process_focused();
        XGAMEPAD out;
        map_compute(&s_cfg, slot >= 0 ? &s_phys[slot].Gamepad : NULL, kb, &out);
        if (memcmp(&out, &s_last_out[port], sizeof out)) { s_last_out[port] = out; s_packet[port]++; }
        st->dwPacketNumber = s_packet[port];
        st->Gamepad = out;
    }
    LeaveCriticalSection(&s_cs);
    return ret;
}

DWORD WINAPI XInputGetStateEx(DWORD port, XSTATE* st) { return XInputGetState(port, st); }

DWORD WINAPI XInputSetState(DWORD port, XVIB* v)
{
    ensure_init();
    if (port >= 4 || !v) return ERROR_BAD_ARGUMENTS;
    EnterCriticalSection(&s_cs);
    double now = now_ms();
    int slot = virt_slot(port);
    WORD big, small;
    rumble_levels(&s_cfg, v->wLeftMotorSpeed, v->wRightMotorSpeed, &big, &small);
    { static XVIB last[4]; static int seen[4];
      if (!seen[port] || memcmp(&last[port], v, sizeof *v)) { seen[port] = 1; last[port] = *v;
          dbg("SetState port %lu big=%u small=%u -> slot %d, sent big=%u small=%u", (unsigned long)port,
              v->wLeftMotorSpeed, v->wRightMotorSpeed, slot, big, small); } }
    if (slot != s_rum_slot[port] && s_rum_slot[port] >= 0) motors_send(s_rum_slot[port], 0, 0);
    s_rum_slot[port] = slot;
    if (big || small) {
        s_rum_until[port] = now + s_cfg.rumble_min_ms;
        s_rum_pending_off[port] = 0;
        motors_send(slot, big, small);
    } else if (now < s_rum_until[port]) {
        s_rum_pending_off[port] = 1;          /* stop later, in rumble_tick */
    } else {
        s_rum_pending_off[port] = 0;
        motors_send(slot, 0, 0);
    }
    LeaveCriticalSection(&s_cs);
    if (slot < 0) return port == 0 ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
    return ERROR_SUCCESS;
}

DWORD WINAPI XInputGetCapabilities(DWORD port, DWORD flags, XCAPS* caps)
{
    ensure_init();
    if (port >= 4 || !caps) return ERROR_BAD_ARGUMENTS;
    EnterCriticalSection(&s_cs);
    refresh(now_ms());
    int slot = virt_slot(port);
    LeaveCriticalSection(&s_cs);
    if (slot >= 0 && slot < 4 && r_GetCaps) return r_GetCaps((DWORD)slot, flags, caps);
    if (slot < 0 && port != 0) return ERROR_DEVICE_NOT_CONNECTED;
    memset(caps, 0, sizeof *caps);
    caps->Type = 1; caps->SubType = 1;
    caps->Gamepad.wButtons = 0xF3FF;
    caps->Gamepad.bLeftTrigger = caps->Gamepad.bRightTrigger = 255;
    caps->Gamepad.sThumbLX = caps->Gamepad.sThumbLY = (SHORT)0xFFC0;
    caps->Gamepad.sThumbRX = caps->Gamepad.sThumbRY = (SHORT)0xFFC0;
    return ERROR_SUCCESS;
}

void WINAPI XInputEnable(BOOL enable) { ensure_init(); if (r_Enable) r_Enable(enable); }

DWORD WINAPI XInputGetBatteryInformation(DWORD port, BYTE dev, XBATTERY* b)
{
    ensure_init();
    if (port >= 4 || !b) return ERROR_BAD_ARGUMENTS;
    EnterCriticalSection(&s_cs);
    int slot = virt_slot(port);
    LeaveCriticalSection(&s_cs);
    if (slot >= 0 && slot < 4 && r_Battery) return r_Battery((DWORD)slot, dev, b);
    if (slot < 0 && port != 0) return ERROR_DEVICE_NOT_CONNECTED;
    b->BatteryType = 1; b->BatteryLevel = 3;   /* wired, full */
    return ERROR_SUCCESS;
}

DWORD WINAPI XInputGetKeystroke(DWORD port, DWORD res, void* ks)
{
    ensure_init();
    if (!r_Keystroke) return ERROR_DEVICE_NOT_CONNECTED;
    if (port == 0xFF) return r_Keystroke(port, res, ks);
    EnterCriticalSection(&s_cs);
    int slot = virt_slot(port);
    LeaveCriticalSection(&s_cs);
    return slot >= 0 && slot < 4 ? r_Keystroke((DWORD)slot, res, ks) : ERROR_DEVICE_NOT_CONNECTED;
}

DWORD WINAPI XInputGetAudioDeviceIds(DWORD port, LPWSTR r, UINT* rc, LPWSTR c, UINT* cc)
{
    ensure_init();
    EnterCriticalSection(&s_cs);
    int slot = virt_slot(port);
    LeaveCriticalSection(&s_cs);
    if (slot < 0 || slot >= 4 || !r_AudioIds) return ERROR_DEVICE_NOT_CONNECTED;
    return r_AudioIds((DWORD)slot, r, rc, c, cc);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) { s_self = h; DisableThreadLibraryCalls(h); }
    return TRUE;
}
