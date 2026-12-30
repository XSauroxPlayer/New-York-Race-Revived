/* The films (Movies\*.avi: Indeo 5 pictures, MS ADPCM sound), instead of DirectShow's.

   The game asks DirectShow for a filter graph, opens the film, puts its window over the game's, runs it, then asks
   every half second whether it has ended or stops it at Space, Enter or Esc. DirectShow would need the Indeo 5 codec,
   which Windows no longer has, and stretched the picture to the whole window. The graph the game gets is this one: Run
   plays the whole film, 4:3, on the game's own Direct3D device (film_present), and returns at its end or at one of
   those keys. Video for Windows reads the file; Ir50_32.dll, next to the game, is registered for this process only;
   the sound's position is the clock. */
#include "port.h"
#include "log.h"
#include <dshow.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <msacm.h>
#include <vfw.h>
#include <stdlib.h>

/* ---- Indeo 5 ---- */

#define IV50 mmioFOURCC('i', 'v', '5', '0')
static DRIVERPROC g_indeo;

/* Windows sends ICM_GETINFO (and other queries) to a codec installed as a function with no open instance (driver
   id 0): Indeo 5 then reads its instance at address 8 and crashes. Those messages go to an instance of ours. */
static LRESULT CALLBACK indeo_proc(DWORD_PTR id, HDRVR drv, UINT msg, LPARAM a, LPARAM b)
{
    static DWORD_PTR query;
    if (!id && msg >= DRV_USER) {
        if (!query) {
            ICOPEN open = { sizeof open, ICTYPE_VIDEO, IV50, 0, ICMODE_QUERY };
            g_indeo(0, drv, DRV_LOAD, 0, 0);
            g_indeo(0, drv, DRV_ENABLE, 0, 0);
            if (!(query = g_indeo(0, drv, DRV_OPEN, 0, (LPARAM)&open))) return ICERR_ERROR;
        }
        id = query;
    }
    return g_indeo(id, drv, msg, a, b);
}

static BOOL indeo_install(void)
{
    static BOOL done, ok;
    if (done) return ok;
    done = TRUE;
    HMODULE m = LoadLibraryA(fmt("%s\\Ir50_32.dll", g_game));
    g_indeo = m ? (DRIVERPROC)GetProcAddress(m, "DriverProc") : NULL;
    ok = g_indeo && ICInstall(ICTYPE_VIDEO, IV50, (LPARAM)indeo_proc, NULL, ICINSTALL_FUNCTION);
    if (!ok) log_line("film: Indeo 5 not available (Ir50_32.dll %p, error %lu)", m, GetLastError());
    return ok;
}

/* ---- the sound ---- */

typedef struct { HWAVEOUT out; WAVEHDR hdr; DWORD rate; } Sound;

/* The whole track as 16-bit PCM, then one buffer for waveOut. */
static BOOL sound_open(Sound *s, PAVIFILE file)
{
    PAVISTREAM st = NULL;
    HACMSTREAM acm = NULL;
    BYTE format[256], *src = NULL;
    WAVEFORMATEX *in = (WAVEFORMATEX *)format, pcm = { WAVE_FORMAT_PCM };
    LONG size = sizeof format, bytes = 0, got = 0, n = 0;
    DWORD room = 0;
    if (AVIFileGetStream(file, &st, streamtypeAUDIO, 0)) return FALSE;
    if (AVIStreamReadFormat(st, 0, format, &size)) goto done;
    pcm.nChannels = in->nChannels;
    pcm.nSamplesPerSec = s->rate = in->nSamplesPerSec;
    pcm.wBitsPerSample = 16;
    pcm.nBlockAlign = 2 * pcm.nChannels;
    pcm.nAvgBytesPerSec = pcm.nSamplesPerSec * pcm.nBlockAlign;
    LONG blocks = AVIStreamLength(st), total = blocks * in->nBlockAlign;
    if (!(src = malloc(total))) goto done;
    while (n < blocks && !AVIStreamRead(st, AVIStreamStart(st) + n, blocks - n, src + bytes, total - bytes, &size, &got) && got > 0) {
        n += got;
        bytes += size;
    }
    if (acmStreamOpen(&acm, NULL, in, &pcm, NULL, 0, 0, ACM_STREAMOPENF_NONREALTIME) ||
        acmStreamSize(acm, bytes, &room, ACM_STREAMSIZEF_SOURCE) || !(s->hdr.lpData = malloc(room))) goto done;
    ACMSTREAMHEADER h = { sizeof h, 0, 0, src, bytes, 0, 0, (BYTE *)s->hdr.lpData, room };
    if (!acmStreamPrepareHeader(acm, &h, 0)) {
        acmStreamConvert(acm, &h, ACM_STREAMCONVERTF_BLOCKALIGN);
        s->hdr.dwBufferLength = h.cbDstLengthUsed;
        acmStreamUnprepareHeader(acm, &h, 0);
    }
    if (s->hdr.dwBufferLength && !waveOutOpen(&s->out, WAVE_MAPPER, &pcm, 0, 0, CALLBACK_NULL)) {
        waveOutPrepareHeader(s->out, &s->hdr, sizeof s->hdr);
        waveOutWrite(s->out, &s->hdr, sizeof s->hdr);
    }
done:
    if (acm) acmStreamClose(acm, 0);
    free(src);
    AVIStreamRelease(st);
    return s->out != NULL;
}

