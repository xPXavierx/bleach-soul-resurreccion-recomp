/* Direct DualShock 4 / DualSense support over raw HID (USB and Bluetooth).
 * Shared by xinput1_4.dll and Bleach Controls.exe.
 *
 * A manager thread looks for Sony pads every 2 s; each pad gets a reader
 * thread that parses its input reports into an XGAMEPAD (Cross=A, Circle=B,
 * Square=X, Triangle=Y, L1/R1=LB/RB, L2/R2=triggers, Share/Create=Back,
 * Options=Start, PS=XB_GUIDE, touchpad click=XB_TOUCH) and sends rumble. */
#pragma once
#include "common.h"
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>

#define PS_MAX 4

typedef struct {
    volatile LONG used, alive;
    int kind, bt;                 /* kind 4 = DualShock 4, 5 = DualSense */
    HANDLE h, thread;
    wchar_t path[512];
    USHORT in_len, out_len;
    XGAMEPAD state; int have_state;
    BYTE rum_strong, rum_weak; volatile LONG rum_dirty;
    BYTE seq;
    BYTE raw[16]; DWORD raw_len;   /* last input report, for the config tool */
} PsDev;

static PsDev g_ps[PS_MAX];
static CRITICAL_SECTION g_ps_cs;
static INIT_ONCE g_ps_once = INIT_ONCE_STATIC_INIT;

static int ps_kind(USHORT vid, USHORT pid)
{
    if (vid != 0x054C) return 0;
    switch (pid) {
    case 0x05C4: case 0x09CC: case 0x0BA0: return 4;   /* DS4 v1, v2, USB wireless adapter */
    case 0x0CE6: case 0x0DF2: return 5;                 /* DualSense, DualSense Edge */
    }
    return 0;
}

static SHORT ps_axis(int v, int invert)
{
    int r = invert ? (128 - v) * 258 : (v - 128) * 258;
    return (SHORT)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
}

/* Report layouts:
 *   0x01 over USB, DualSense : LX LY RX RY L2 R2 cnt BTN1 BTN2 BTN3   ("ds5")
 *   0x01 over USB, DS4       : LX LY RX RY BTN1 BTN2 BTN3 L2 R2       ("ds4")
 *   0x01 over Bluetooth, both: the short report, ds4 layout -- the buffer is
 *                              still the full report length, so the layout
 *                              must come from the connection, not the size.
 *   0x11 (DS4 BT full) ds4 layout at +3, 0x31 (DualSense BT full) ds5 at +2 */
static int ps_parse(int kind, int bt, const BYTE* r, DWORD n, XGAMEPAD* o)
{
    int b, ds5;
    if (n < 10) return 0;
    if (r[0] == 0x01)                   { b = 1; ds5 = (kind == 5 && !bt); }
    else if (r[0] == 0x11 && kind == 4) { b = 3; ds5 = 0; }
    else if (r[0] == 0x31 && kind == 5) { b = 2; ds5 = 1; }
    else return 0;
    if ((DWORD)(b + 10) > n) return 0;

    int lx = r[b], ly = r[b+1], rx = r[b+2], ry = r[b+3], l2, r2, b1, b2, b3;
    if (ds5) { l2 = r[b+4]; r2 = r[b+5]; b1 = r[b+7]; b2 = r[b+8]; b3 = r[b+9]; }
    else     { b1 = r[b+4]; b2 = r[b+5]; b3 = r[b+6]; l2 = r[b+7]; r2 = r[b+8]; }

    WORD w = 0;
    static const WORD hat[8] = { XB_DUP, XB_DUP | XB_DRIGHT, XB_DRIGHT, XB_DDOWN | XB_DRIGHT,
                                 XB_DDOWN, XB_DDOWN | XB_DLEFT, XB_DLEFT, XB_DUP | XB_DLEFT };
    if ((b1 & 0x0F) < 8) w |= hat[b1 & 0x0F];
    if (b1 & 0x10) w |= XB_X;      /* Square   */
    if (b1 & 0x20) w |= XB_A;      /* Cross    */
    if (b1 & 0x40) w |= XB_B;      /* Circle   */
    if (b1 & 0x80) w |= XB_Y;      /* Triangle */
    if (b2 & 0x01) w |= XB_LB;
    if (b2 & 0x02) w |= XB_RB;
    if (b2 & 0x10) w |= XB_BACK;   /* Share / Create */
    if (b2 & 0x20) w |= XB_START;  /* Options */
    if (b2 & 0x40) w |= XB_LTHUMB;
    if (b2 & 0x80) w |= XB_RTHUMB;
    if (b3 & 0x01) w |= XB_GUIDE;  /* PS */
    if (b3 & 0x02) w |= XB_TOUCH;  /* touchpad click */

    o->wButtons = w;
    o->bLeftTrigger = (BYTE)l2; o->bRightTrigger = (BYTE)r2;
    o->sThumbLX = ps_axis(lx, 0); o->sThumbLY = ps_axis(ly, 1);
    o->sThumbRX = ps_axis(rx, 0); o->sThumbRY = ps_axis(ry, 1);
    return 1;
}

