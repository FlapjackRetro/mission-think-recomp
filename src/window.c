#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <stdlib.h>
#include "native32.h"
#include "window.h"

enum { WIDTH = 640, HEIGHT = 480, SCALE_COMMAND = 0xD600, MAX_PRESET = 16 };
static HWND frame;
static HMENU sizes;
static int width = WIDTH;
static BOOL changing_menu;

/* The original drawing, layout and input paths all use this same 640x480 grid. */
static int physical(int v) { return MulDiv(v, width, WIDTH); }

static int logical(int v) {
    /* Floor, including outside the window during mouse capture. */
    return (int)(((LONGLONG)v * WIDTH - (v < 0 ? width - 1 : 0)) / width);
}

static int first_pixel(int v) {
    return (int)(((LONGLONG)v * width + (v > 0 ? WIDTH - 1 : 0)) / WIDTH);
}

static BOOL game_window(HWND hwnd) { return frame && (hwnd == frame || IsChild(frame, hwnd)); }

typedef struct {
    RECT bounds;
} child_layout;

static child_layout *layout(HWND hwnd) {
    return (child_layout *)GetPropA(hwnd, "MissionThink.LogicalBounds");
}

static RECT physical_bounds(DWORD style, DWORD ex, RECT box) {
    /* A child can have a one-pixel Windows border. Scale its client edges
     * in the parent, leaving Windows' nonclient pixels at their real size. */
    RECT border = {0};
    AdjustWindowRectEx(&border, style, FALSE, ex);
    RECT r = {physical(box.left - border.left) + border.left,
              physical(box.top - border.top) + border.top,
              physical(box.right - border.right) + border.right,
              physical(box.bottom - border.bottom) + border.bottom};
    return r;
}

static BOOL CALLBACK relayout(HWND hwnd, LPARAM unused) {
    (void)unused;
    child_layout *child = layout(hwnd);
    if (child) {
        RECT r = physical_bounds(GetWindowLongA(hwnd, GWL_STYLE), GetWindowLongA(hwnd, GWL_EXSTYLE),
                                 child->bounds);
        SetWindowPos(hwnd, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSENDCHANGING);
    }
    return TRUE;
}

static RECT frame_border(HWND hwnd) {
    RECT r = {0};
    AdjustWindowRectEx(&r, GetWindowLongA(hwnd, GWL_STYLE), GetMenu(hwnd) != NULL,
                       GetWindowLongA(hwnd, GWL_EXSTYLE));
    return r;
}

static RECT work_area(HWND hwnd) {
    MONITORINFO monitor = {sizeof monitor};
    GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &monitor);
    return monitor.rcWork;
}

static int fitting_scale(HWND hwnd) {
    RECT work = work_area(hwnd), b = frame_border(hwnd);
    int nx = (work.right - work.left - (b.right - b.left)) / WIDTH;
    int ny = (work.bottom - work.top - (b.bottom - b.top)) / HEIGHT;
    return max(1, min(MAX_PRESET, min(nx, ny)));
}

