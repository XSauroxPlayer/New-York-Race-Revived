"""Lists a process's visible windows and saves what each shows (PrintWindow, full content) as a PNG.

usage: winshot.py PID OUT_FOLDER PREFIX   (needs Pillow)
"""
import ctypes
import ctypes.wintypes as wt
import sys
from pathlib import Path

from PIL import Image

u32, g32 = ctypes.WinDLL('user32'), ctypes.WinDLL('gdi32')
H = ctypes.c_void_p
for fn, args in ((u32.GetDC, [H]), (g32.CreateCompatibleDC, [H]), (g32.SelectObject, [H, H]),
                 (g32.CreateCompatibleBitmap, [H, ctypes.c_int, ctypes.c_int])):
    fn.restype, fn.argtypes = H, args
g32.GetBitmapBits.argtypes = [H, ctypes.c_long, H]
g32.DeleteObject.argtypes = g32.DeleteDC.argtypes = [H]
u32.ReleaseDC.argtypes = [H, H]
u32.PrintWindow.argtypes = [H, H, wt.UINT]
ENUM = ctypes.WINFUNCTYPE(wt.BOOL, H, H)
for fn, args in ((u32.EnumWindows, [ENUM, H]), (u32.EnumChildWindows, [H, ENUM, H]),
                 (u32.GetWindowThreadProcessId, [H, H]), (u32.GetClassNameW, [H, wt.LPWSTR, ctypes.c_int]),
                 (u32.GetWindowRect, [H, H]), (u32.IsWindowVisible, [H])):
    fn.argtypes = args
PW_RENDERFULLCONTENT = 2


def shot(h, w, ht, out):
    screen = u32.GetDC(None)
    dc, bmp = g32.CreateCompatibleDC(screen), g32.CreateCompatibleBitmap(screen, w, ht)
    g32.SelectObject(dc, bmp)
    u32.PrintWindow(h, dc, PW_RENDERFULLCONTENT)
    data = ctypes.create_string_buffer(w * ht * 4)
    g32.GetBitmapBits(bmp, len(data), data)
    Image.frombuffer('RGB', (w, ht), data, 'raw', 'BGRX', 0, 1).save(out)
    g32.DeleteDC(dc)
    g32.DeleteObject(bmp)
    u32.ReleaseDC(None, screen)


def main():
    pid, folder, prefix = int(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
    folder.mkdir(parents=True, exist_ok=True)
    count = 0

    def visit(h, _):
        nonlocal count
        owner, name, r = wt.DWORD(), ctypes.create_unicode_buffer(128), wt.RECT()
        u32.GetWindowThreadProcessId(h, ctypes.byref(owner))
        if owner.value == pid and u32.IsWindowVisible(h):
            u32.GetClassNameW(h, name, 128)
            u32.GetWindowRect(h, ctypes.byref(r))
            w, ht = r.right - r.left, r.bottom - r.top
            print(f'{count}: {h:08x} {name.value} {r.left},{r.top} {w}x{ht}')
            if w > 0 and ht > 0:
                shot(h, w, ht, folder / f'{prefix}_{count}.png')
            count += 1
        return True

    def top(h, _):
        visit(h, None)
        u32.EnumChildWindows(h, child, None)
        return True

    child, tops = ENUM(visit), ENUM(top)
    u32.EnumWindows(tops, None)


main()