static DWORD ps_crc32(const BYTE* p, int n, DWORD crc)
{
    for (int i = 0; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return crc;
}

static void ps_send_rumble(PsDev* d, HANDLE ev)
{
    BYTE out[1024];
    memset(out, 0, sizeof out);
    BYTE strong = d->rum_strong, weak = d->rum_weak;
    int len;
    if (d->kind == 4 && !d->bt) {
        out[0] = 0x05; out[1] = 0x01; out[4] = weak; out[5] = strong;
        len = d->out_len ? d->out_len : 32;
    } else if (d->kind == 4) {
        out[0] = 0x11; out[1] = 0xC0; out[3] = 0x01; out[6] = weak; out[7] = strong;
        len = 78;
    } else if (!d->bt) {
        out[0] = 0x02; out[1] = 0x03; out[3] = weak; out[4] = strong; out[1 + 38] = 0x04;
        len = d->out_len ? d->out_len : 48;
    } else {
        out[0] = 0x31; out[1] = (BYTE)(d->seq << 4); d->seq = (BYTE)((d->seq + 1) & 15);
        out[2] = 0x10; out[3] = 0x03; out[5] = weak; out[6] = strong; out[3 + 38] = 0x04;
        len = 78;
    }
    /* Bluetooth: the interrupt-channel write (WriteFile) is what the pads
     * act on; Windows wants the buffer padded to the device's output length. */
    if (d->bt && d->out_len > len) len = d->out_len;
    if (len > (int)sizeof out) len = sizeof out;
    if (d->bt) {
        BYTE seed = 0xA2;
        DWORD crc = ~ps_crc32(out, 74, ps_crc32(&seed, 1, 0xFFFFFFFFu));
        out[74] = (BYTE)crc; out[75] = (BYTE)(crc >> 8); out[76] = (BYTE)(crc >> 16); out[77] = (BYTE)(crc >> 24);
    }
    OVERLAPPED ov; memset(&ov, 0, sizeof ov); ov.hEvent = ev; ResetEvent(ev);
    DWORD done = 0; BOOL ok = WriteFile(d->h, out, (DWORD)len, &done, &ov);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(ev, 200) != WAIT_OBJECT_0) CancelIo(d->h);
        ok = GetOverlappedResult(d->h, &ov, &done, TRUE);
    }
    /* Fallback: control-channel SET_REPORT with the exact report size. */
    BOOL ok2 = TRUE;
    if (!ok) ok2 = HidD_SetOutputReport(d->h, out, (ULONG)(d->bt ? 78 : len));
#ifdef PS_DEBUG_LOG
    PS_DEBUG_LOG("ps rumble strong=%u weak=%u write=%s fallback=%s len=%d",
                 strong, weak, ok ? "ok" : "fail", ok ? "-" : (ok2 ? "ok" : "fail"), len);
#else
    (void)ok2;
#endif
}

static DWORD WINAPI ps_reader(LPVOID p)
{
    PsDev* d = (PsDev*)p;
    BYTE buf[1024];
    OVERLAPPED ov; memset(&ov, 0, sizeof ov);
    ov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE wev = CreateEventW(NULL, TRUE, FALSE, NULL);
    DWORD want = d->in_len && d->in_len <= sizeof buf ? d->in_len : 64;
    int pending = 0;
    for (;;) {
        DWORD got = 0;
        if (!pending) {
            ResetEvent(ov.hEvent);
            if (ReadFile(d->h, buf, want, &got, &ov)) goto have;
            if (GetLastError() != ERROR_IO_PENDING) break;
            pending = 1;
        }
        DWORD w = WaitForSingleObject(ov.hEvent, 50);
        if (w == WAIT_OBJECT_0) {
            pending = 0;
            if (!GetOverlappedResult(d->h, &ov, &got, FALSE)) break;
have:       {
                XGAMEPAD g;
                if (ps_parse(d->kind, d->bt, buf, got, &g)) {
                    EnterCriticalSection(&g_ps_cs);
                    d->state = g; d->have_state = 1;
                    memcpy(d->raw, buf, 16); d->raw_len = got;
                    LeaveCriticalSection(&g_ps_cs);
                }
            }
        } else if (w != WAIT_TIMEOUT) break;
        if (InterlockedExchange(&d->rum_dirty, 0)) ps_send_rumble(d, wev);
    }
    if (pending) { CancelIo(d->h); DWORD x; GetOverlappedResult(d->h, &ov, &x, TRUE); }
    CloseHandle(ov.hEvent); CloseHandle(wev);
    EnterCriticalSection(&g_ps_cs);
    d->have_state = 0;
    LeaveCriticalSection(&g_ps_cs);
    CloseHandle(d->h); d->h = NULL;
    InterlockedExchange(&d->alive, 0);
    return 0;
}

