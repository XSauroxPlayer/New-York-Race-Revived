/* The game's DirectInput: ours, with the keyboard, the mouse and one controller.

   The game (DirectInputCreateA, version 0x700, IDirectInputA) reads each device's state at every frame: the keyboard's
   256 keys, the mouse, and the joysticks EnumDevices(DIDEVTYPE_JOYSTICK) gives at the start (0x58cd40; DIJOYSTATE2).

   Windows' DirectInput would record the game in the registry
   (HKCU\System\CurrentControlSet\Control\MediaProperties\PrivateProperties\DirectInput) and gives a window that is
   not in the foreground nothing, which a background test needs. Here the mouse comes from Raw Input (WM_INPUT, only
   while the game's window has the focus) and the keyboard from the window's key messages (their scan codes), both
   caught in the window procedure (display.c calls input_message). Tests add events (input_mouse_*, posted keys).

   The controller is the first one XInput has, listed even when none is connected (it is then at rest), so that it can
   be plugged in at any time. The game takes a direction from the axes X and Y only (in the range it asks for, -1024..1024),
   so the directional pad moves them too; it learns the axes and the buttons with EnumObjects (0x5a3510). The buttons are numbered in NYRaceRevived.ini, [controller].

   Exclusive mouse, as Windows' DirectInput does it: while the mouse is acquired and the game's window is active, the
   system cursor is hidden over the window and kept inside it. */
#define DIRECTINPUT_VERSION 0x0700
#include "port.h"
#include "log.h"
#include <dinput.h>
#include <xinput.h>
#include <stdlib.h>

#define BUFFER_MAX 256

enum { KIND_MOUSE, KIND_KEYBOARD, KIND_PAD };
static const char *const KIND_NAMES[] = { "mouse", "keyboard", "controller" };

static const GUID GUID_Pad = { 0x4e595231, 0x7061, 0x6400, { 0x80, 0, 0, 0, 0, 0, 0, 1 } };

typedef struct {
    IDirectInputDevice7A iface;
    LONG ref;
    int kind;
    BOOL acquired;
    DWORD buffer;                   /* DIPROP_BUFFERSIZE */
    DWORD coop;
    DIDEVICEOBJECTDATA events[BUFFER_MAX];
    int nevents;
    DIMOUSESTATE2 mouse;
    BYTE keys[256];
    LONG range;                     /* DIPROP_RANGE: the axes go from -range to range */
} Device;

static CRITICAL_SECTION g_lock;
static Device *g_devs[3];           /* the acquired devices */
static DWORD g_seq;
static HWND g_hwnd;

/* ---- events ---- */

static void push(int kind, DWORD ofs, DWORD data)
{
    EnterCriticalSection(&g_lock);
    Device *d = g_devs[kind];
    if (d && d->acquired) {
        if (kind == KIND_MOUSE) {
            switch (ofs) {
            case DIMOFS_X: d->mouse.lX += (LONG)data; break;
            case DIMOFS_Y: d->mouse.lY += (LONG)data; break;
            case DIMOFS_Z: d->mouse.lZ += (LONG)data; break;
            default: if (ofs >= DIMOFS_BUTTON0 && ofs <= DIMOFS_BUTTON7) d->mouse.rgbButtons[ofs - DIMOFS_BUTTON0] = (BYTE)data;
            }
        } else d->keys[ofs & 0xff] = (BYTE)data;
        if (d->buffer) {
            int max = d->buffer < BUFFER_MAX ? (int)d->buffer : BUFFER_MAX;
            /* mouse movements in a row add up: a full buffer would drop the clicks */
            DIDEVICEOBJECTDATA *last = d->nevents ? &d->events[d->nevents - 1] : NULL;
            if (kind == KIND_MOUSE && last && last->dwOfs == ofs && ofs <= (DWORD)DIMOFS_Z) last->dwData += data;
            else {
                if (d->nevents == max) {
                    memmove(d->events, d->events + 1, (d->nevents - 1) * sizeof *d->events);
                    d->nevents--;
                }
                d->events[d->nevents++] = (DIDEVICEOBJECTDATA){ ofs, data, GetTickCount(), g_seq++ };
            }
        }
    }
    LeaveCriticalSection(&g_lock);
}

void input_mouse_move(int dx, int dy)
{
    if (dx) push(KIND_MOUSE, DIMOFS_X, (DWORD)dx);
    if (dy) push(KIND_MOUSE, DIMOFS_Y, (DWORD)dy);
}

