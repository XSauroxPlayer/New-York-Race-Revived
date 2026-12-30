/* New York Race Revived: the port's d3d8.dll, loaded by the game's own, unchanged NYR.exe.

   NYR.exe imports Direct3DCreate8 from d3d8.dll, so Windows loads this DLL from the game folder with the exe, before
   any of the game's code runs. It
   - is the game's Direct3D 8, made with Direct3D 9 (d3d8to9.c), in a borderless full screen at the monitor's size
     (display.c);
   - writes the game's NYR.ini: language, resolution, quality, controller buttons (engine.c);
   - plays the films, which need the Indeo 5 codec Windows no longer has (film.c);
   - is the game's DirectInput, keyboard, mouse and controller, without Windows' registry writes (dinput.c);
   - keeps the game's registry keys in registry.ini (registry.c) and Windows' DLLs from writing theirs;
   - with NYR_TEST_BACKGROUND / NYR_TEST_MUTE / NYR_INPUT runs the game for tests on a PC someone is using (test.c).
   Nothing is written outside the game folder. */
#include "port.h"
#include <shlwapi.h>
#include "log.h"
#include <psapi.h>
#include <mmsystem.h>
#include <stdlib.h>
#include <stdio.h>
#include <intrin.h>

char g_game[MAX_PATH];
char g_ini[MAX_PATH];

int ini_int(const char *section, const char *key, int def)
{
    return GetPrivateProfileIntA(section, key, def, g_ini);
}

BOOL env_on(const char *name)
{
    char v[8];
    return GetEnvironmentVariableA(name, v, sizeof v) && v[0] && v[0] != '0';
}

BOOL hook_iat(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig)
{
    BYTE *base = (BYTE *)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return FALSE;
    BOOL done = FALSE;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); d->Name; d++) {
        if (lstrcmpiA((char *)base + d->Name, dll) || !d->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + d->OriginalFirstThunk);
        IMAGE_THUNK_DATA *addrs = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {
                if (IMAGE_ORDINAL(names->u1.Ordinal) != (UINT_PTR)fn) continue;
            } else {
                IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
                if ((UINT_PTR)fn < 0x10000 || lstrcmpA((char *)ibn->Name, fn)) continue;
            }
            DWORD old;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            if (orig && !done) *orig = (void *)addrs->u1.Function;
            addrs->u1.Function = (ULONG_PTR)repl;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), old, &old);
            done = TRUE;
        }
    }
    return done;
}

/* ---- d3d8.dll ---- */

void *WINAPI Direct3DCreate8(UINT sdk)
{
    void *d3d = d3d8_create();
    log_debug("Direct3DCreate8(%u) = %p (Direct3D 9)", sdk, d3d);
    return d3d;
}

void DebugSetMute(DWORD mute) { }
HRESULT WINAPI ValidateVertexShader(const DWORD *code, const DWORD *decl, const void *caps, BOOL errors, char **text)
{
    if (text) *text = NULL;
    return S_OK;
}
HRESULT WINAPI ValidatePixelShader(const DWORD *code, const void *caps, BOOL errors, char **text)
{
    if (text) *text = NULL;
    return S_OK;
}

/* ---- files ---- */

/* The game keeps a log at the root of drive C: and advertising pictures in Windows' temporary folder: here both stay in
   the game folder. NYR_LOG_LEVEL=3: every file the game opens or makes. */
static LPCSTR own_path(LPCSTR name, char *buf)
{
    if (!name || (_strnicmp(name, "c:\\NYRace", 9) && _strnicmp(name, "c:/NYRace", 9))) return name;
    wsprintfA(buf, "%s\\%s", g_game, name + 3);
    return buf;
}

static HANDLE WINAPI my_CreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                   DWORD flags, HANDLE tmpl)
{
    char buf[MAX_PATH * 2];
    name = own_path(name, buf);
    HANDLE h = CreateFileA(name, access, share, sa, disp, flags, tmpl);
    log_trace("file %s %s%s", name, access & GENERIC_WRITE ? "(write) " : "",
              h == INVALID_HANDLE_VALUE ? fmt("failed %lu", GetLastError()) : "");
    return h;
}

static DWORD WINAPI my_GetTempPathA(DWORD size, LPSTR buf)
{
    DWORD n = lstrlenA(g_game) + 1;
    if (size <= n) return n + 1;
    wsprintfA(buf, "%s\\", g_game);
    return n;
}

/* The game asked its makers' server, long gone, for the pictures of its advertising boards. */
static void *WINAPI my_InternetOpenA(LPCSTR agent, DWORD type, LPCSTR proxy, LPCSTR bypass, DWORD flags)
{
    log_line("InternetOpenA(%s): refused, the server is gone", agent ? agent : "");
    SetLastError(ERROR_NOT_SUPPORTED);
    return NULL;
}