static void ps_scan(void)
{
    for (int i = 0; i < PS_MAX; i++)
        if (g_ps[i].used && !g_ps[i].alive) {
            WaitForSingleObject(g_ps[i].thread, INFINITE);
            CloseHandle(g_ps[i].thread);
            g_ps[i].thread = NULL;
            InterlockedExchange(&g_ps[i].used, 0);
        }

    GUID guid; HidD_GetHidGuid(&guid);
    HDEVINFO di = SetupDiGetClassDevsW(&guid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (di == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA ifd; ifd.cbSize = sizeof ifd;
    for (DWORD idx = 0; SetupDiEnumDeviceInterfaces(di, NULL, &guid, idx, &ifd); idx++) {
        union { SP_DEVICE_INTERFACE_DETAIL_DATA_W d; BYTE raw[2048]; } det;
        det.d.cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(di, &ifd, &det.d, sizeof det, NULL, NULL)) continue;
        const wchar_t* path = det.d.DevicePath;

        int known = 0, free_i = -1;
        for (int i = 0; i < PS_MAX; i++) {
            if (g_ps[i].used && !_wcsicmp(g_ps[i].path, path)) known = 1;
            if (!g_ps[i].used && free_i < 0) free_i = i;
        }
        if (known || free_i < 0) continue;

        HANDLE q = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (q == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES at; at.Size = sizeof at;
        int kind = HidD_GetAttributes(q, &at) ? ps_kind(at.VendorID, at.ProductID) : 0;
        CloseHandle(q);
        if (!kind) continue;

        HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
        if (h == INVALID_HANDLE_VALUE)
            h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
        if (h == INVALID_HANDLE_VALUE) continue;
        PHIDP_PREPARSED_DATA pp; HIDP_CAPS caps; memset(&caps, 0, sizeof caps);
        if (HidD_GetPreparsedData(h, &pp)) { HidP_GetCaps(pp, &caps); HidD_FreePreparsedData(pp); }
        if (caps.UsagePage != 1 || (caps.Usage != 5 && caps.Usage != 4)) { CloseHandle(h); continue; }
        HidD_SetNumInputBuffers(h, 4);

        PsDev* d = &g_ps[free_i];
        memset(d, 0, sizeof *d);
        d->kind = kind; d->h = h;
        d->in_len = caps.InputReportByteLength; d->out_len = caps.OutputReportByteLength;
        d->bt = d->in_len != 64;
        wcsncpy(d->path, path, 511);
        d->used = 1; d->alive = 1;
        d->thread = CreateThread(NULL, 0, ps_reader, d, 0, NULL);
        if (!d->thread) { CloseHandle(h); d->used = d->alive = 0; }
    }
    SetupDiDestroyDeviceInfoList(di);
}

static DWORD WINAPI ps_manager(LPVOID p)
{
    (void)p;
    for (;;) { ps_scan(); Sleep(2000); }
    return 0;
}

static BOOL CALLBACK ps_init_once(PINIT_ONCE o, PVOID p, PVOID* c)
{
    (void)o; (void)p; (void)c;
    InitializeCriticalSection(&g_ps_cs);
    HANDLE t = CreateThread(NULL, 0, ps_manager, NULL, 0, NULL);
    if (t) CloseHandle(t);
    return TRUE;
}

static void ps_start(void) { InitOnceExecuteOnce(&g_ps_once, ps_init_once, NULL, NULL); }

/* State of PS pad i; 0 if none connected there. */
static int ps_get(int i, XGAMEPAD* out, int* kind, int* bt)
{
    int ok = 0;
    EnterCriticalSection(&g_ps_cs);
    if (g_ps[i].used && g_ps[i].alive && g_ps[i].have_state) {
        *out = g_ps[i].state; ok = 1;
        if (kind) *kind = g_ps[i].kind;
        if (bt) *bt = g_ps[i].bt;
    }
    LeaveCriticalSection(&g_ps_cs);
    return ok;
}

static void ps_rumble(int i, WORD strong, WORD weak)
{
    PsDev* d = &g_ps[i];
    BYTE s = (BYTE)(strong >> 8), w = (BYTE)(weak >> 8);
    if (d->rum_strong == s && d->rum_weak == w) return;
    d->rum_strong = s; d->rum_weak = w;
    InterlockedExchange(&d->rum_dirty, 1);
}
