/* NYRaceRevived.exe: asks the language and the display mode, then starts NYR.exe, the game's own program, from the
   same folder.

   The choice is written to NYRaceRevived.ini, next to this program ([game] language, [display] mode); the port's
   d3d8.dll applies it when NYR.exe starts. [launcher] ask=0 ("don't ask again") starts the game at once; holding
   Shift while starting shows the choice again. Nothing goes outside the game folder or to the registry. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <string.h>
#include "resource.h"

/* The languages, as NYRaceRevived.ini names them (wrapper/src/engine.c); radio button IDC_ENGLISH + n. */
static const struct { const WCHAR *name; LANGID primary; } LANGUAGES[] = {
    { L"English", LANG_ENGLISH }, { L"French", LANG_FRENCH }, { L"German", LANG_GERMAN },
    { L"Italian", LANG_ITALIAN }, { L"Spanish", LANG_SPANISH },
    { L"Portuguese", LANG_PORTUGUESE },
};

/* The window's texts in each language, in the order of LANGUAGES. */
enum { T_LANG, T_MODE, T_FULL, T_WINDOW, T_DONT_ASK, T_PLAY, T_QUIT, T_COUNT };
static const WCHAR *const TEXTS[][T_COUNT] = {
    { L"Language", L"Display", L"Full screen", L"Window",
      L"Don't ask again (hold Shift while starting to see this window again)", L"Play", L"Quit" },
    { L"Langue", L"Affichage", L"Plein écran", L"Fenêtre",
      L"Ne plus demander (maintenez Maj au démarrage pour revoir cette fenêtre)", L"Jouer", L"Quitter" },
    { L"Sprache", L"Anzeige", L"Vollbild", L"Fenster",
      L"Nicht mehr fragen (beim Start Umschalt gedrückt halten, um dieses Fenster wieder zu sehen)", L"Spielen",
      L"Beenden" },
    { L"Lingua", L"Schermo", L"Schermo intero", L"Finestra",
      L"Non chiedere più (tieni premuto Maiusc all'avvio per vedere di nuovo questa finestra)", L"Gioca", L"Esci" },
    { L"Idioma", L"Pantalla", L"Pantalla completa", L"Ventana",
      L"No volver a preguntar (mantén Mayús al iniciar para ver esta ventana otra vez)", L"Jugar", L"Salir" },
    { L"Idioma", L"Ecrã", L"Ecrã inteiro", L"Janela",
      L"Não voltar a perguntar (mantenha Shift premido ao iniciar para ver esta janela de novo)", L"Jogar", L"Sair" },
};

static WCHAR g_dir[MAX_PATH], g_ini[MAX_PATH];

static void set_texts(HWND d, int lang)
{
    static const int ids[T_COUNT] = { IDC_LANG_GROUP, IDC_MODE_GROUP, IDC_FULLSCREEN, IDC_WINDOW, IDC_DONT_ASK, IDOK,
                                      IDCANCEL };
    for (int i = 0; i < T_COUNT; i++) SetDlgItemTextW(d, ids[i], TEXTS[lang][i]);
}

/* The ini's language (auto: Windows' language, else English), as an index in LANGUAGES. */
static int ini_language(void)
{
    WCHAR v[32];
    GetPrivateProfileStringW(L"game", L"language", L"auto", v, ARRAYSIZE(v), g_ini);
    for (int i = 0; i < ARRAYSIZE(LANGUAGES); i++)
        if (!lstrcmpiW(v, LANGUAGES[i].name)) return i;
    LANGID ui = PRIMARYLANGID(GetUserDefaultUILanguage());
    for (int i = 0; i < ARRAYSIZE(LANGUAGES); i++)
        if (ui == LANGUAGES[i].primary) return i;
    return 0;
}

static int checked_language(HWND d)
{
    for (int i = 0; i < ARRAYSIZE(LANGUAGES); i++)
        if (IsDlgButtonChecked(d, IDC_ENGLISH + i) == BST_CHECKED) return i;
    return 0;
}