void input_mouse_button(int button, BOOL down)
{
    if (button >= 0 && button < 8) push(KIND_MOUSE, DIMOFS_BUTTON0 + button, down ? 0x80 : 0);
}

void input_mouse_wheel(int delta) { push(KIND_MOUSE, DIMOFS_Z, (DWORD)delta); }

/* every key and button up: the window lost the focus (Windows' DirectInput stops reporting there too) */
static void release_all(void)
{
    EnterCriticalSection(&g_lock);
    Device *k = g_devs[KIND_KEYBOARD], *m = g_devs[KIND_MOUSE];
    for (int i = 0; k && i < 256; i++) if (k->keys[i]) push(KIND_KEYBOARD, i, 0);
    for (int i = 0; m && i < 8; i++) if (m->mouse.rgbButtons[i]) push(KIND_MOUSE, DIMOFS_BUTTON0 + i, 0);
    LeaveCriticalSection(&g_lock);
}

static void raw_input(HRAWINPUT h)
{
    RAWINPUT ri;
    UINT size = sizeof ri;
    if (GetRawInputData(h, RID_INPUT, &ri, &size, sizeof ri.header) == (UINT)-1 || ri.header.dwType != RIM_TYPEMOUSE)
        return;
    const RAWMOUSE *m = &ri.data.mouse;
    if (m->usFlags & MOUSE_MOVE_ABSOLUTE) {
        /* remote desktops and tablets: positions in 0..65535 of the screen (or the virtual desktop) */
        static LONG lx = -1, ly = -1;
        BOOL virt = (m->usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
        int w = GetSystemMetrics(virt ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
        int hgt = GetSystemMetrics(virt ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);
        LONG x = MulDiv(m->lLastX, w, 65535), y = MulDiv(m->lLastY, hgt, 65535);
        if (lx >= 0) input_mouse_move(x - lx, y - ly);
        lx = x;
        ly = y;
    } else input_mouse_move(m->lLastX, m->lLastY);
    static const USHORT down[5] = { RI_MOUSE_BUTTON_1_DOWN, RI_MOUSE_BUTTON_2_DOWN, RI_MOUSE_BUTTON_3_DOWN,
                                    RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_5_DOWN };
    for (int i = 0; i < 5; i++) {
        if (m->usButtonFlags & down[i]) input_mouse_button(i, TRUE);
        if (m->usButtonFlags & (down[i] << 1)) input_mouse_button(i, FALSE);
    }
    if (m->usButtonFlags & RI_MOUSE_WHEEL) input_mouse_wheel((SHORT)m->usButtonData);
}

/* The DIK code of a key message: the scan code, + 0x80 for the extended keys (arrows, right Ctrl, keypad Enter...). */
static DWORD dik_of(WPARAM vk, LPARAM lp)
{
    DWORD sc = (lp >> 16) & 0xff;
    if (!sc) sc = MapVirtualKeyA((UINT)vk, MAPVK_VK_TO_VSC);
    if (lp & (1 << 24)) sc |= 0x80;
    if (vk == VK_PAUSE) sc = DIK_PAUSE;
    if (vk == VK_NUMLOCK) sc = DIK_NUMLOCK;
    return sc;
}

static BOOL mouse_exclusive(void)
{
    Device *m = g_devs[KIND_MOUSE];
    return m && m->acquired && (m->coop & DISCL_EXCLUSIVE) && !g_test_background && GetForegroundWindow() == g_hwnd;
}

/* the system cursor kept in the game's client area while the mouse is exclusive */
static void clip(BOOL on)
{
    static BOOL clipped;
    if (on && mouse_exclusive()) {
        RECT c;
        GetClientRect(g_hwnd, &c);
        MapWindowPoints(g_hwnd, NULL, (POINT *)&c, 2);
        ClipCursor(&c);
        clipped = TRUE;
    } else if (clipped) {
        ClipCursor(NULL);
        clipped = FALSE;
    }
}

/* The keys, from the engine's message loop. */
void input_peeked(const MSG *m)
{
    if (!g_hwnd || m->hwnd != g_hwnd) return;
    if (m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN) {
        log_trace("input: key %02lx down", dik_of(m->wParam, m->lParam));
        if (!(m->lParam & (1 << 30))) push(KIND_KEYBOARD, dik_of(m->wParam, m->lParam), 0x80);  /* not auto-repeat */
    } else if (m->message == WM_KEYUP || m->message == WM_SYSKEYUP)
        push(KIND_KEYBOARD, dik_of(m->wParam, m->lParam), 0);
}

BOOL input_message(HWND w, UINT msg, WPARAM wp, LPARAM lp, LRESULT *result)
{
    if (w != g_hwnd) return FALSE;
    switch (msg) {
    case WM_INPUT:
        raw_input((HRAWINPUT)lp);
        break;
    case WM_SYSKEYDOWN:     /* no system menu on Alt or F10 (the keys are read in input_peeked) */
        if (wp != VK_F4) { *result = 0; return TRUE; }
        break;
    case WM_SYSKEYUP:
        *result = 0;
        return TRUE;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && mouse_exclusive()) {
            SetCursor(NULL);
            *result = TRUE;
            return TRUE;
        }
        break;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) { release_all(); clip(FALSE); }
        break;
    case WM_KILLFOCUS:
        release_all();
        clip(FALSE);
        break;
    case WM_LBUTTONDOWN: case WM_SETFOCUS: case WM_MOVE: case WM_SIZE:
        clip(TRUE);
        break;
    }
    return FALSE;
}