static void set_width(HWND hwnd, int requested, BOOL keep_on_screen) {
    RECT b = frame_border(hwnd), now;
    GetWindowRect(hwnd, &now);
    int w = requested + b.right - b.left;
    int h = requested * 3 / 4 + b.bottom - b.top;
    RECT work = work_area(hwnd);
    int x = now.left, y = now.top;
    if (keep_on_screen) {
        x = max(work.left, min(x, work.right - w));
        y = max(work.top, min(y, work.bottom - h));
    }
    SetWindowPos(hwnd, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static LRESULT CALLBACK frame_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id,
                                   DWORD_PTR data) {
    (void)id;
    (void)data;
    switch (msg) {
    case WM_NCLBUTTONDOWN:
        /* The retail system menu lacks Move. Start the native caption drag directly. */
        if (wp == HTCAPTION)
            return DefWindowProcA(hwnd, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, lp);
        break;
    case WM_WINDOWPOSCHANGING:
        return DefWindowProcA(hwnd, msg, wp, lp);
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_MOVE)
            return DefWindowProcA(hwnd, msg, wp, lp);
        break;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED && !changing_menu && LOWORD(lp) >= WIDTH) {
            width = LOWORD(lp);
            EnumChildWindows(hwnd, relayout, 0);
            RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
        }
        /* The desktop-sized retail frame used WM_SIZE to move the scene. */
        return 0;
    case WM_INITMENUPOPUP:
        if ((HMENU)wp == sizes) {
            for (int i = 1; i <= GetMenuItemCount(sizes); ++i) {
                CheckMenuItem(sizes, SCALE_COMMAND + i,
                              width == i * WIDTH ? MF_CHECKED : MF_UNCHECKED);
            }
            return 0;
        }
        break;
    case WM_COMMAND:
        if (!lp && LOWORD(wp) > SCALE_COMMAND && LOWORD(wp) <= SCALE_COMMAND + MAX_PRESET) {
            int scale = LOWORD(wp) - SCALE_COMMAND;
            if (sizes && GetMenuState(sizes, LOWORD(wp), MF_BYCOMMAND) != (UINT)-1)
                set_width(hwnd, WIDTH * scale, TRUE);
            return 0;
        }
        break;
    case WM_NCDESTROY:
        frame = NULL;
        sizes = NULL;
        break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static BOOL client_mouse(UINT msg) {
    return (msg >= WM_MOUSEMOVE && msg <= WM_MBUTTONDBLCLK) ||
           (msg >= WM_XBUTTONDOWN && msg <= WM_XBUTTONDBLCLK);
}

static LPARAM mouse_point(LPARAM lp, BOOL to_native) {
    int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    if (to_native)
        return MAKELPARAM(first_pixel(x), first_pixel(y));
    return MAKELPARAM(logical(x), logical(y));
}

static LRESULT CALLBACK child_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id,
                                   DWORD_PTR data) {
    (void)id;
    (void)data;
    if (client_mouse(msg))
        lp = mouse_point(lp, FALSE);
    if (msg == WM_SIZE && wp != SIZE_MINIMIZED)
        lp = MAKELPARAM(MulDiv(LOWORD(lp), WIDTH, width), MulDiv(HIWORD(lp), WIDTH, width));
    if (msg == WM_NCDESTROY)
        free(RemovePropA(hwnd, "MissionThink.LogicalBounds"));
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static int WINAPI game_metrics(int index) {
    if (index == SM_CXSCREEN)
        return WIDTH;
    /* At 481 the original layout avoids its small-screen crop and starts at row zero. */
    if (index == SM_CYSCREEN)
        return HEIGHT + 1;
    return GetSystemMetrics(index);
}

static HWND WINAPI game_create_window(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y,
                                      int w, int h, HWND parent, HMENU menu, HINSTANCE instance,
                                      LPVOID param) {
    const DWORD retail_frame = WS_POPUP | WS_CLIPCHILDREN | WS_SYSMENU | WS_MINIMIZEBOX;
    if (!parent && style == retail_frame) {
        style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
        RECT outer = {0, 0, WIDTH, HEIGHT}, work = work_area(NULL);
        AdjustWindowRectEx(&outer, style, menu != NULL, ex);
        w = outer.right - outer.left;
        h = outer.bottom - outer.top;
        x = work.left + max(0, (work.right - work.left - w) / 2);
        y = work.top + max(0, (work.bottom - work.top - h) / 2);
        frame = CreateWindowExA(ex, cls, "Mission: T.H.I.N.K.", style, x, y, w, h, NULL, menu,
                                instance, param);
        if (frame) {
            SetWindowSubclass(frame, frame_proc, 1, 0);
            HINSTANCE host = GetModuleHandleW(NULL);
            HICON large = LoadImageW(host, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                    GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
            HICON small = LoadImageW(host, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
            SendMessageW(frame, WM_SETICON, ICON_BIG, (LPARAM)large);
            SendMessageW(frame, WM_SETICON, ICON_SMALL, (LPARAM)small);
        }
        return frame;
    }
    if (!(style & WS_CHILD) || !game_window(parent))
        return CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, instance, param);

    RECT box = {x, y, x + w, y + h}, r = physical_bounds(style, ex, box);
    HWND hwnd = CreateWindowExA(ex, cls, title, style, r.left, r.top, r.right - r.left,
                                r.bottom - r.top, parent, menu, instance, param);
    if (hwnd) {
        child_layout *child = malloc(sizeof *child);
        if (child) {
            child->bounds = box;
            if (!SetPropA(hwnd, "MissionThink.LogicalBounds", child))
                free(child);
        }
        SetWindowSubclass(hwnd, child_proc, 1, 0);
    }
    return hwnd;
}

static BOOL WINAPI game_set_menu(HWND hwnd, HMENU menu) {
    if (hwnd != frame)
        return SetMenu(hwnd, menu);
    int keep_width = width;
    changing_menu = TRUE;
    BOOL ok = SetMenu(hwnd, menu);
    if (ok) {
        sizes = NULL;
        for (int i = 0; i < GetMenuItemCount(menu); ++i) {
            HMENU popup = GetSubMenu(menu, i);
            if (popup && GetMenuItemID(popup, 0) == SCALE_COMMAND + 1) {
                sizes = popup;
                break;
            }
        }
        if (menu && !sizes) {
            sizes = CreatePopupMenu();
            int count = max(4, fitting_scale(hwnd));
            for (int i = 1; i <= count; ++i) {
                char label[8];
                wsprintfA(label, "%dx", i);
                AppendMenuA(sizes, MF_STRING, SCALE_COMMAND + i, label);
            }
            AppendMenuA(menu, MF_POPUP, (UINT_PTR)sizes, "&Window");
        }
        DrawMenuBar(hwnd);
    }
    changing_menu = FALSE;
    if (ok)
        set_width(hwnd, keep_width, FALSE);
    return ok;
}

static RECT update_bounds(HWND hwnd, int x, int y, int w, int h, UINT flags) {
    child_layout *child = layout(hwnd);
    RECT r = {x, y, x + w, y + h};
    if (!child)
        return r;
    if (flags & SWP_NOSIZE) {
        w = child->bounds.right - child->bounds.left;
        h = child->bounds.bottom - child->bounds.top;
    }
    if (flags & SWP_NOMOVE) {
        x = child->bounds.left;
        y = child->bounds.top;
    }
    SetRect(&child->bounds, x, y, x + w, y + h);
    return physical_bounds(GetWindowLongA(hwnd, GWL_STYLE), GetWindowLongA(hwnd, GWL_EXSTYLE),
                           child->bounds);
}

static BOOL WINAPI game_move(HWND hwnd, int x, int y, int w, int h, BOOL paint) {
    RECT r = update_bounds(hwnd, x, y, w, h, 0);
    return MoveWindow(hwnd, r.left, r.top, r.right - r.left, r.bottom - r.top, paint);
}
static BOOL WINAPI game_position(HWND hwnd, HWND after, int x, int y, int w, int h, UINT flags) {
    RECT r = update_bounds(hwnd, x, y, w, h, flags);
    return SetWindowPos(hwnd, after, r.left, r.top, r.right - r.left, r.bottom - r.top, flags);
}
static HDWP WINAPI game_defer(HDWP batch, HWND hwnd, HWND after, int x, int y, int w, int h,
                              UINT flags) {
    RECT r = update_bounds(hwnd, x, y, w, h, flags);
    return DeferWindowPos(batch, hwnd, after, r.left, r.top, r.right - r.left, r.bottom - r.top,
                          flags);
}
static BOOL WINAPI game_client_rect(HWND hwnd, LPRECT r) {
    BOOL ok = GetClientRect(hwnd, r);
    if (ok && game_window(hwnd)) {
        r->right = MulDiv(r->right, WIDTH, width);
        r->bottom = MulDiv(r->bottom, WIDTH, width);
    }
    return ok;
}
static BOOL WINAPI game_screen_to_client(HWND hwnd, LPPOINT p) {
    BOOL ok = ScreenToClient(hwnd, p);
    if (ok && game_window(hwnd)) {
        p->x = logical(p->x);
        p->y = logical(p->y);
    }
    return ok;
}
static BOOL WINAPI game_client_to_screen(HWND hwnd, LPPOINT p) {
    if (game_window(hwnd)) {
        p->x = first_pixel(p->x);
        p->y = first_pixel(p->y);
    }
    return ClientToScreen(hwnd, p);
}
static int WINAPI game_map_points(HWND from, HWND to, LPPOINT points, UINT count) {
    if (game_window(from))
        for (UINT i = 0; i < count; ++i) {
            points[i].x = first_pixel(points[i].x);
            points[i].y = first_pixel(points[i].y);
        }
    int result = MapWindowPoints(from, to, points, count);
    if (game_window(to))
        for (UINT i = 0; i < count; ++i) {
            points[i].x = logical(points[i].x);
            points[i].y = logical(points[i].y);
        }
    return result;
}

/* Hit testing also reads the engine's saved MSG, before DispatchMessage.
 * Windows and its child procedure receive native coordinates at the boundary. */
static BOOL virtual_mouse(HWND hwnd, UINT msg) { return client_mouse(msg) && layout(hwnd) != NULL; }
static BOOL WINAPI game_peek(MSG *m, HWND hwnd, UINT lo, UINT hi, UINT flags) {
    BOOL ok = PeekMessageA(m, hwnd, lo, hi, flags);
    if (ok && virtual_mouse(m->hwnd, m->message))
        m->lParam = mouse_point(m->lParam, FALSE);
    return ok;
}
static BOOL WINAPI game_get_message(MSG *m, HWND hwnd, UINT lo, UINT hi) {
    BOOL ok = GetMessageA(m, hwnd, lo, hi);
    if (ok > 0 && virtual_mouse(m->hwnd, m->message))
        m->lParam = mouse_point(m->lParam, FALSE);
    return ok;
}
static LRESULT WINAPI game_dispatch(const MSG *m) {
    if (!virtual_mouse(m->hwnd, m->message))
        return DispatchMessageA(m);
    MSG real = *m;
    real.lParam = mouse_point(real.lParam, TRUE);
    return DispatchMessageA(&real);
}
static LRESULT WINAPI game_send(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (virtual_mouse(hwnd, msg))
        lp = mouse_point(lp, TRUE);
    return SendMessageA(hwnd, msg, wp, lp);
}
static BOOL WINAPI game_post(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (virtual_mouse(hwnd, msg))
        lp = mouse_point(lp, TRUE);
    return PostMessageA(hwnd, msg, wp, lp);
}

static BOOL scaled_dc(HDC dc) { return width != WIDTH && game_window(WindowFromDC(dc)); }
static BOOL WINAPI game_blit(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy,
                             DWORD rop) {
    if (!scaled_dc(dst))
        return BitBlt(dst, x, y, w, h, src, sx, sy, rop);
    SetStretchBltMode(dst, COLORONCOLOR);
    return StretchBlt(dst, physical(x), physical(y), physical(x + w) - physical(x),
                      physical(y + h) - physical(y), src, sx, sy, w, h, rop);
}
static int WINAPI game_dib(HDC dc, int x, int y, int w, int h, int sx, int sy, int sw, int sh,
                           const void *bits, const BITMAPINFO *info, UINT usage, DWORD rop) {
    if (scaled_dc(dc)) {
        SetStretchBltMode(dc, COLORONCOLOR);
        w = physical(x + w) - physical(x);
        h = physical(y + h) - physical(y);
        x = physical(x);
        y = physical(y);
    }
    return StretchDIBits(dc, x, y, w, h, sx, sy, sw, sh, bits, info, usage, rop);
}
static HRGN scaled_region(HRGN region) {
    DWORD size = GetRegionData(region, 0, NULL);
    RGNDATA *data = size ? malloc(size) : NULL;
    HRGN scaled = NULL;
    if (data && GetRegionData(region, size, data)) {
        XFORM transform = {(FLOAT)width / WIDTH, 0, 0, (FLOAT)width / WIDTH, 0, 0};
        scaled = ExtCreateRegion(&transform, size, data);
    }
    free(data);
    return scaled;
}
static int WINAPI game_clip(HDC dc, HRGN region) {
    if (!region || !scaled_dc(dc))
        return SelectClipRgn(dc, region);
    HRGN scaled = scaled_region(region);
    if (!scaled)
        return ERROR;
    int result = SelectClipRgn(dc, scaled);
    DeleteObject(scaled);
    return result;
}
static RECT scaled_rect(const RECT *r) {
    RECT scaled = {physical(r->left), physical(r->top), physical(r->right), physical(r->bottom)};
    return scaled;
}
static BOOL WINAPI game_invalidate(HWND hwnd, const RECT *r, BOOL erase) {
    if (!r || width == WIDTH || !game_window(hwnd))
        return InvalidateRect(hwnd, r, erase);
    RECT area = scaled_rect(r);
    return InvalidateRect(hwnd, &area, erase);
}
static BOOL WINAPI game_redraw(HWND hwnd, const RECT *r, HRGN region, UINT flags) {
    if (width == WIDTH || !game_window(hwnd))
        return RedrawWindow(hwnd, r, region, flags);
    RECT area;
    if (r)
        area = scaled_rect(r);
    HRGN scaled = region ? scaled_region(region) : NULL;
    BOOL ok = RedrawWindow(hwnd, r ? &area : NULL, scaled, flags);
    if (scaled)
        DeleteObject(scaled);
    return ok;
}

void mission_window_init(void) {
    native32_redirect("GetSystemMetrics", game_metrics);
    native32_redirect("CreateWindowExA", game_create_window);
    native32_redirect("SetMenu", game_set_menu);
    native32_redirect("MoveWindow", game_move);
    native32_redirect("SetWindowPos", game_position);
    native32_redirect("DeferWindowPos", game_defer);
    native32_redirect("GetClientRect", game_client_rect);
    native32_redirect("ScreenToClient", game_screen_to_client);
    native32_redirect("ClientToScreen", game_client_to_screen);
    native32_redirect("MapWindowPoints", game_map_points);
    native32_redirect("PeekMessageA", game_peek);
    native32_redirect("GetMessageA", game_get_message);
    native32_redirect("DispatchMessageA", game_dispatch);
    native32_redirect("SendMessageA", game_send);
    native32_redirect("PostMessageA", game_post);
    native32_redirect("BitBlt", game_blit);
    native32_redirect("StretchDIBits", game_dib);
    native32_redirect("SelectClipRgn", game_clip);
    native32_redirect("InvalidateRect", game_invalidate);
    native32_redirect("RedrawWindow", game_redraw);
}