static BOOL WINAPI my_CreateDirectoryA(LPCSTR name, LPSECURITY_ATTRIBUTES sa)
{
    BOOL ok = CreateDirectoryA(name, sa);
    log_trace("folder %s %s", name, ok ? "made" : fmt("not made %lu", GetLastError()));
    return ok;
}

/* ---- DirectInput ---- */

static HRESULT WINAPI my_DirectInputCreateA(HINSTANCE inst, DWORD version, void **out, IUnknown *outer)
{
    return dinput_create(version, out);
}

/* ---- the cursor ---- */

static BOOL WINAPI my_GetCursorPos(POINT *p)
{
    if (!GetCursorPos(p)) return FALSE;
    display_cursor(p);
    return TRUE;
}

static BOOL WINAPI my_SetCursorPos(int x, int y)
{
    POINT p = { x, y };
    display_to_screen(&p);
    if (g_test_background) return TRUE;
    return SetCursorPos(p.x, p.y);
}

static BOOL WINAPI my_ClipCursor(const RECT *r)
{
    if (g_test_background) return TRUE;
    if (!r) return ClipCursor(NULL);
    HWND w = display_window();
    RECT c;
    if (w && GetClientRect(w, &c)) {
        MapWindowPoints(w, NULL, (POINT *)&c, 2);
        return ClipCursor(&c);
    }
    return ClipCursor(r);
}

/* The engine's message loop: the keys go to our DirectInput (input_peeked). Diagnostics (log 2): each 2 s with more
   than 2000 messages, the most frequent one is logged. */
static BOOL WINAPI my_PeekMessageA(MSG *m, HWND w, UINT lo, UINT hi, UINT rm)
{
    static DWORD since, total, counts[0x400];
    static HWND last_wnd[0x400];
    BOOL got = PeekMessageA(m, w, lo, hi, rm);
    if (!got || !(rm & PM_REMOVE)) return got;
    input_peeked(m);
    if (g_log_level < 2) return got;
    total++;
    if (m->message < 0x400) {
        counts[m->message]++;
        last_wnd[m->message] = m->hwnd;
    }
    DWORD now = GetTickCount();
    if (now - since >= 2000) {
        if (total > 2000) {
            UINT top = 0;
            for (UINT i = 1; i < 0x400; i++) if (counts[i] > counts[top]) top = i;
            char cls[64] = "";
            GetClassNameA(last_wnd[top], cls, sizeof cls);
            log_line("messages: %lu in %lu ms, most %04x (%lu) to %p %s", total, now - since, top, counts[top],
                     last_wnd[top], cls);
        }
        since = now;
        total = 0;
        memset(counts, 0, sizeof counts);
    }
    return got;
}

static BOOL WINAPI my_DestroyWindow(HWND w)
{
    display_closing(w);
    return DestroyWindow(w);
}

/* The game's brightness: on its picture, never on the desktop (d3d8to9.c, gamma_set). */
static BOOL WINAPI my_SetDeviceGammaRamp(HDC dc, LPVOID ramp)
{
    if (ramp) gamma_set(ramp);
    return TRUE;
}

/* ---- modules of the game folder ---- */

static HMODULE g_hooked[128];
static int g_nhooked;
static CRITICAL_SECTION g_mod_lock;

static BOOL in_game_folder(HMODULE mod)
{
    char path[MAX_PATH];
    if (!GetModuleFileNameA(mod, path, MAX_PATH)) return FALSE;
    int n = lstrlenA(g_game);
    return !_strnicmp(path, g_game, n) && path[n] == '\\';
}

static void hook_new_modules(void);

static HMODULE WINAPI my_LoadLibraryA(LPCSTR name)
{
    HMODULE m = LoadLibraryA(name);
    if (m) hook_new_modules();
    else log_debug("LoadLibraryA(%s) failed: %lu", name, GetLastError());
    return m;
}

static HMODULE WINAPI my_LoadLibraryW(LPCWSTR name)
{
    HMODULE m = LoadLibraryW(name);
    if (m) hook_new_modules();
    return m;
}

static HMODULE WINAPI my_LoadLibraryExA(LPCSTR name, HANDLE file, DWORD flags)
{
    HMODULE m = LoadLibraryExA(name, file, flags);
    if (m && !(flags & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE))) hook_new_modules();
    return m;
}

static HMODULE WINAPI my_LoadLibraryExW(LPCWSTR name, HANDLE file, DWORD flags)
{
    HMODULE m = LoadLibraryExW(name, file, flags);
    if (m && !(flags & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE))) hook_new_modules();
    return m;
}

static FARPROC WINAPI my_GetProcAddress(HMODULE mod, LPCSTR name)
{
    FARPROC f = GetProcAddress(mod, name);
    if (!f || (UINT_PTR)name < 0x10000) return f;
    void *ours = registry_proc(name);
    if (!ours && !lstrcmpA(name, "Direct3DCreate8")) ours = Direct3DCreate8;
    if (!ours && !lstrcmpA(name, "DirectInputCreateA")) ours = my_DirectInputCreateA;
    if (!ours && !lstrcmpA(name, "LoadLibraryA")) ours = my_LoadLibraryA;
    if (!ours && !lstrcmpA(name, "LoadLibraryW")) ours = my_LoadLibraryW;
    log_trace("GetProcAddress %s%s", name, ours ? " (ours)" : "");
    return ours ? (FARPROC)ours : f;
}