static void watch_window(HWND w)
{
    if (!w || w == g_hwnd || w == GetDesktopWindow()) return;   /* the first devices are made before the window */
    g_hwnd = w;
    RAWINPUTDEVICE rid = { 1, 2, 0, w };    /* generic desktop, mouse: only while the window has the focus */
    if (!RegisterRawInputDevices(&rid, 1, sizeof rid)) log_line("input: RegisterRawInputDevices failed: %lu", GetLastError());
    log_line("input: keyboard and mouse read from window %p", w);
}

/* ---- the controller: XInput ---- */

static DWORD (WINAPI *p_XInputGetState)(DWORD, XINPUT_STATE *);

/* FALSE: none is connected, or the game is not in front */
static BOOL pad_state(XINPUT_GAMEPAD *g)
{
    ZeroMemory(g, sizeof *g);
    if (g_test_background) {        /* tests: only the test's pad, never the one of the person at the PC */
        g->wButtons = (WORD)g_test_pad[0];
        g->sThumbLX = (SHORT)g_test_pad[1];
        g->sThumbLY = (SHORT)g_test_pad[2];
        g->sThumbRX = (SHORT)g_test_pad[3];
        g->sThumbRY = (SHORT)g_test_pad[4];
        g->bLeftTrigger = (BYTE)g_test_pad[5];
        g->bRightTrigger = (BYTE)g_test_pad[6];
        return TRUE;
    }
    static HMODULE xinput;
    if (!xinput) {
        xinput = LoadLibraryA("xinput1_4.dll");
        if (!xinput) xinput = LoadLibraryA("xinput9_1_0.dll");
        if (!xinput) return FALSE;
        p_XInputGetState = (void *)GetProcAddress(xinput, "XInputGetState");
    }
    HWND front = GetForegroundWindow();
    DWORD pid = 0;
    if (front) GetWindowThreadProcessId(front, &pid);
    if (!p_XInputGetState || pid != GetCurrentProcessId()) return FALSE;

    /* asking for a controller that is not there is slow: the search is made once a second */
    static int which = -1;
    static DWORD searched;
    XINPUT_STATE s;
    if (which >= 0 && p_XInputGetState(which, &s) == ERROR_SUCCESS) {
        *g = s.Gamepad;
        return TRUE;
    }
    which = -1;
    if (searched && GetTickCount() - searched < 1000) return FALSE;
    searched = GetTickCount() | 1;
    for (int i = 0; i < XUSER_MAX_COUNT && which < 0; i++)
        if (p_XInputGetState(i, &s) == ERROR_SUCCESS) {
            which = i;
            *g = s.Gamepad;
            log_line("input: controller %d", i + 1);
        }
    return which >= 0;
}

static LONG pad_axis(SHORT v, int dead, LONG range)
{
    int a = abs((int)v);
    if (a <= dead) return 0;
    a = min((a - dead) * range / (32767 - dead), range);
    return v < 0 ? -a : a;
}

enum { PAD_BUTTONS = 20 };