static void sound_close(Sound *s)
{
    if (s->out) {
        waveOutReset(s->out);
        waveOutUnprepareHeader(s->out, &s->hdr, sizeof s->hdr);
        waveOutClose(s->out);
    }
    free(s->hdr.lpData);
}

/* Milliseconds since the start: the sound's position, or the clock's without a sound or after its end. */
static DWORD play_ms(Sound *s, DWORD start)
{
    MMTIME t = { TIME_SAMPLES };
    if (!s->out || (s->hdr.dwFlags & WHDR_DONE) || waveOutGetPosition(s->out, &t, sizeof t) || t.wType != TIME_SAMPLES)
        return timeGetTime() - start;
    return (DWORD)((ULONGLONG)t.u.sample * 1000 / s->rate);
}

/* ---- the film ---- */

static WCHAR g_path[MAX_PATH];

static BOOL skip_key(void)
{
    static const int keys[] = { VK_SPACE, VK_RETURN, VK_ESCAPE };
    BOOL pad = input_pad_skip();
    for (int i = 0; i < ARRAYSIZE(keys); i++) if (test_key(keys[i])) return TRUE;
    return pad;
}

static void play(void)
{
    PAVIFILE file = NULL;
    PAVISTREAM vs = NULL;
    PGETFRAME gf = NULL;
    Sound snd = { 0 };
    MSG m;
    if (!indeo_install()) return;
    AVIFileInit();
    timeBeginPeriod(1);
    if (AVIFileOpenW(&file, g_path, OF_READ | OF_SHARE_DENY_NONE, NULL) || AVIFileGetStream(file, &vs, streamtypeVIDEO, 0)) {
        log_line("film: cannot open %ls", g_path);
        goto done;
    }
    AVISTREAMINFOW info;
    AVIStreamInfoW(vs, &info, sizeof info);
    BITMAPINFOHEADER want = { sizeof want, info.rcFrame.right - info.rcFrame.left, info.rcFrame.bottom - info.rcFrame.top,
                              1, 24, BI_RGB };     /* the codec has no 32-bit output */
    if (!(gf = AVIStreamGetFrameOpen(vs, &want))) {
        log_line("film: no decoder for %ls", g_path);
        goto done;
    }
    LONG first = AVIStreamStart(vs), frames = AVIStreamLength(vs), shown = -1, pictures = 0;
    double fps = (double)info.dwRate / info.dwScale;
    while (skip_key()) Sleep(10);           /* a key still held from the menu */
    BOOL sound = sound_open(&snd, file), skipped = FALSE, quit = FALSE;
    DWORD start = timeGetTime();
    log_line("film: %ls, %ldx%ld, %ld pictures at %.2f a second, sound %s", g_path, want.biWidth, want.biHeight, frames,
             fps, sound ? "on" : "missing");
    while (!skipped && !quit) {
        while (!quit && PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) { quit = TRUE; PostQuitMessage((int)m.wParam); }
            else { TranslateMessage(&m); DispatchMessageA(&m); }
        }
        LONG frame = (LONG)(play_ms(&snd, start) * fps / 1000);
        if (frame >= frames) break;
        if (frame != shown) {
            BITMAPINFOHEADER *bi = AVIStreamGetFrame(gf, first + frame);
            if (bi) film_present(bi);
            shown = frame;
            pictures++;
        } else Sleep(2);
        skipped = skip_key();
    }
    log_line("film: %s after %lu ms, %ld pictures shown", skipped ? "skipped" : "ended", timeGetTime() - start, pictures);
    film_present(NULL);
    sound_close(&snd);
    while (skip_key()) Sleep(10);           /* the menu must not get the key that skipped the film */
