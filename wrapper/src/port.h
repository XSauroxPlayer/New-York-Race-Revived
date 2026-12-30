#pragma once
#define COBJMACROS
#include <windows.h>
#include <objbase.h>

/* Folders and files, without a trailing backslash. */
extern char g_game[MAX_PATH];       /* the game folder (NYR.exe) */
extern char g_ini[MAX_PATH];        /* <game>\NYRaceRevived.ini: the port's settings */

/* Replaces mod's import of dll!fn (a name, or MAKEINTRESOURCEA(ordinal)); FALSE if mod does not import it. */
BOOL hook_iat(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig);
int ini_int(const char *section, const char *key, int def);
BOOL env_on(const char *name);      /* an environment variable set to something other than 0 */

void registry_init(void);           /* registry.c: the game's registry keys in registry.ini */
void registry_hook(HMODULE mod);
void *registry_proc(const char *name);
void registry_put(const char *key, const char *name, DWORD type, const void *data, DWORD size, BOOL only_new);
BOOL registry_get(const char *key, const char *name, void *data, DWORD size);
void registry_shield(HMODULE mod);  /* Windows' DLLs: no registry writes */

/* display.c: the game's window and screen size */
enum { MODE_BORDERLESS, MODE_WINDOW, MODE_EXCLUSIVE };
typedef struct {
    int mode, vsync, msaa, anisotropy, max_fps;
    int width, height;                  /* the picture on the screen */
    int game_width, game_height;        /* the resolution the game is given: 1080 lines (display.c) */
} DisplaySettings;
extern DisplaySettings g_display;
void display_init(void);            /* settings, and the size the game draws at */
void display_attach(HWND w, BOOL windowed, UINT gw, UINT gh);   /* the device's window, at each (re)set */
void display_show(void);
void display_closing(HWND w);       /* the game destroys a window */
RECT display_dest(UINT w, UINT h);  /* where the game's picture goes in a w x h back buffer or window */
BOOL display_exclusive(BOOL game_windowed);
HWND display_window(void);          /* the top-level window of the game's picture */
void display_game_size(UINT *w, UINT *h);   /* the game's back buffer (its resolution) */
float display_scale(UINT gh);       /* our picture's pixels for one of a game's back buffer gh high */
void display_cursor(POINT *p);      /* the cursor as the game sees it (screen coordinates) */
void display_to_screen(POINT *p);   /* the game's screen coordinates -> the real ones (SetCursorPos) */
void display_frame_limit(void);     /* [display] max_fps: called before each Present */


void *d3d8_create(void);            /* d3d8to9.c: the game's IDirect3D8, made with Direct3D 9 */
void gamma_set(const void *ramp);   /* d3d8to9.c: the game's gamma ramp (3 x 256 WORD), applied to its picture */
void frames_capture(void *dev9, void *surface9);   /* frames.c: NYR_FRAMES */
void frames_save(void *dev, void *surf, const char *name);

/* dinput.c: the game's DirectInput (keyboard and mouse), ours */
HRESULT dinput_create(DWORD version, void **out);
BOOL input_message(HWND w, UINT msg, WPARAM wp, LPARAM lp, LRESULT *result);  /* TRUE: handled, *result */
BOOL input_pad_skip(void);          /* a controller's A, B or Start is down */
void input_peeked(const MSG *m);    /* a message the game's loop took from its queue */

/* engine.c: what the port changes in the game's own code and settings */
void engine_init(void);
void engine_hook(HMODULE mod);
BOOL engine_cockpit(void);
void film_init(void);               /* film.c: the films, instead of DirectShow's */
void film_present(const void *dib); /* d3d8to9.c: a film's picture (BITMAPINFOHEADER, 24 bits) on the screen; NULL: black */
void input_mouse_move(int dx, int dy);  /* tests: movement and buttons as if from the mouse */
void input_mouse_button(int button, BOOL down);
void input_mouse_wheel(int delta);

/* test.c: background test runs (NYR_TEST_BACKGROUND=1, NYR_TEST_MUTE=1, NYR_INPUT=...) */
extern BOOL g_test_background;
extern volatile LONG g_test_pad[7];
void test_init(void);
void test_hook(HMODULE mod);
void test_window(HWND w);           /* the game's main window exists: the test input may start */
BOOL test_key(int vk);              /* a key is down (in tests: the test's) */
BOOL test_cursor(POINT *p);         /* the cursor the game sees in tests (screen coordinates); FALSE: no test */
int test_place_x(int x);         /* how far right the game's windows go in background tests (off every monitor) */

void watchdog_init(void);           /* watchdog.c: NYR_WATCHDOG, where the main thread hangs */
void watchdog_frame(void);