static void pad_read(DIJOYSTATE2 *js, LONG range)
{
    XINPUT_GAMEPAD g;
    ZeroMemory(js, sizeof *js);
    for (int i = 0; i < 4; i++) js->rgdwPOV[i] = (DWORD)-1;
    if (!pad_state(&g)) return;
    js->lX = pad_axis(g.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE, range);
    js->lY = -pad_axis(g.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE, range);
    if (g.wButtons & XINPUT_GAMEPAD_DPAD_LEFT) js->lX = -range;
    if (g.wButtons & XINPUT_GAMEPAD_DPAD_RIGHT) js->lX = range;
    if (g.wButtons & XINPUT_GAMEPAD_DPAD_UP) js->lY = -range;
    if (g.wButtons & XINPUT_GAMEPAD_DPAD_DOWN) js->lY = range;
    LONG rx = pad_axis(g.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE, 1000);
    LONG ry = pad_axis(g.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE, 1000);
    BOOL lt = g.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD, rt = g.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
#define B(name) ((g.wButtons & XINPUT_GAMEPAD_##name) != 0)
    const BOOL down[PAD_BUTTONS] = {    /* the numbers of NYRaceRevived.ini */
        B(A), B(B), B(X), B(Y), B(LEFT_SHOULDER), B(RIGHT_SHOULDER), B(BACK), B(START), B(LEFT_THUMB), B(RIGHT_THUMB),
        lt, rt, rx < -400, rx > 400, ry > 400, ry < -400,
        B(A) || rt, B(B) || lt, B(LEFT_SHOULDER) || rx < -400, B(RIGHT_SHOULDER) || rx > 400,
    };
#undef B
    for (int i = 0; i < PAD_BUTTONS; i++) js->rgbButtons[i] = down[i] ? 0x80 : 0;
}

BOOL input_pad_skip(void)
{
    XINPUT_GAMEPAD g;
    return pad_state(&g) && (g.wButtons & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_START));
}

/* ---- IDirectInputDevice7A ---- */

#define DEV(This) ((Device *)(This))