/* who ends the game, for the log */
static void WINAPI my_ExitProcess(UINT code)
{
    log_line("ExitProcess(%u) called from %p", code, _ReturnAddress());
    log_close();
    ExitProcess(code);
}

static void hook_module(HMODULE mod)
{
    registry_hook(mod);
    hook_iat(mod, "KERNEL32.dll", "LoadLibraryA", my_LoadLibraryA, NULL);
    hook_iat(mod, "KERNEL32.dll", "LoadLibraryW", my_LoadLibraryW, NULL);
    hook_iat(mod, "KERNEL32.dll", "LoadLibraryExA", my_LoadLibraryExA, NULL);
    hook_iat(mod, "KERNEL32.dll", "LoadLibraryExW", my_LoadLibraryExW, NULL);
    hook_iat(mod, "KERNEL32.dll", "GetProcAddress", my_GetProcAddress, NULL);
    hook_iat(mod, "KERNEL32.dll", "ExitProcess", my_ExitProcess, NULL);
    hook_iat(mod, "KERNEL32.dll", "CreateFileA", my_CreateFileA, NULL);
    hook_iat(mod, "KERNEL32.dll", "GetTempPathA", my_GetTempPathA, NULL);
    hook_iat(mod, "WININET.dll", "InternetOpenA", my_InternetOpenA, NULL);
    if (g_log_level >= 3) hook_iat(mod, "KERNEL32.dll", "CreateDirectoryA", my_CreateDirectoryA, NULL);
    hook_iat(mod, "DINPUT.dll", "DirectInputCreateA", my_DirectInputCreateA, NULL);
    hook_iat(mod, "USER32.dll", "GetCursorPos", my_GetCursorPos, NULL);
    hook_iat(mod, "USER32.dll", "SetCursorPos", my_SetCursorPos, NULL);
    hook_iat(mod, "USER32.dll", "ClipCursor", my_ClipCursor, NULL);
    hook_iat(mod, "USER32.dll", "DestroyWindow", my_DestroyWindow, NULL);
    hook_iat(mod, "USER32.dll", "PeekMessageA", my_PeekMessageA, NULL);
    hook_iat(mod, "GDI32.dll", "SetDeviceGammaRamp", my_SetDeviceGammaRamp, NULL);
    test_hook(mod);
    engine_hook(mod);
}

/* Every module of the game folder not hooked yet (ours aside). */
static void hook_new_modules(void)
{
    HMODULE mods[512], self = NULL;
    DWORD need;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)hook_new_modules, &self);
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return;
    EnterCriticalSection(&g_mod_lock);
    for (DWORD i = 0; i < need / sizeof *mods && i < ARRAYSIZE(mods); i++) {
        BOOL seen = mods[i] == self;
        for (int j = 0; j < g_nhooked && !seen; j++) seen = g_hooked[j] == mods[i];
        if (seen || !in_game_folder(mods[i]) || g_nhooked == ARRAYSIZE(g_hooked)) continue;
        g_hooked[g_nhooked++] = mods[i];
        char path[MAX_PATH];
        GetModuleFileNameA(mods[i], path, MAX_PATH);
        hook_module(mods[i]);
        log_debug("hooked %s", path + lstrlenA(g_game) + 1);
    }
    LeaveCriticalSection(&g_mod_lock);
}

/* ---- start-up ---- */

static void init(void)
{
    GetModuleFileNameA(NULL, g_game, MAX_PATH);
    *strrchr(g_game, '\\') = 0;
    wsprintfA(g_ini, "%s\\NYRaceRevived.ini", g_game);

    g_log_level = ini_int("port", "log", 1);
    char env[16];
    if (GetEnvironmentVariableA("NYR_LOG_LEVEL", env, sizeof env)) g_log_level = atoi(env);
    if (g_log_level > 0) {
        char path[MAX_PATH];
        wsprintfA(path, "%s\\NYRaceRevived.log", g_game);
        log_open(path);
    }
    HMODULE exe = GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((BYTE *)exe + ((IMAGE_DOS_HEADER *)exe)->e_lfanew);
    log_line("New York Race Revived: game %s, exe time stamp %08lx", g_game,
             nt->FileHeader.TimeDateStamp);
    log_line("command line: %ls", GetCommandLineW());

    InitializeCriticalSection(&g_mod_lock);
    /* real pixels: the monitor's own size, and no scaling of the window by Windows */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    timeBeginPeriod(1);
    registry_init();
    test_init();
    display_init();
    engine_init();
    film_init();
    watchdog_init();
    hook_new_modules();
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        init();
    } else if (reason == DLL_PROCESS_DETACH) {
        log_line("exit");
        log_close();
    }
    return TRUE;
}