done:
    if (gf) AVIStreamGetFrameClose(gf);
    if (vs) AVIStreamRelease(vs);
    if (file) AVIFileRelease(file);
    timeEndPeriod(1);
    AVIFileExit();
}

/* ---- the filter graph the game gets: only the methods it calls ---- */

static volatile BOOL g_played;      /* the film is over and the game has not asked yet */
static HRESULT STDMETHODCALLTYPE query(void *self, REFIID iid, void **out);
static ULONG STDMETHODCALLTYPE ref(void *self) { return 1; }

static HRESULT STDMETHODCALLTYPE render_file(IGraphBuilder *self, LPCWSTR file, LPCWSTR list)
{
    lstrcpynW(g_path, file ? file : L"", MAX_PATH);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE run(IMediaControl *self) { play(); g_played = TRUE; return S_OK; }
static HRESULT STDMETHODCALLTYPE control(IMediaControl *self) { return S_OK; }
static HRESULT STDMETHODCALLTYPE get_state(IMediaControl *self, LONG ms, OAFilterState *s) { *s = State_Stopped; return S_OK; }
static HRESULT STDMETHODCALLTYPE get_event(IMediaEvent *self, long *code, LONG_PTR *a, LONG_PTR *b, long ms)
{
    g_played = FALSE;
    *code = EC_COMPLETE;
    *a = *b = 0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE put_owner(IVideoWindow *self, OAHWND w) { return S_OK; }
static HRESULT STDMETHODCALLTYPE put_long(IVideoWindow *self, long v) { return S_OK; }
static HRESULT STDMETHODCALLTYPE set_position(IVideoWindow *self, long x, long y, long w, long h) { return S_OK; }
static HRESULT STDMETHODCALLTYPE get_time(IMediaPosition *self, REFTIME *t) { *t = 0; return S_OK; }
static HRESULT STDMETHODCALLTYPE put_time(IMediaPosition *self, REFTIME t) { return S_OK; }

#define UNKNOWN (void *)query, (void *)ref, (void *)ref
static IGraphBuilderVtbl v_graph = { UNKNOWN, .RenderFile = render_file };
static IMediaControlVtbl v_control = { UNKNOWN, .Run = run, .Pause = control, .Stop = control, .GetState = get_state };
static IMediaEventVtbl v_event = { UNKNOWN, .GetEvent = get_event };
static IVideoWindowVtbl v_window = { UNKNOWN, .put_Owner = put_owner, .put_WindowStyle = put_long, .put_Visible = put_long,
                                     .SetWindowPosition = set_position };
static IMediaPositionVtbl v_position = { UNKNOWN, .get_Duration = get_time, .put_CurrentPosition = put_time };
static IGraphBuilder g_graph = { &v_graph };
static IMediaControl g_control = { &v_control };
static IMediaEvent g_event = { &v_event };
static IVideoWindow g_window = { &v_window };
static IMediaPosition g_position = { &v_position };

static HRESULT STDMETHODCALLTYPE query(void *self, REFIID iid, void **out)
{
    *out = IsEqualGUID(iid, &IID_IMediaControl) ? (void *)&g_control : IsEqualGUID(iid, &IID_IMediaEvent) ? (void *)&g_event
         : IsEqualGUID(iid, &IID_IVideoWindow) ? (void *)&g_window : IsEqualGUID(iid, &IID_IMediaPosition) ? (void *)&g_position
         : IsEqualGUID(iid, &IID_IGraphBuilder) || IsEqualGUID(iid, &IID_IUnknown) ? (void *)&g_graph : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}

static HRESULT WINAPI my_CoCreateInstance(REFCLSID clsid, IUnknown *outer, DWORD ctx, REFIID iid, void **out)
{
    if (IsEqualGUID(clsid, &CLSID_FilterGraph)) return query(NULL, iid, out);
    HRESULT hr = CoCreateInstance(clsid, outer, ctx, iid, out);
    log_debug("CoCreateInstance %s: %08lx", fmt_guid(clsid), hr);
    return hr;
}

/* The game waits a second and a half after Run, for a film that is already over here: a black pause less. */
static VOID WINAPI my_Sleep(DWORD ms) { Sleep(g_played ? 0 : ms); }

void film_init(void)
{
    HMODULE exe = GetModuleHandleA(NULL);
    hook_iat(exe, "ole32.dll", "CoCreateInstance", my_CoCreateInstance, NULL);
    hook_iat(exe, "KERNEL32.dll", "Sleep", my_Sleep, NULL);
}