static HRESULT WINAPI dev_QueryInterface(IDirectInputDevice7A *This, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IDirectInputDeviceA) || IsEqualIID(riid, &IID_IDirectInputDevice2A) ||
        IsEqualIID(riid, &IID_IDirectInputDevice7A)) {
        *out = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI dev_AddRef(IDirectInputDevice7A *This) { return InterlockedIncrement(&DEV(This)->ref); }

static ULONG WINAPI dev_Release(IDirectInputDevice7A *This)
{
    LONG r = InterlockedDecrement(&DEV(This)->ref);
    if (!r) {
        EnterCriticalSection(&g_lock);
        if (g_devs[DEV(This)->kind] == DEV(This)) g_devs[DEV(This)->kind] = NULL;
        LeaveCriticalSection(&g_lock);
        free(This);
    }
    return r;
}

static DWORD dev_type(Device *d)
{
    if (d->kind == KIND_PAD) return DIDEVTYPE_JOYSTICK | (DIDEVTYPEJOYSTICK_GAMEPAD << 8);
    return d->kind == KIND_MOUSE ? DIDEVTYPE_MOUSE | (DIDEVTYPEMOUSE_UNKNOWN << 8)
                                 : DIDEVTYPE_KEYBOARD | (DIDEVTYPEKEYBOARD_PCENH << 8);
}

static HRESULT WINAPI dev_GetCapabilities(IDirectInputDevice7A *This, LPDIDEVCAPS c)
{
    if (!c || c->dwSize < sizeof(DIDEVCAPS_DX3)) return DIERR_INVALIDPARAM;
    DWORD size = c->dwSize;
    ZeroMemory(c, size);
    c->dwSize = size;
    c->dwFlags = DIDC_ATTACHED;
    c->dwDevType = dev_type(DEV(This));
    c->dwAxes = DEV(This)->kind == KIND_MOUSE ? 3 : DEV(This)->kind == KIND_PAD ? 2 : 0;
    c->dwButtons = DEV(This)->kind == KIND_MOUSE ? 5 : DEV(This)->kind == KIND_PAD ? PAD_BUTTONS : 128;
    return DI_OK;
}

/* The controller's axes X and Y, then its buttons. */
static BOOL pad_object(DWORD ofs, DIDEVICEOBJECTINSTANCEA *o)
{
    DWORD size = o->dwSize;
    ZeroMemory(o, size);
    o->dwSize = size;
    o->dwOfs = ofs;
    if (ofs == DIJOFS_X || ofs == DIJOFS_Y) {
        o->guidType = ofs == DIJOFS_X ? GUID_XAxis : GUID_YAxis;
        o->dwType = DIDFT_ABSAXIS | DIDFT_MAKEINSTANCE(ofs == DIJOFS_X ? 0 : 1);
        lstrcpyA(o->tszName, ofs == DIJOFS_X ? "X" : "Y");
        return TRUE;
    }
    if (ofs < (DWORD)DIJOFS_BUTTON(0) || ofs >= (DWORD)DIJOFS_BUTTON(PAD_BUTTONS)) return FALSE;
    o->guidType = GUID_Button;
    o->dwType = DIDFT_PSHBUTTON | DIDFT_MAKEINSTANCE(ofs - DIJOFS_BUTTON(0));
    wsprintfA(o->tszName, "%lu", ofs - DIJOFS_BUTTON(0));
    return TRUE;
}

static HRESULT WINAPI dev_GetObjectInfo(IDirectInputDevice7A *This, LPDIDEVICEOBJECTINSTANCEA o, DWORD obj, DWORD how)
{
    if (!o || o->dwSize < sizeof(DIDEVICEOBJECTINSTANCE_DX3A)) return DIERR_INVALIDPARAM;
    if (DEV(This)->kind != KIND_PAD || how != DIPH_BYOFFSET) return DIERR_UNSUPPORTED;
    return pad_object(obj, o) ? DI_OK : DIERR_OBJECTNOTFOUND;
}

/* The keyboard's keys have their names in Windows' keyboard layout. */
static HRESULT WINAPI dev_EnumObjects(IDirectInputDevice7A *This, LPDIENUMDEVICEOBJECTSCALLBACKA cb, void *ctx, DWORD f)
{
    if (!cb) return DIERR_INVALIDPARAM;
    if (DEV(This)->kind == KIND_PAD) {
        DIDEVICEOBJECTINSTANCEA o = { sizeof o };
        for (DWORD ofs = 0; ofs < (DWORD)DIJOFS_BUTTON(PAD_BUTTONS); ofs++)
            if (pad_object(ofs, &o) && cb(&o, ctx) == DIENUM_STOP) break;
        return DI_OK;
    }
    if (DEV(This)->kind != KIND_KEYBOARD) return DI_OK;
    for (DWORD dik = 1; dik < 256; dik++) {
        LONG lp = (LONG)((dik & 0x7f) << 16) | (dik & 0x80 ? 1 << 24 : 0);
        DIDEVICEOBJECTINSTANCEA o = { sizeof o };
        if (!GetKeyNameTextA(lp, o.tszName, sizeof o.tszName)) continue;
        o.guidType = GUID_Key;
        o.dwOfs = dik;
        o.dwType = DIDFT_PSHBUTTON | DIDFT_MAKEINSTANCE(dik);
        if (cb(&o, ctx) == DIENUM_STOP) break;
    }
    return DI_OK;
}

static HRESULT WINAPI dev_GetProperty(IDirectInputDevice7A *This, REFGUID g, LPDIPROPHEADER p)
{
    if ((ULONG_PTR)g == 1 /* DIPROP_BUFFERSIZE */) {
        ((DIPROPDWORD *)p)->dwData = DEV(This)->buffer;
        return DI_OK;
    }
    if ((ULONG_PTR)g == 2 /* DIPROP_AXISMODE */) {
        ((DIPROPDWORD *)p)->dwData = DIPROPAXISMODE_REL;
        return DI_OK;
    }
    /* The wheel's step, as Windows gives it (WHEEL_DELTA) */
    if ((ULONG_PTR)g == 3 /* DIPROP_GRANULARITY */ && DEV(This)->kind == KIND_MOUSE) {
        BOOL wheel = p->dwHow == DIPH_BYOFFSET && p->dwObj == DIMOFS_Z;
        ((DIPROPDWORD *)p)->dwData = wheel ? WHEEL_DELTA : 1;
        return DI_OK;
    }
    return DIERR_UNSUPPORTED;
}

static HRESULT WINAPI dev_SetProperty(IDirectInputDevice7A *This, REFGUID g, LPCDIPROPHEADER p)
{
    if ((ULONG_PTR)g == 1 /* DIPROP_BUFFERSIZE */) {
        DEV(This)->buffer = ((const DIPROPDWORD *)p)->dwData;
        log_debug("input: %s buffer %lu", KIND_NAMES[DEV(This)->kind], DEV(This)->buffer);
    }
    if ((ULONG_PTR)g == 4 /* DIPROP_RANGE */) DEV(This)->range = ((const DIPROPRANGE *)p)->lMax;
    return DI_OK;
}

static HRESULT WINAPI dev_Acquire(IDirectInputDevice7A *This)
{
    Device *d = DEV(This);
    EnterCriticalSection(&g_lock);
    BOOL was = d->acquired;
    d->acquired = TRUE;
    g_devs[d->kind] = d;
    LeaveCriticalSection(&g_lock);
    if (!was) {
        log_debug("input: %s acquired", KIND_NAMES[d->kind]);
        if (d->kind == KIND_MOUSE) clip(TRUE);
    }
    return was && d->kind != KIND_PAD ? S_FALSE : DI_OK;    /* the game takes S_FALSE for a joystick's failure */
}

static HRESULT WINAPI dev_Unacquire(IDirectInputDevice7A *This)
{
    Device *d = DEV(This);
    EnterCriticalSection(&g_lock);
    BOOL was = d->acquired;
    d->acquired = FALSE;
    d->nevents = 0;
    ZeroMemory(&d->mouse, sizeof d->mouse);
    ZeroMemory(d->keys, sizeof d->keys);
    LeaveCriticalSection(&g_lock);
    if (was) {
        log_debug("input: %s unacquired", KIND_NAMES[d->kind]);
        if (d->kind == KIND_MOUSE) clip(FALSE);
    }
    return was ? DI_OK : DI_NOEFFECT;
}

static HRESULT WINAPI dev_GetDeviceState(IDirectInputDevice7A *This, DWORD size, void *data)
{
    Device *d = DEV(This);
    if (!d->acquired) return DIERR_NOTACQUIRED;
    if (d->kind == KIND_PAD) {
        DIJOYSTATE2 js;
        pad_read(&js, d->range);
        ZeroMemory(data, size);
        memcpy(data, &js, min(size, sizeof js));
        return DI_OK;
    }
    EnterCriticalSection(&g_lock);
    const void *src = d->kind == KIND_MOUSE ? (const void *)&d->mouse : d->keys;
    DWORD n = d->kind == KIND_MOUSE ? sizeof d->mouse : sizeof d->keys;
    memcpy(data, src, min(size, n));
    if (size > n) ZeroMemory((BYTE *)data + n, size - n);
    if (d->kind == KIND_MOUSE && (d->mouse.lX || d->mouse.lY)) log_trace("input: mouse state %ld,%ld", d->mouse.lX, d->mouse.lY);
    if (d->kind == KIND_MOUSE) d->mouse.lX = d->mouse.lY = d->mouse.lZ = 0;   /* relative: the movement since */
    LeaveCriticalSection(&g_lock);
    return DI_OK;
}

static HRESULT WINAPI dev_GetDeviceData(IDirectInputDevice7A *This, DWORD size, LPDIDEVICEOBJECTDATA out, LPDWORD n,
                                        DWORD flags)
{
    Device *d = DEV(This);
    if (!n) return DIERR_INVALIDPARAM;
    if (!d->acquired) {
        *n = 0;
        return DIERR_NOTACQUIRED;
    }
    EnterCriticalSection(&g_lock);
    DWORD count = out ? min(*n, (DWORD)d->nevents) : (*n == INFINITE ? (DWORD)d->nevents : min(*n, (DWORD)d->nevents));
    if (out)
        for (DWORD i = 0; i < count; i++) {
            ZeroMemory((BYTE *)out + i * size, size);
            memcpy((BYTE *)out + i * size, &d->events[i], min(size, sizeof *d->events));
        }
    if (!(flags & DIGDD_PEEK)) {
        memmove(d->events, d->events + count, (d->nevents - count) * sizeof *d->events);
        d->nevents -= count;
    }
    LeaveCriticalSection(&g_lock);
    *n = count;
    return DI_OK;
}

static HRESULT WINAPI dev_SetDataFormat(IDirectInputDevice7A *This, LPCDIDATAFORMAT f) { return DI_OK; }
static HRESULT WINAPI dev_SetEventNotification(IDirectInputDevice7A *This, HANDLE e) { return DI_OK; }

static HRESULT WINAPI dev_SetCooperativeLevel(IDirectInputDevice7A *This, HWND hwnd, DWORD flags)
{
    log_debug("input: %s cooperative level %lx, window %p", KIND_NAMES[DEV(This)->kind], flags, hwnd);
    DEV(This)->coop = flags;
    if (DEV(This)->kind != KIND_PAD) watch_window(hwnd);    /* the game gives the joystick the desktop's window */
    return DI_OK;
}

static HRESULT WINAPI dev_GetDeviceInfo(IDirectInputDevice7A *This, LPDIDEVICEINSTANCEA i)
{
    if (!i || i->dwSize < sizeof(DIDEVICEINSTANCE_DX3A)) return DIERR_INVALIDPARAM;
    DWORD size = i->dwSize;
    ZeroMemory(i, size);
    i->dwSize = size;
    int kind = DEV(This)->kind;
    i->guidInstance = i->guidProduct = kind == KIND_MOUSE ? GUID_SysMouse : kind == KIND_PAD ? GUID_Pad : GUID_SysKeyboard;
    i->dwDevType = dev_type(DEV(This));
    lstrcpyA(i->tszInstanceName, KIND_NAMES[kind]);
    lstrcpyA(i->tszProductName, KIND_NAMES[kind]);
    return DI_OK;
}

static HRESULT WINAPI dev_Poll(IDirectInputDevice7A *This) { return DEV(This)->acquired ? DI_NOEFFECT : DIERR_NOTACQUIRED; }

#define DEV_UNSUPPORTED(name, ...) \
    static HRESULT WINAPI dev_##name(IDirectInputDevice7A *This, __VA_ARGS__) { return DIERR_UNSUPPORTED; }
DEV_UNSUPPORTED(RunControlPanel, HWND h, DWORD f)
DEV_UNSUPPORTED(Initialize, HINSTANCE i, DWORD v, REFGUID g)
DEV_UNSUPPORTED(CreateEffect, REFGUID g, LPCDIEFFECT e, LPDIRECTINPUTEFFECT *out, LPUNKNOWN o)
DEV_UNSUPPORTED(EnumEffects, LPDIENUMEFFECTSCALLBACKA cb, void *ctx, DWORD t)
DEV_UNSUPPORTED(GetEffectInfo, LPDIEFFECTINFOA e, REFGUID g)
DEV_UNSUPPORTED(GetForceFeedbackState, LPDWORD s)
DEV_UNSUPPORTED(SendForceFeedbackCommand, DWORD f)
DEV_UNSUPPORTED(EnumCreatedEffectObjects, LPDIENUMCREATEDEFFECTOBJECTSCALLBACK cb, void *ctx, DWORD f)
DEV_UNSUPPORTED(Escape, LPDIEFFESCAPE e)
DEV_UNSUPPORTED(SendDeviceData, DWORD size, LPCDIDEVICEOBJECTDATA d, LPDWORD n, DWORD f)
DEV_UNSUPPORTED(EnumEffectsInFile, LPCSTR file, LPDIENUMEFFECTSINFILECALLBACK cb, void *ctx, DWORD f)
DEV_UNSUPPORTED(WriteEffectToFile, LPCSTR file, DWORD n, LPDIFILEEFFECT e, DWORD f)

static const void *const dev_vtbl[] = {
    dev_QueryInterface, dev_AddRef, dev_Release, dev_GetCapabilities, dev_EnumObjects, dev_GetProperty,
    dev_SetProperty, dev_Acquire, dev_Unacquire, dev_GetDeviceState, dev_GetDeviceData, dev_SetDataFormat,
    dev_SetEventNotification, dev_SetCooperativeLevel, dev_GetObjectInfo, dev_GetDeviceInfo, dev_RunControlPanel,
    dev_Initialize, dev_CreateEffect, dev_EnumEffects, dev_GetEffectInfo, dev_GetForceFeedbackState,
    dev_SendForceFeedbackCommand, dev_EnumCreatedEffectObjects, dev_Escape, dev_Poll, dev_SendDeviceData,
    dev_EnumEffectsInFile, dev_WriteEffectToFile,
};

/* ---- IDirectInput7A ---- */

typedef struct { IDirectInput7A iface; LONG ref; } DInput;

static HRESULT WINAPI di_QueryInterface(IDirectInput7A *This, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IDirectInputA) || IsEqualIID(riid, &IID_IDirectInput2A) ||
        IsEqualIID(riid, &IID_IDirectInput7A)) {
        *out = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI di_AddRef(IDirectInput7A *This) { return InterlockedIncrement(&((DInput *)This)->ref); }

static ULONG WINAPI di_Release(IDirectInput7A *This)
{
    LONG r = InterlockedDecrement(&((DInput *)This)->ref);
    if (!r) free(This);
    return r;
}

static HRESULT WINAPI di_CreateDevice(IDirectInput7A *This, REFGUID g, LPDIRECTINPUTDEVICEA *out, LPUNKNOWN outer)
{
    if (!out) return E_POINTER;
    *out = NULL;
    int kind = IsEqualGUID(g, &GUID_SysMouse) ? KIND_MOUSE
             : IsEqualGUID(g, &GUID_SysKeyboard) ? KIND_KEYBOARD
             : IsEqualGUID(g, &GUID_Pad) ? KIND_PAD : -1;
    if (kind < 0) {
        log_line("input: CreateDevice %s: not a device of ours", fmt_guid(g));
        return DIERR_DEVICENOTREG;
    }
    Device *d = calloc(1, sizeof *d);
    d->iface.lpVtbl = (IDirectInputDevice7AVtbl *)dev_vtbl;
    d->ref = 1;
    d->kind = kind;
    d->range = 1000;
    *out = (LPDIRECTINPUTDEVICEA)&d->iface;
    log_debug("input: %s created", KIND_NAMES[kind]);
    return DI_OK;
}

/* The devices, as Windows lists them. */
static HRESULT WINAPI di_EnumDevices(IDirectInput7A *This, DWORD type, LPDIENUMDEVICESCALLBACKA cb, void *ctx, DWORD f)
{
    static const struct { const GUID *inst, *prod; DWORD type; const char *name; } devs[] = {
        { &GUID_SysMouse, &GUID_SysMouse, DIDEVTYPE_MOUSE | (DIDEVTYPEMOUSE_UNKNOWN << 8), "Mouse" },
        { &GUID_SysKeyboard, &GUID_SysKeyboard, DIDEVTYPE_KEYBOARD | (DIDEVTYPEKEYBOARD_PCENH << 8), "Keyboard" },
        { &GUID_Pad, &GUID_Pad, DIDEVTYPE_JOYSTICK | (DIDEVTYPEJOYSTICK_GAMEPAD << 8), "Controller" },
    };
    for (int i = 0; i < ARRAYSIZE(devs) && cb; i++) {
        if (type && type != (devs[i].type & 0xff)) continue;
        DIDEVICEINSTANCEA d = { sizeof d };
        d.guidInstance = *devs[i].inst;
        d.guidProduct = *devs[i].prod;
        d.dwDevType = devs[i].type;
        lstrcpyA(d.tszInstanceName, devs[i].name);
        lstrcpyA(d.tszProductName, devs[i].name);
        if (cb(&d, ctx) == DIENUM_STOP) break;
    }
    log_debug("input: EnumDevices type %lu", type);
    return DI_OK;
}

static HRESULT WINAPI di_GetDeviceStatus(IDirectInput7A *This, REFGUID g)
{
    return IsEqualGUID(g, &GUID_SysMouse) || IsEqualGUID(g, &GUID_SysKeyboard) || IsEqualGUID(g, &GUID_Pad)
         ? DI_OK : DI_NOTATTACHED;
}

static HRESULT WINAPI di_RunControlPanel(IDirectInput7A *This, HWND h, DWORD f) { return DIERR_UNSUPPORTED; }
static HRESULT WINAPI di_Initialize(IDirectInput7A *This, HINSTANCE i, DWORD v) { return DI_OK; }
static HRESULT WINAPI di_FindDevice(IDirectInput7A *This, REFGUID g, LPCSTR name, LPGUID out) { return DIERR_DEVICENOTREG; }
static HRESULT WINAPI di_CreateDeviceEx(IDirectInput7A *This, REFGUID g, REFIID iid, LPVOID *out, LPUNKNOWN outer)
{
    return di_CreateDevice(This, g, (LPDIRECTINPUTDEVICEA *)out, outer);
}

static const void *const di_vtbl[] = {
    di_QueryInterface, di_AddRef, di_Release, di_CreateDevice, di_EnumDevices, di_GetDeviceStatus,
    di_RunControlPanel, di_Initialize, di_FindDevice, di_CreateDeviceEx,
};

HRESULT dinput_create(DWORD version, void **out)
{
    static BOOL init;
    if (!init) {
        InitializeCriticalSection(&g_lock);
        init = TRUE;
    }
    if (!out) return E_POINTER;
    DInput *d = calloc(1, sizeof *d);
    d->iface.lpVtbl = (IDirectInput7AVtbl *)di_vtbl;
    d->ref = 1;
    *out = &d->iface;
    log_line("input: DirectInputCreate %lx: the port's keyboard, mouse and controller", version);
    return DI_OK;
}