static INT_PTR CALLBACK choice_proc(HWND d, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)lp;
    switch (msg) {
    case WM_INITDIALOG: {
        int lang = ini_language();
        CheckRadioButton(d, IDC_ENGLISH, IDC_PORTUGUESE, IDC_ENGLISH + lang);
        WCHAR v[32];
        GetPrivateProfileStringW(L"display", L"mode", L"borderless", v, ARRAYSIZE(v), g_ini);
        CheckRadioButton(d, IDC_FULLSCREEN, IDC_WINDOW, !lstrcmpiW(v, L"window") ? IDC_WINDOW : IDC_FULLSCREEN);
        set_texts(d, lang);
        HICON icon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(IDI_GAME));
        if (icon) {
            SendMessageW(d, WM_SETICON, ICON_BIG, (LPARAM)icon);
            SendMessageW(d, WM_SETICON, ICON_SMALL, (LPARAM)icon);
        }
        SetForegroundWindow(d);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_ENGLISH: case IDC_FRENCH: case IDC_GERMAN: case IDC_ITALIAN: case IDC_SPANISH:
        case IDC_PORTUGUESE:
            set_texts(d, checked_language(d));
            return TRUE;
        case IDOK: {
            WCHAR mode[32];
            GetPrivateProfileStringW(L"display", L"mode", L"borderless", mode, ARRAYSIZE(mode), g_ini);
            /* Full screen keeps an "exclusive" written by hand */
            const WCHAR *full = !lstrcmpiW(mode, L"exclusive") ? L"exclusive" : L"borderless";
            WritePrivateProfileStringW(L"game", L"language", LANGUAGES[checked_language(d)].name, g_ini);
            WritePrivateProfileStringW(L"display", L"mode",
                                       IsDlgButtonChecked(d, IDC_WINDOW) == BST_CHECKED ? L"window" : full, g_ini);
            WritePrivateProfileStringW(L"launcher", L"ask",
                                       IsDlgButtonChecked(d, IDC_DONT_ASK) == BST_CHECKED ? L"0" : L"1", g_ini);
            EndDialog(d, IDOK);
            return TRUE;
        }
        case IDCANCEL:
            EndDialog(d, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/* Windows' "8 and 16-bit" detector (apphelp.dll, DsDWM8And16Bit) looks at every program without a manifest naming
   Windows 8 or later; for NYR.exe it writes a compatibility layer into the registry (AppCompatFlags\Layers, HKCU and
   HKLM). It stays off in a process whose PEB has bit 0x100 in the upper half of AppCompatFlagsUser: set in both PEBs
   (32-bit, and the 64-bit one of WOW64) before the game runs. */
typedef LONG (NTAPI *QueryProcess)(HANDLE, ULONG, void *, ULONG, ULONG *);
typedef LONG (NTAPI *Wow64Memory64)(HANDLE, ULONG64, void *, ULONG64, ULONG64 *);
typedef struct { LONG status; ULONG pad; ULONG64 peb, affinity, priority, pid, parent; } BasicInfo64;

static void no_8_16_bit_detector(HANDLE proc)
{
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    QueryProcess query = (QueryProcess)GetProcAddress(nt, "NtQueryInformationProcess");
    QueryProcess query64 = (QueryProcess)GetProcAddress(nt, "NtWow64QueryInformationProcess64");
    Wow64Memory64 read64 = (Wow64Memory64)GetProcAddress(nt, "NtWow64ReadVirtualMemory64");
    Wow64Memory64 write64 = (Wow64Memory64)GetProcAddress(nt, "NtWow64WriteVirtualMemory64");
    ULONG_PTR peb32 = 0;
    DWORD v = 0;
    if (query && query(proc, 26 /* ProcessWow64Information */, &peb32, sizeof peb32, NULL) >= 0 && peb32 &&
        ReadProcessMemory(proc, (BYTE *)peb32 + 0x1e4, &v, 4, NULL)) {
        v |= 0x100;
        WriteProcessMemory(proc, (BYTE *)peb32 + 0x1e4, &v, 4, NULL);
    }
    BasicInfo64 bi = { 0 };
    if (query64 && read64 && write64 && query64(proc, 0, &bi, sizeof bi, NULL) >= 0 && bi.peb &&
        read64(proc, bi.peb + 0x2d4, &v, 4, NULL) >= 0) {
        v |= 0x100;
        write64(proc, bi.peb + 0x2d4, &v, 4, NULL);
    }
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmd, int show)
{
    (void)prev; (void)cmd;
    GetModuleFileNameW(NULL, g_dir, MAX_PATH);
    *wcsrchr(g_dir, L'\\') = 0;
    wsprintfW(g_ini, L"%s\\NYRaceRevived.ini", g_dir);

    BOOL ask = GetPrivateProfileIntW(L"launcher", L"ask", 1, g_ini) || GetAsyncKeyState(VK_SHIFT) < 0;
    if (ask && DialogBoxW(inst, MAKEINTRESOURCEW(IDD_CHOICE), NULL, choice_proc) != IDOK) return 0;

    WCHAR exe[MAX_PATH], line[MAX_PATH + 2];
    wsprintfW(exe, L"%s\\NYR.exe", g_dir);
    wsprintfW(line, L"\"%s\"", exe);
    STARTUPINFOW si = { sizeof si };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = (WORD)show;
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(exe, line, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, g_dir, &si, &pi)) {
        WCHAR msg[MAX_PATH + 64];
        wsprintfW(msg, L"Cannot start %s (error %lu).", exe, GetLastError());
        MessageBoxW(NULL, msg, L"New York Race", MB_ICONERROR);
        return 1;
    }
    no_8_16_bit_detector(pi.hProcess);
    ResumeThread(pi.hThread);
    /* The game's window comes a few seconds later, when this program is gone: Windows would keep it behind
       whatever is in front by then. The click on Play lets this program give the game the foreground. */
    AllowSetForegroundWindow(pi.dwProcessId);
    WaitForInputIdle(pi.hProcess, 10000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
