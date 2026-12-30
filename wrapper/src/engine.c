/* What the port gives the game: NYR.ini, next to NYR.exe, which the game's NYR_Setup.exe wrote.

   One line of 16 numbers: language, width, height, bits per pixel, refresh rate (0 = the default), quality (0 low, 1,
   2 high), then the joystick button (0-127, -1 = none) of ten commands. The game ends and starts NYR_Setup.exe if the
   file is missing or wrong; the port writes it at each start from NYRaceRevived.ini and the size display.c chose. */
#include "port.h"
#include "log.h"
#include <stdio.h>

/* The index is the game's language number. */
static const char *const LANGUAGES[] = { "English", "French", "German", "Italian", "Spanish", "Portuguese", "Zorgian" };

static int g_language;

/* The ten commands, in the order NYR.exe reads them from NYR.ini (0x4d9f00). In the menus "accelerate" confirms and
   "brake" goes back. */
static const struct { const char *key; int button; } COMMANDS[] = {
    { "strafe_left", 18 }, { "strafe_right", 19 }, { "strafe_up", 14 }, { "strafe_down", 15 }, { "use_bonus", 2 },
    { "accelerate", 16 }, { "brake", 17 }, { "rear_view", 9 }, { "change_view", 3 }, { "menu", 7 },
};

void engine_init(void)
{
    CreateDirectoryA(fmt("%s\\Save", g_game), NULL);    /* the game does not make it */
    char name[32];
    GetPrivateProfileStringA("game", "language", "English", name, sizeof name, g_ini);
    int lang = 0;
    for (int i = 0; i < ARRAYSIZE(LANGUAGES); i++) if (!lstrcmpiA(name, LANGUAGES[i])) lang = i;
    g_language = lang;
    int quality = ini_int("game", "quality", 2);
    if (quality < 0 || quality > 2) quality = 2;

    FILE *f = fopen(fmt("%s\\NYR.ini", g_game), "wb");
    if (!f) { log_line("engine: NYR.ini cannot be written"); return; }
    fprintf(f, "%d %d %d 32 0 %d", lang, g_display.game_width, g_display.game_height, quality);
    for (int i = 0; i < ARRAYSIZE(COMMANDS); i++) {
        int b = ini_int("controller", COMMANDS[i].key, COMMANDS[i].button);
        fprintf(f, " %d", b >= 0 && b < 128 ? b : -1);
    }
    fprintf(f, "\r\n");
    fclose(f);
    log_line("engine: language %s, %dx%d, quality %d", LANGUAGES[lang], g_display.game_width, g_display.game_height, quality);
}

/* The game's first language is Windows' own, whatever NYR.ini says (0x4d1430): here it is the player's choice. */
static LANGID WINAPI my_GetUserDefaultLangID(void)
{
    static const LANGID ids[] = { 0x409, 0x40c, 0x407, 0x410, 0x40a, 0x816 };
    return g_language < ARRAYSIZE(ids) ? ids[g_language] : ids[0];
}

void engine_hook(HMODULE mod) { hook_iat(mod, "KERNEL32.dll", "GetUserDefaultLangID", my_GetUserDefaultLangID, NULL); }

/* TRUE in the main menu, seen from inside the taxi: NYR.exe writes 0 here as it loads that world (0x40b4c2) and 3 as it
   loads a track (0x40ce2d), also its first value. */
BOOL engine_cockpit(void) { return *(const volatile int *)0x7258ac == 0; }
