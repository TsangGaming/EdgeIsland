#include "island.h"
#define TR(en, zh) ui_text(island.language, en, zh)
#include "version.h"
/* Shapes use the system GDI+ renderer. Text uses ClearType and Windows font fallback. */
extern int WINAPI GdipCreateFromHDC(HDC, void **);
extern int WINAPI GdipDeleteGraphics(void *);
extern int WINAPI GdipGetDC(void *, HDC *);
extern int WINAPI GdipReleaseDC(void *, HDC);
extern int WINAPI GdipSetSmoothingMode(void *, int);
extern int WINAPI GdipCreateSolidFill(DWORD, void **);
extern int WINAPI GdipDeleteBrush(void *);
extern int WINAPI GdipFillEllipseI(void *, void *, int, int, int, int);
extern int WINAPI GdipFillRectangleI(void *, void *, int, int, int, int);
extern int WINAPI GdipCreatePath(int, void **);
extern int WINAPI GdipAddPathArcI(void *, int, int, int, int, float, float);
extern int WINAPI GdipClosePathFigure(void *);
extern int WINAPI GdipFillPath(void *, void *, void *);
extern int WINAPI GdipDeletePath(void *);
extern int WINAPI GdipCreatePen1(DWORD, float, int, void **);
extern int WINAPI GdipDeletePen(void *);
extern int WINAPI GdipDrawLineI(void *, void *, int, int, int, int);
extern int WINAPI GdipDrawArcI(void *, void *, int, int, int, int, float, float);
static HDC dc;
static void *g;
typedef struct {
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ previous;
    DWORD *bits;
    int w, h;
} Surface;
static Surface frame, layer, art_layer, panel_image, pill_image, compact_from, compact_to;
static int snapshots_ready, last_w, last_h, last_was_compact, compact_target_ready;
static CompactLayout last_compact, compact_target;
static RECT compact_from_body;
static struct {
    int px, weight, latin;
    HFONT handle;
} fonts[64];
static int nf;
enum { BG = 0x0d0e11, CARD = 0x1c1d22, SOFT = 0x282930, HOVER = 0x34353d, FG = 0xf5f4f7, MUTED = 0xaaa9b4,
       DIM = 0x83838e, VIOLET = 0xbfb0ff, MINT = 0xa2e5c3, WHITE = 0xffffff, DARK = 0x201b30,
       BLUE = 0xa7ccff, TOOL_BG = 0x1e2534
     };
static int px(int v)
{
    return MulDiv(v, island.dpi, 96);
}
static COLORREF rgb(int c)
{
    return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255);
}
static DWORD argb(int c)
{
    return 0xff000000u | (DWORD)c;
}
static void release_surface(Surface *s)
{
    if (s->dc) {
        SelectObject(s->dc, s->previous);
        DeleteObject(s->bitmap);
        DeleteDC(s->dc);
        ZeroMemory(s, sizeof *s);
    }
}
static int reserve(Surface *s, HDC target, int w, int h)
{
    BITMAPINFO info = {0};
    HBITMAP bitmap;
    HGDIOBJ previous;
    HDC mem;
    void *bits = NULL;
    if (s->dc && w <= s->w && h <= s->h) {
        return 1;
    }
    if (w < s->w) { w = s->w; }
    if (h < s->h) { h = s->h; }
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    mem = CreateCompatibleDC(target);
    bitmap = mem ? CreateDIBSection(mem, &info, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
    previous = bitmap ? SelectObject(mem, bitmap) : NULL;
    if (!previous || previous == HGDI_ERROR) {
        if (bitmap) { DeleteObject(bitmap); }
        if (mem) { DeleteDC(mem); }
        return 0;
    }
    release_surface(s);
    s->dc = mem;
    s->bitmap = bitmap;
    s->previous = previous;
    s->bits = bits;
    s->w = w;
    s->h = h;
    return 1;
}
static DWORD premultiply(DWORD color, unsigned alpha)
{
    unsigned r, g, b;
    if (alpha == 255) { return color | 0xff000000u; }
    if (!alpha) { return 0; }
    r = (((color >> 16) & 255) * alpha + 127) / 255;
    g = (((color >> 8) & 255) * alpha + 127) / 255;
    b = ((color & 255) * alpha + 127) / 255;
    return alpha << 24 | r << 16 | g << 8 | b;
}
void discard_transition(void)
{
    snapshots_ready = 0;
}
void invalidate_compact(void)
{
    compact_target_ready = 0;
}
static RECT pixels(Box box)
{
    RECT r = {px(box.x), px(box.y), px(box.x + box.w), px(box.y + box.h)};
    return r;
}
int capture_compact(void)
{
    RECT body = pixels(last_compact.body);
    int w = body.right - body.left, h = body.bottom - body.top;
    if (!last_was_compact || last_w != island.frame.w || last_h != island.frame.h ||
            !compact_frame(last_w, last_h) || w <= 0 || h <= 0 || !reserve(&compact_from, frame.dc, w, h)) {
        return 0;
    }
    compact_from_body = (RECT){0, 0, w, h};
    invalidate_compact();
    return BitBlt(compact_from.dc, 0, 0, w, h, frame.dc, body.left, body.top, SRCCOPY);
}
void forget_fonts(void)
{
    int i;
    for (i = 0; i < nf; i++) {
        DeleteObject(fonts[i].handle);
    }
    nf = 0;
    discard_transition();
    invalidate_compact();
    last_w = last_h = 0;
    last_was_compact = 0;
}
void draw_release(void)
{
    forget_fonts();
    release_surface(&frame);
    release_surface(&layer);
    release_surface(&art_layer);
    release_surface(&panel_image);
    release_surface(&pill_image);
    release_surface(&compact_from);
    release_surface(&compact_to);
}
static HFONT font(int size, int weight, int latin)
{
    int i, z = px(size);
    for (i = 0; i < nf; i++)if (fonts[i].px == z && fonts[i].weight == weight && fonts[i].latin == latin) {
            return fonts[i].handle;
        }
    if (nf >= COUNT(fonts)) {
        return (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    }
    fonts[nf].px = z;
    fonts[nf].weight = weight;
    fonts[nf].latin = latin;
    fonts[nf].handle = CreateFontW(-z, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, latin ? L"Segoe UI" : L"Microsoft YaHei UI");
    return fonts[nf++].handle;
}
static void txt(int x, int y, int w, int h, int size, int weight, int col, const wchar_t *s, int flags)
{
    RECT r = {px(x), px(y), px(x + w), px(y + h)};
    HGDIOBJ old;
    HDC text_dc = dc;
    if (!s || !*s || w <= 0) {
        return;
    }
    if (g && GdipGetDC(g, &text_dc)) { return; }
    SetBkMode(text_dc, TRANSPARENT);
    old = SelectObject(text_dc, font(size, weight, (flags & 16) != 0 || island.language == UI_ENGLISH));
    SetTextColor(text_dc, rgb(col));
    DrawTextW(text_dc, s, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | ((flags & 1) ? DT_CENTER :
              (flags & 2) ? DT_RIGHT : DT_LEFT));
    SelectObject(text_dc, old);
    if (g) { GdipReleaseDC(g, text_dc); }
}
static void shape(int x, int y, int w, int h, int r, int color)
{
    void *brush = NULL, *path = NULL;
    int a = px(x), b = px(y), c = px(x + w) - a, d = px(y + h) - b, diam = px(r * 2);
    if (w <= 0 || h <= 0 || !g || GdipCreateSolidFill(argb(color), &brush)) {
        return;
    }
    if (diam > c) {
        diam = c;
    }
    if (diam > d) {
        diam = d;
    }
    if (r == 0) {
        GdipFillRectangleI(g, brush, a, b, c, d);
    } else if (c == d && diam == c) {
        GdipFillEllipseI(g, brush, a, b, c, d);
    } else if (!GdipCreatePath(0, &path)) {
        GdipAddPathArcI(path, a, b, diam, diam, 180, 90);
        GdipAddPathArcI(path, a + c - diam, b, diam, diam, 270, 90);
        GdipAddPathArcI(path, a + c - diam, b + d - diam, diam, diam, 0, 90);
        GdipAddPathArcI(path, a, b + d - diam, diam, diam, 90, 90);
        GdipClosePathFigure(path);
        GdipFillPath(g, brush, path);
        GdipDeletePath(path);
    }
    GdipDeleteBrush(brush);
}
static void line(int x1, int y1, int x2, int y2, int col, float thick)
{
    void *pen = NULL;
    if (g && !GdipCreatePen1(argb(col), thick * island.dpi / 96.f, 2, &pen)) {
        GdipDrawLineI(g, pen, px(x1), px(y1), px(x2), px(y2));
        GdipDeletePen(pen);
    }
}
static void arc(int x, int y, int n, int col, float start, float sweep, float thick)
{
    void *p = NULL;
    if (g && !GdipCreatePen1(argb(col), thick * island.dpi / 96.f, 2, &p)) {
        GdipDrawArcI(g, p, px(x), px(y), px(n), px(n), start, sweep);
        GdipDeletePen(p);
    }
}
static void point(int x, int y, int size, int color)
{
    shape(x, y, size, size, size, color);
}
static void paint_bars(HDC dst, int x, int y, int color, int active)
{
    int i;
    unsigned long long time = active && island.effects ? GetTickCount64() : 0;
    HBRUSH brush = (HBRUSH)GetStockObject(DC_BRUSH);
    SetDCBrushColor(dst, rgb(color));
    for (i = 0; i < 5; i++) {
        int h = active ? wave_height(time, i) : (i % 2 ? 7 : 4);
        int left = x + i * 5, top = y - h / 2;
        RECT r = {px(left), px(top), px(left + 3), px(top + h)};
        FillRect(dst, &r, brush);
    }
}
static void waves(int x, int y, int color, int active)
{
    HDC dst = dc;
    if (!g || !GdipGetDC(g, &dst)) {
        paint_bars(dst, x, y, color, active);
        if (g) { GdipReleaseDC(g, dst); }
    }
}
static void note(int x, int y, int c)
{
    line(x + 4, y + 4, x + 15, y + 1, c, 2);
    line(x + 4, y + 4, x + 4, y + 15, c, 2);
    line(x + 15, y + 1, x + 15, y + 12, c, 2);
    shape(x - 2, y + 13, 7, 5, 3, c);
    shape(x + 9, y + 10, 7, 5, 3, c);
}
static void clock_icon(int x, int y, int color)
{
    arc(x, y, 15, color, 0, 360, 1.6f);
    line(x + 7, y + 3, x + 7, y + 8, color, 1.6f);
    line(x + 7, y + 8, x + 11, y + 10, color, 1.6f);
}
static void bell_icon(int x, int y, int color)
{
    arc(x + 3, y + 2, 12, color, 180, 180, 1.7f);
    line(x + 3, y + 8, x + 3, y + 12, color, 1.7f);
    line(x + 15, y + 8, x + 15, y + 12, color, 1.7f);
    line(x + 3, y + 12, x + 1, y + 15, color, 1.7f);
    line(x + 15, y + 12, x + 17, y + 15, color, 1.7f);
    line(x + 1, y + 15, x + 17, y + 15, color, 1.7f);
    point(x + 7, y + 17, 4, color);
}
static void tool_icon(int tool, int x, int y)
{
    int color = tool == TOOL_TIMER ? VIOLET : tool == TOOL_ALARM ? MINT : BLUE;
    if (tool == TOOL_TIMER) {
        line(x + 2, y + 1, x + 17, y + 1, color, 1.7f);
        line(x + 2, y + 18, x + 17, y + 18, color, 1.7f);
        line(x + 4, y + 2, x + 4, y + 5, color, 1.5f);
        line(x + 15, y + 2, x + 15, y + 5, color, 1.5f);
        line(x + 4, y + 5, x + 15, y + 15, color, 1.5f);
        line(x + 15, y + 5, x + 4, y + 15, color, 1.5f);
        line(x + 4, y + 15, x + 4, y + 18, color, 1.5f);
        line(x + 15, y + 15, x + 15, y + 18, color, 1.5f);
    } else {
        clock_icon(x + 2, y + 4, color);
        if (tool == TOOL_STOPWATCH) {
            line(x + 6, y, x + 13, y, color, 1.7f);
            line(x + 9, y, x + 9, y + 4, color, 1.7f);
        } else {
            line(x, y + 5, x + 5, y + 1, color, 1.7f);
            line(x + 14, y + 1, x + 19, y + 5, color, 1.7f);
            line(x + 4, y + 17, x + 2, y + 20, color, 1.7f);
            line(x + 14, y + 17, x + 17, y + 20, color, 1.7f);
        }
    }
}
static int add(int id, int x, int y, int w, int h)
{
    Hit *p;
    if (island.hit_count >= COUNT(island.hits)) {
        return 0;
    }
    p = &island.hits[island.hit_count++];
    p->id = id;
    p->x = x;
    p->y = y;
    p->w = w;
    p->h = h;
    p->vertical = 0;
    return island.hover == id || island.keyboard == id;
}
int hit_test(int x, int y)
{
    int i;
    for (i = island.hit_count - 1; i >= 0; i--) {
        Hit p = island.hits[i];
        if (x >= p.x && x < p.x + p.w && y >= p.y && y < p.y + p.h) {
            return p.id;
        }
    }
    return A_NONE;
}
static void pill(int id, int x, int y, int w, int h, const wchar_t *label, int active, int enabled)
{
    int hi = enabled ? add(id, x, y, w, h) : 0;
    shape(x, y, w, h, h / 2, active ? VIOLET : hi ? HOVER : SOFT);
    txt(x + 2, y, w - 4, h, 13, 600, active ? DARK : enabled ? FG : DIM, label, 1);
}
static void percent(wchar_t *out, int n, int value)
{
    if (value < 0) {
        copy_text(out, n, L"—");
    } else {
        _snwprintf(out, n - 1, L"%d%%", value);
    }
    out[n - 1] = 0;
}
static void clock_text(wchar_t *out, int cap)
{
    SYSTEMTIME tm;
    GetLocalTime(&tm);
    number2(out, cap, tm.wHour, tm.wMinute);
}
static void date_text(wchar_t *out, int n)
{
    SYSTEMTIME t;
    static const wchar_t *zh_day[] = {L"日", L"一", L"二", L"三", L"四", L"五", L"六"};
    static const wchar_t *en_day[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
    static const wchar_t *month[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                    L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    GetLocalTime(&t);
    if (island.language == UI_SIMPLIFIED_CHINESE) {
        _snwprintf(out, n - 1, L"%u月%u日  星期%ls", t.wMonth, t.wDay, zh_day[t.wDayOfWeek]);
    } else {
        _snwprintf(out, n - 1, L"%ls, %ls %u", en_day[t.wDayOfWeek], month[t.wMonth - 1], t.wDay);
    }
    out[n - 1] = 0;
}
static void countdown(const Timer *timer, wchar_t *out, int n)
{
    int s = timer_left(timer, island.now);
    number2(out, n, s / 60, s % 60);
}
static void notice_button(int x, int y)
{
    int hi = add(A_NOTICES, x, y, CAPSULE_BUBBLE, CAPSULE_BUBBLE);
    int color = hi || (island.expanded && island.page == NOTIFICATIONS) ? HOVER : TOOL_BG;
    wchar_t count[5];
    shape(x, y, CAPSULE_BUBBLE, CAPSULE_BUBBLE, CAPSULE_BUBBLE / 2, color);
    bell_icon(x + 6, y + 6, BLUE);
    if (island.notices.unread > 9) { copy_text(count, COUNT(count), L"9+"); }
    else { _snwprintf(count, COUNT(count), L"%d", island.notices.unread); }
    point(x + 19, y + 2, 12, MINT);
    txt(x + 19, y + 2, 12, 11, 8, 700, DARK, count, 17);
}
static void header(void)
{
    const wchar_t *names[] = {
        TR(L"Home", L"概览"), TR(L"Media", L"媒体"), TR(L"Focus", L"专注"),
        TR(L"Stats", L"性能"), TR(L"Settings", L"设置")
    };
    int i;
    shape(16, 14, 290, 31, 16, CARD);
    for (i = 0; i < 5; i++) {
        int x = 18 + i * 57, sel = island.page == i, hi = add(A_HOME + i, x, 16, 56, 27);
        if (sel || hi) {
            shape(x, 16, 56, 27, 14, sel ? FG : HOVER);
        }
        txt(x, 16, 56, 27, 13, 600, sel ? BG : MUTED, names[i], 1);
    }
    if (island.notices.unread) { notice_button(307, 12); }
    if (add(A_COLLAPSE, 346, 11, 32, 34)) {
        shape(346, 12, 32, 32, 16, SOFT);
    }
    line(354, 30, 361, 24, MUTED, 1.7f);
    line(361, 24, 368, 30, MUTED, 1.7f);
}
static void cover(int x, int y, int size, int round)
{
    if (island.media.cover) {
        HDC image_dc = dc;
        HDC mem;
        if (g && GdipGetDC(g, &image_dc)) { return; }
        mem = CreateCompatibleDC(image_dc);
        if (mem) {
            HGDIOBJ prev = SelectObject(mem, island.media.cover);
            if (prev && prev != HGDI_ERROR) {
                RECT r = pixels((Box){x, y, size, size});
                int w = r.right - r.left, h = r.bottom - r.top;
                if (round && reserve(&art_layer, image_dc, w, h)) {
                    int row, col, radius = (w < h ? w : h) / 2;
                    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
                    SetStretchBltMode(art_layer.dc, HALFTONE);
                    SetBrushOrgEx(art_layer.dc, 0, 0, NULL);
                    if (StretchBlt(art_layer.dc, 0, 0, w, h, mem, 0, 0, 128, 128, SRCCOPY)) {
                        GdiFlush();
                        for (row = 0; row < h; ++row) {
                            DWORD *dst = art_layer.bits + row * art_layer.w;
                            for (col = 0; col < w; ++col) {
                                dst[col] = premultiply(dst[col], rounded_coverage(w, h, radius, col, row));
                            }
                        }
                        AlphaBlend(image_dc, r.left, r.top, w, h, art_layer.dc, 0, 0, w, h, blend);
                    }
                } else if (!round) {
                    SetStretchBltMode(image_dc, HALFTONE);
                    SetBrushOrgEx(image_dc, 0, 0, NULL);
                    StretchBlt(image_dc, r.left, r.top, w, h, mem, 0, 0, 128, 128, SRCCOPY);
                }
                SelectObject(mem, prev);
            }
            DeleteDC(mem);
        }
        if (g) { GdipReleaseDC(g, image_dc); }
    } else {
        shape(x, y, size, size, 11, 0x343043);
        note(x + size / 2 - 7, y + size / 2 - 9, VIOLET);
    }
}
static void volume_slider(int id, int x, int y, int width, AudioLevel level)
{
    int value = island.slider_action == id ? island.slider_value : level.muted ? 0 : level.percent;
    int filled = width * value / 100, hi = 0;
    wchar_t text[10];
    if (level.available) { hi = add(id, x, y - 12, width + 1, 24); }
    shape(x, y - 2, width, 4, 2, SOFT);
    if (level.available) {
        if (filled) { shape(x, y - 2, filled, 4, 2, VIOLET); }
        point(x + filled - 4, y - 4, 8, hi || island.slider_action == id ? WHITE : VIOLET);
    }
    percent(text, COUNT(text), level.available ? value : -1);
    txt(x + width + 6, y - 10, 36, 20, 12, 600, FG, text, 18);
}
static void vertical_volume(Box body)
{
    AudioLevel level = island.volume;
    int x = body.x + body.w / 2, top = body.y + 28, bottom = body.y + body.h - 25;
    int value = island.slider_action == A_VOLUME_TRACK ? island.slider_value : level.muted ? 0 : level.percent;
    int filled = (bottom - top) * value / 100, hi = 0;
    wchar_t text[10];
    txt(body.x, body.y + 6, body.w, 17, 11, 600, MUTED, level.muted ? TR(L"Muted", L"静音") : TR(L"Volume", L"音量"), 1);
    if (level.available && island.hit_count < COUNT(island.hits)) {
        hi = add(A_VOLUME_TRACK, x - 12, top, 24, bottom - top + 1);
        island.hits[island.hit_count - 1].vertical = 1;
    }
    shape(x - 2, top, 4, bottom - top, 2, SOFT);
    if (level.available) {
        if (filled) { shape(x - 2, bottom - filled, 4, filled, 2, VIOLET); }
        point(x - 4, bottom - filled - 4, 8, hi || island.slider_action == A_VOLUME_TRACK ? WHITE : VIOLET);
    }
    percent(text, COUNT(text), level.available ? value : -1);
    txt(body.x, bottom + 6, body.w, 15, 12, 600, FG, text, 17);
}
static void media_names(int x, int y, int w)
{
    Media *m = &island.media;
    txt(x, y, w, 24, 16, 650, FG,
        m->available ? (*m->title ? m->title : TR(L"Current media", L"当前媒体")) : TR(L"No media playing", L"尚无媒体播放"), 0);
    txt(x, y + 24, w, 20, 12, 400, MUTED,
        m->available ? (*m->artist ? m->artist : (m->playing ? TR(L"Playing", L"正在播放") : TR(L"Paused", L"已暂停"))) :
        (m->service_ok ? TR(L"Start playing in a browser or player", L"在浏览器或播放器开始播放") :
         TR(L"Waiting for Windows media", L"等待 Windows 媒体服务")), 0);
}
static int can_toggle(void)
{
    Media *m = &island.media;
    return m->available&&(m->can_toggle || (m->playing ? m->can_pause : m->can_play));
}
static void glyph_play(int x, int y, int color, int pause)
{
    if (pause) {
        shape(x - 6, y - 8, 4, 16, 1, color);
        shape(x + 2, y - 8, 4, 16, 1, color);
    } else {
        int i;
        for (i = 0; i < 10; i++) {
            line(x - 4 + i, y - 7 + i * 7 / 10, x - 4 + i, y + 7 - i * 7 / 10, color, 1.6f);
        }
    }
}
static void control(int id, int x, int y, int size, int enabled)
{
    int hi = enabled ? add(id, x, y, size, size) : 0, cx = x + size / 2, cy = y + size / 2, primary = id == A_PLAY;
    int col = primary ? (enabled ? BG : DIM) : (enabled ? FG : 0x56565e);
    shape(x, y, size, size, size / 2, primary ? (enabled ? (hi ? VIOLET : FG) : SOFT) : (hi ? HOVER : CARD));
    if (primary) {
        glyph_play(cx, cy, col, island.media.playing);
    } else {
        int dir = id == A_NEXT ? 1 : -1;
        int i;
        for (i = 0; i < 8; i++) {
            line(cx + dir*(i - 5), cy - 6 + i * 6 / 8, cx + dir*(i - 5), cy + 6 - i * 6 / 8, col, 1.5f);
        }
        line(cx + dir * 5, cy - 6, cx + dir * 5, cy + 6, col, 1.8f);
    }
}
static void timeline(int x, int y, int w)
{
    Media *m = &island.media;
    long long pos = m->position;
    int secs, total, ratio;
    wchar_t a[24], b[24];
    if (m->available && m->end > m->begin) {
        if (m->playing && island.now > m->observed && m->observed > 0) {
            pos += (long long)((long long)(island.now - m->observed) * m->rate * 10000.0);
        }
        if (pos < m->begin) {
            pos = m->begin;
        }
        if (pos > m->end) {
            pos = m->end;
        }
        secs = (int)((pos - m->begin) / 10000000);
        total = (int)((m->end - m->begin) / 10000000);
        ratio = (int)((double)(pos - m->begin) * w / (m->end - m->begin));
        number2(a, COUNT(a), secs / 60, secs % 60);
        number2(b, COUNT(b), total / 60, total % 60);
        if (m->can_seek && m->max_seek > m->min_seek) {
            add(A_SEEK, x, y - 5, w, 18);
        }
    } else {
        copy_text(a, COUNT(a), L"—");
        copy_text(b, COUNT(b), L"—");
        ratio = 0;
    }
    shape(x, y, w, 4, 2, SOFT);
    if (ratio) {
        shape(x, y, ratio, 4, 2, VIOLET);
    }
    txt(x, y + 6, 84, 18, 11, 500, DIM, a, 16);
    txt(x + w - 84, y + 6, 84, 18, 11, 500, DIM, b, 18);
}
static void home(void)
{
    wchar_t t[100], s[48];
    int cpu = island.cpu;
    const wchar_t *app_name = island.foreground;
    if (island.foreground_explorer) {
        app_name = TR(L"File Explorer", L"文件资源管理器");
    } else if (!*app_name) {
        app_name = island.fg_start ? TR(L"Active app", L"前台应用") : TR(L"Desktop", L"桌面");
    }
    clock_text(t, COUNT(t));
    txt(19, 52, 176, 55, 43, 650, FG, t, 16);
    date_text(t, COUNT(t));
    txt(22, 105, 177, 18, 13, 400, MUTED, t, 0);
    arc(213, 63, 43, SOFT, 0, 360, 4);
    if (cpu > 0) {
        arc(213, 63, 43, MINT, -90, 3.6f * cpu, 4);
    }
    point(231, 81, 7, MINT);
    percent(s, COUNT(s), cpu);
    _snwprintf(t, COUNT(t) - 1, L"CPU  %ls", s);
    txt(270, 59, 104, 27, 19, 650, FG, t, 16);
    percent(s, COUNT(s), island.ram);
    _snwprintf(t, COUNT(t) - 1, L"RAM  %ls", s);
    txt(271, 87, 103, 19, 13, 500, MUTED, t, 16);
    percent(s, COUNT(s), island.disk);
    _snwprintf(t, COUNT(t) - 1, TR(L"Disk  %ls", L"磁盘  %ls"), s);
    txt(271, 106, 103, 19, 13, 500, MUTED, t, 0);
    if (island.battery >= 0) {
        _snwprintf(t, COUNT(t) - 1, L"%ls %d%%", island.ac == 1 ? TR(L"Plugged in", L"已接电源") :
                   TR(L"Battery", L"电池"), island.battery);
    } else {
        copy_text(t, COUNT(t), island.ac == 1 ? TR(L"Plugged in", L"已接电源") : TR(L"Power unavailable", L"电源信息不可用"));
    }
    txt(22, 121, 175, 16, 11, 500, island.ac == 1 ? MINT : MUTED, t, 0);
    shape(17, 139, 362, 52, 14, CARD);
    shape(29, 150, 30, 30, 8, 0x30343c);
    line(36, 157, 50, 157, MINT, 1.8f);
    line(36, 157, 36, 168, MINT, 1.8f);
    line(36, 168, 50, 168, MINT, 1.8f);
    line(50, 157, 50, 168, MINT, 1.8f);
    line(40, 172, 46, 172, MINT, 1.5f);
    txt(69, 143, 199, 22, 14, 600, FG, app_name, 0);
    txt(69, 165, 208, 17, 11, 400, MUTED, TR(L"Foreground app", L"当前前台应用"), 0);
    {
        int fg = island.fg_start && island.now >= island.fg_start ? (int)((island.now - island.fg_start) / 1000) : 0;
        _snwprintf(t, COUNT(t) - 1, L"%02d:%02d:%02d", fg / 3600, (fg / 60) % 60, fg % 60);
    }
    txt(269, 150, 96, 30, 16, 600, FG, t, 18);
    cover(21, 201, 45, 0);
    media_names(78, 201, island.media.available ? 259 : 294);
    if (island.media.available) {
        waves(348, 221, VIOLET, island.media.playing);
    }
    timeline(23, 256, 350);
    control(A_PREVIOUS, 121, 282, 35, island.media.can_prev);
    control(A_PLAY, 177, 276, 43, can_toggle());
    control(A_NEXT, 241, 282, 35, island.media.can_next);
}
static void music(void)
{
    Media *m = &island.media;
    AudioLevel level = m->mixer.available ? m->mixer : island.volume;
    wchar_t clock[8];
    cover(22, 62, 78, 0);
    txt(121, 63, 137, 22, 12, 600, VIOLET,
        m->playing ? TR(L"Now playing", L"正在播放") : m->paused ? TR(L"Paused", L"已暂停") :
        m->available ? TR(L"Media connected", L"媒体已连接") : TR(L"System media", L"系统媒体"), 0);
    if (m->available) {
        if (island.music_clock) {
            clock_text(clock, COUNT(clock));
            txt(264, 61, 68, 26, 15, 600, MUTED, clock, 18);
        }
        waves(348, 74, VIOLET, m->playing);
    }
    media_names(121, 88, 244);
    timeline(24, 151, 348);
    control(A_PREVIOUS, 105, 183, 42, m->can_prev);
    control(A_PLAY, 171, 177, 54, can_toggle());
    control(A_NEXT, 249, 183, 42, m->can_next);
    shape(17, 254, 362, 65, 14, CARD);
    txt(28, 272, 103, 26, 12, 500, MUTED, m->mixer.available ?
        TR(L"App volume", L"应用音量") : TR(L"System volume", L"系统音量"), 0);
    pill(A_MEDIA_MUTE, 129, 271, 62, 28, level.muted ? TR(L"Unmute", L"取消静音") :
         TR(L"Mute", L"静音"), level.muted, level.available);
    volume_slider(A_MEDIA_VOLUME, 205, 285, 130, level);
}
static void clock_fields(int value, int alarm, const wchar_t *status, int color)
{
    const ClockEntry *entry = &island.clock_entry;
    int field;
    wchar_t digits[8];
    for (field = 0; field < 2; ++field) {
        int x = field == 0 ? 67 : 213;
        int current = entry->active && entry->field == field;
        int hot = add(A_CLOCK_FIRST + field, x, 93, 116, 69);
        int part = entry->active ? entry->part[field] : field == 0 ? value / 60 : value % 60;
        int width = entry->active ? entry->digits[field] : 2;
        if (entry->active || hot) {
            shape(x, 93, 116, 69, 12, current ? (entry->replace ? VIOLET : HOVER) : hot ? HOVER : CARD);
        }
        if (width) { _snwprintf(digits, COUNT(digits), L"%0*d", width, part); }
        else { copy_text(digits, COUNT(digits), L"—"); }
        txt(x, 93, 116, 69, part >= 100 || width >= 3 ? 52 : 61, 600,
            current && entry->replace ? DARK : FG, digits, 17);
    }
    txt(183, 93, 30, 69, 53, 600, entry->active ? VIOLET : FG, L":", 17);
    if (entry->active) {
        const wchar_t *hint = alarm ? TR(L"Hours : minutes", L"小时：分钟") :
            TR(L"Minutes : seconds", L"分钟：秒");
        if (entry->invalid) {
            hint = alarm ? TR(L"Use 00:00–23:59", L"请输入 00:00–23:59") :
                TR(L"Use 00:01–180:00", L"请输入 00:01–180:00");
        }
        txt(24, 165, 178, 26, 12, 500, entry->invalid ? 0xff9eae : MUTED, hint, 0);
        pill(A_CLOCK_CANCEL, 205, 165, 78, 26, TR(L"Cancel", L"取消"), 0, 1);
        pill(A_CLOCK_SAVE, 290, 165, 81, 26, alarm ? TR(L"Set alarm", L"设定闹钟") : TR(L"Save", L"保存"), 1, 1);
    } else {
        txt(24, 165, 207, 26, 13, 500, color, status, 0);
        txt(234, 165, 137, 26, 12, 500, MUTED, TR(L"Click time to edit", L"点击数字修改"), 2);
    }
}
static void focus_session(void)
{
    Timer *timer = &island.focus_timer;
    int left = timer_left(timer, island.now), active = timer_active(timer);
    int progress = timer->duration ? (timer->duration - left) * 346 / timer->duration : 0;
    wchar_t text[20];
    clock_fields(left, 0,
        timer->state == RUNNING ? TR(L"Focus in progress", L"正在专注") :
        timer->state == PAUSED ? TR(L"Focus paused", L"专注已暂停") :
        timer->state == FINISHED ? TR(L"Focus complete", L"专注完成") :
        TR(L"Ready to focus", L"准备就绪"), active ? VIOLET : MUTED);
    if (active || timer->state == FINISHED) {
        shape(25, 208, 346, 6, 3, SOFT);
        if (progress > 0) { shape(25, 208, progress, 6, 3, VIOLET); }
        pill(A_FOCUS_ADD, 264, 222, 107, 24, TR(L"+5 min", L"+5 分钟"), 0,
             active && left > 0 && timer->duration < TIMER_MAX_SECONDS);
    } else {
        int i, minutes[] = {5, 15, 25, 50};
        for (i = 0; i < COUNT(minutes); ++i) {
            _snwprintf(text, COUNT(text) - 1, TR(L"%d min", L"%d 分钟"), minutes[i]);
            pill(A_5 + i, 24 + i * 90, 201, 78, 34, text, timer->duration == 60 * minutes[i], 1);
        }
    }
    pill(A_TIMER, 43, 259, 201, 45, timer->state == RUNNING ? TR(L"Pause", L"暂停") :
         timer->state == PAUSED ? TR(L"Resume", L"继续") : TR(L"Start focus", L"开始专注"), 1, 1);
    pill(A_RESET, 253, 259, 99, 45, active ? TR(L"End focus", L"结束专注") :
         TR(L"Reset", L"重置"), 0, timer->state != READY);
}
static void focus(void)
{
    wchar_t t[40];
    int i, mins[] = {5, 15, 25, 50}, state = island.timer.state;
    int tool = island.clock_tool;
    pill(A_TOOL_TIMER, 21, 55, 82, 29, TR(L"Timer", L"倒计时"), tool == TOOL_TIMER, 1);
    pill(A_TOOL_FOCUS, 110, 55, 77, 29, TR(L"Focus", L"专注"), tool == TOOL_FOCUS, 1);
    pill(A_TOOL_ALARM, 192, 55, 81, 29, TR(L"Alarm", L"闹钟"), tool == TOOL_ALARM, 1);
    pill(A_TOOL_STOPWATCH, 279, 55, 95, 29, TR(L"Stopwatch", L"秒表"), tool == TOOL_STOPWATCH, 1);
    if (tool == TOOL_FOCUS) {
        focus_session();
        return;
    }
    if (tool == TOOL_ALARM) {
        clock_fields(island.alarm_minute, 1, !island.alarm_due ? TR(L"Alarm off", L"闹钟已关闭") :
            island.alarm_daily ? TR(L"Repeats every day", L"每天重复") : TR(L"One-time alarm on", L"单次闹钟已开启"),
            island.alarm_due ? MINT : MUTED);
        pill(A_ALARM_DAILY, 43, 259, 201, 45, TR(L"Repeat every day", L"每天重复"), island.alarm_daily, 1);
        pill(A_ALARM_TOGGLE, 253, 259, 99, 45, island.alarm_due ? TR(L"Turn off", L"关闭") : TR(L"Turn on", L"开启"), 0, 1);
        return;
    }
    if (tool == TOOL_STOPWATCH) {
        unsigned long long ms = stopwatch_elapsed(&island.stopwatch, GetTickCount64());
        if (ms >= 3600000) {
            _snwprintf(t, COUNT(t) - 1, L"%u:%02u:%02u.%u", (unsigned)(ms / 3600000),
                       (unsigned)(ms / 60000 % 60), (unsigned)(ms / 1000 % 60), (unsigned)(ms / 100 % 10));
        } else {
            _snwprintf(t, COUNT(t) - 1, L"%02u:%02u.%u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60),
                       (unsigned)(ms / 100 % 10));
        }
        txt(19, 101, 356, 70, 54, 600, FG, t, 17);
        txt(20, 179, 356, 27, 14, 500, BLUE, island.stopwatch.running ? TR(L"Running", L"正在计时") :
            ms ? TR(L"Paused", L"已暂停") : TR(L"Ready", L"准备就绪"), 1);
        pill(A_WATCH_TOGGLE, 43, 259, 201, 45, island.stopwatch.running ? TR(L"Pause", L"暂停") :
             ms ? TR(L"Resume", L"继续") : TR(L"Start", L"开始"), 1, 1);
        pill(A_WATCH_RESET, 253, 259, 99, 45, TR(L"Reset", L"重置"), 0, island.stopwatch.running || ms);
        return;
    }
    clock_fields(timer_left(&island.timer, island.now), 0,
        state == RUNNING ? TR(L"Counting down", L"倒计时进行中") : state == PAUSED ? TR(L"Paused", L"已暂停") :
        state == FINISHED ? TR(L"Time for a break", L"时间到，休息一下") : TR(L"Ready", L"准备就绪"), MUTED);
    for (i = 0; i < 4; i++) {
        _snwprintf(t, COUNT(t) - 1, TR(L"%d min", L"%d 分钟"), mins[i]);
        pill(A_5 + i, 24 + i * 90, 201, 78, 34, t, island.timer.duration == 60 * mins[i], state != RUNNING&&state != PAUSED);
    }
    pill(A_TIMER, 43, 259, 201, 45, state == RUNNING ? TR(L"Pause", L"暂停") :
         state == PAUSED ? TR(L"Resume", L"继续") : state == FINISHED ? TR(L"Start again", L"再来一次") :
         TR(L"Start timer", L"开始计时"), 1, 1);
    pill(A_RESET, 253, 259, 99, 45, TR(L"Reset", L"重置"), 0, state != READY);
}
static void perf(void)
{
    wchar_t t[90], v[20];
    int i, n = island.graph_count;
    txt(23, 55, 181, 26, 16, 600, FG, TR(L"Processor", L"处理器"), 0);
    percent(v, COUNT(v), island.cpu);
    txt(242, 53, 131, 29, 22, 650, MINT, v, 18);
    shape(20, 91, 356, 74, 13, CARD);
    for (i = 0; i < 3; i++) {
        line(33, 108 + i * 20, 362, 108 + i * 20, 0x313237, 1);
    }
    for (i = 1; i < n; i++) {
        line(361 - (n - i) * 7, 152 - island.graph[i - 1] * 50 / 100, 361 - (n - i - 1) * 7,
             152 - island.graph[i] * 50 / 100, MINT, 2);
    }
    if (n) {
        point(358, 149 - island.graph[n - 1] * 50 / 100, 6, MINT);
    }
    txt(23, 173, 123, 27, 15, 600, FG, TR(L"Memory", L"内存"), 0);
    percent(v, COUNT(v), island.ram);
    if (island.ram_total) {
        _snwprintf(t, COUNT(t) - 1, L"%.1f / %.1f GB    %ls", (long long)island.ram_used / 1073741824.0,
                   (long long)island.ram_total / 1073741824.0, v);
    } else {
        copy_text(t, COUNT(t), L"—");
    }
    txt(129, 173, 244, 27, 14, 600, MUTED, t, 18);
    shape(24, 207, 348, 5, 3, SOFT);
    if (island.ram > 0) {
        shape(24, 207, 348 * island.ram / 100, 5, 3, VIOLET);
    }
    txt(23, 224, 229, 26, 15, 600, FG, TR(L"Disk activity", L"磁盘活动"), 0);
    percent(v, COUNT(v), island.disk);
    txt(244, 224, 129, 26, 15, 650, BLUE, v, 18);
    shape(24, 253, 348, 5, 3, SOFT);
    if (island.disk > 0) { shape(24, 253, 348 * island.disk / 100, 5, 3, BLUE); }
    txt(23, 270, 97, 27, 15, 600, FG, TR(L"Power", L"电源"), 0);
    if (island.battery >= 0) {
        _snwprintf(t, COUNT(t) - 1, L"%ls  ·  %d%%", island.ac == 1 ? TR(L"Plugged in", L"已接电源") :
                   TR(L"On battery", L"使用电池"), island.battery);
    } else {
        copy_text(t, COUNT(t), island.ac == 1 ? TR(L"Plugged in", L"已接电源") : TR(L"No battery reading", L"暂无电池读数"));
    }
    txt(123, 270, 250, 27, 14, 500, island.ac == 1 ? MINT : MUTED, t, 2);
    txt(24, 302, 348, 19, 11, 400, DIM,
        island.eco ? TR(L"Power-saving refresh", L"节能刷新已开启") : TR(L"Standard refresh", L"标准刷新"), 0);
}
static void options(void)
{
    int i;
    int vals[] = {island.eco, island.hide_full, island.sound, island.music_clock, island.startup};
    const wchar_t *labels[] = {
        TR(L"Power-saving refresh", L"节能刷新"), TR(L"Hide in full screen", L"全屏时自动隐藏"),
        TR(L"Timer and alarm sounds", L"倒计时和闹钟提示音"), TR(L"Show clock during playback", L"播放音乐时显示时钟"),
        TR(L"Launch at Windows sign-in", L"登录 Windows 时自动启动")
    };
    txt(22, 47, 135, 24, 15, 600, FG, TR(L"Placement", L"摆放位置"), 0);
    pill(A_MONITOR, 259, 47, 115, 24, TR(L"Switch display", L"切换显示器"), 0, 1);
    pill(A_CENTER, 21, 74, 170, 29, TR(L"Top center", L"固定上方正中"), island.locked, 1);
    pill(A_EDGE, 202, 74, 172, 29, TR(L"Dock to an edge", L"拖动到屏幕边缘"), !island.locked, 1);
    txt(23, 109, 81, 25, 14, 600, FG, TR(L"Open with", L"展开方式"), 0);
    pill(A_HOVER_MODE, 109, 109, 121, 25, TR(L"Hover", L"鼠标悬停"), island.hover_expand, 1);
    pill(A_MANUAL_MODE, 235, 109, 139, 25, TR(L"Click or drag", L"点击或拖动"), !island.hover_expand, 1);
    txt(23, 139, 81, 25, 14, 600, FG, TR(L"Language", L"语言"), 0);
    pill(A_LANGUAGE_EN, 109, 139, 121, 25, L"English", island.language == UI_ENGLISH, 1);
    pill(A_LANGUAGE_ZH, 235, 139, 139, 25, L"简体中文", island.language == UI_SIMPLIFIED_CHINESE, 1);
    for (i = 0; i < COUNT(vals); i++) {
        int y = 168 + i * 24;
        int hi = add(A_ECO + i, 20, y, 355, 24);
        if (hi) {
            shape(20, y, 355, 24, 9, CARD);
        }
        txt(24, y, 281, 24, 13, 500, FG, labels[i], 0);
        shape(331, y + 3, 39, 18, 9, vals[i] ? VIOLET : SOFT);
        point(333 + (vals[i] ? 19 : 0), y + 5, 14, vals[i] ? DARK : MUTED);
    }
    txt(24, 290, 101, 24, 13, 500, FG, TR(L"Stats badge", L"性能圆圈"), 0);
    pill(A_METRIC_OFF, 126, 290, 56, 24, TR(L"Off", L"关闭"), island.metric == METRIC_OFF, 1);
    pill(A_METRIC_CPU, 188, 290, 56, 24, L"CPU", island.metric == METRIC_CPU, 1);
    pill(A_METRIC_RAM, 250, 290, 56, 24, L"RAM", island.metric == METRIC_RAM, 1);
    pill(A_METRIC_DISK, 312, 290, 60, 24, TR(L"Disk", L"磁盘"), island.metric == METRIC_DISK, 1);
    pill(A_NOTICES, 141, 315, 145, 18, TR(L"Notifications", L"通知"), 0, 1);
    pill(A_QUIT, 296, 316, 76, 17, TR(L"Quit", L"退出"), 0, 1);
#ifdef EDGE_SIGNING_CANDIDATE
    txt(22, 315, 113, 18, 11, 400, DIM, L"Edge Island " EDGE_VERSION_W, 16);
#else
    txt(22, 315, 113, 18, 11, 400, DIM, TR(EDGE_VERSION_W L" · Unsigned", EDGE_VERSION_W L" · 未签名测试版"), 0);
#endif
}
static const wchar_t *notice_title(const Notice *n)
{
    switch (n->kind) {
    case NOTICE_TIMER: return TR(L"Timer complete", L"倒计时结束");
    case NOTICE_FOCUS: return TR(L"Focus complete", L"专注完成");
    case NOTICE_ALARM: return TR(L"Alarm", L"闹钟");
    case NOTICE_MISSED_ALARM: return TR(L"Missed alarm", L"错过的闹钟");
    default: return *n->title ? n->title : TR(L"Windows notification", L"Windows 通知");
    }
}

static const wchar_t *notice_body(const Notice *n)
{
    if (n->kind == NOTICE_TIMER) { return TR(L"Your countdown has ended.", L"倒计时已结束。"); }
    if (n->kind == NOTICE_FOCUS) { return TR(L"Your focus session has ended.", L"本次专注已结束。"); }
    return n->body;
}

static const wchar_t *notice_app(const Notice *n)
{
    return n->kind ? PRODUCT : *n->app ? n->app : L"Windows";
}

static void notice_paragraph(NoticeFeed *feed)
{
    HDC target = dc;
    int flags = DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL;
    RECT area = {px(31), px(150), px(361), px(282)}, text_rect = area;
    const wchar_t *body = notice_body(&feed->detail);
    int save;
    if (!*body) { body = TR(L"This notification has no text preview.", L"这条通知没有文字预览。"); }
    if (g && GdipGetDC(g, &target)) { return; }
    save = SaveDC(target);
    if (save) {
        SelectObject(target, font(14, 400, island.language == UI_ENGLISH));
        SetTextColor(target, rgb(FG));
        SetBkMode(target, TRANSPARENT);
        DrawTextW(target, body, -1, &text_rect, flags | DT_CALCRECT);
        feed->detail_limit = bounded(MulDiv(text_rect.bottom - area.bottom, 96, island.dpi), 0, 10000);
        feed->detail_scroll = bounded(feed->detail_scroll, 0, feed->detail_limit);
        text_rect = area;
        text_rect.top -= px(feed->detail_scroll);
        text_rect.bottom += px(feed->detail_limit);
        IntersectClipRect(target, area.left, area.top, area.right, area.bottom);
        DrawTextW(target, body, -1, &text_rect, flags);
        RestoreDC(target, save);
    }
    if (g) { GdipReleaseDC(g, target); }
}

static void notifications(void)
{
    NoticeFeed *feed = &island.notices;
    int count = notice_count(feed), i, scroll_end = count > NOTICE_ROWS ? count - NOTICE_ROWS : 0;
    wchar_t status[90];
    if (feed->detail_open) {
        const Notice *note = &feed->detail;
        pill(A_NOTICE_BACK, 20, 55, 70, 27, TR(L"Back", L"返回"), 0, 1);
        txt(103, 53, 268, 29, 13, 500, MUTED, notice_app(note), 0);
        shape(20, 95, 356, 197, 12, CARD);
        txt(30, 104, 334, 39, 17, 650, FG, notice_title(note), 0);
        notice_paragraph(feed);
        if (feed->detail_limit) {
            pill(A_NOTICE_UP, 246, 299, 60, 24, TR(L"Up", L"上移"), 0, feed->detail_scroll > 0);
            pill(A_NOTICE_DOWN, 312, 299, 62, 24, TR(L"Down", L"下移"), 0, feed->detail_scroll < feed->detail_limit);
        }
        return;
    }
    txt(22, 51, 167, 29, 17, 650, FG, TR(L"Notifications", L"通知"), 0);
#ifdef EDGE_STORE_MSIX
    pill(A_NOTICE_ACCESS, 193, 53, 181, 27, feed->status == NOTICES_PENDING ? TR(L"Waiting for Windows", L"等待 Windows 授权") :
         feed->enabled ? TR(L"Turn off Windows alerts", L"关闭 Windows 通知") :
         TR(L"Enable Windows alerts", L"开启 Windows 通知"), 0, feed->status != NOTICES_PENDING);
#else
    txt(193, 53, 181, 27, 11, 500, DIM, TR(L"Windows alerts in the MSIX edition", L"MSIX 版可读取 Windows 通知"), 2);
#endif
    _snwprintf(status, COUNT(status) - 1, TR(L"%d unread", L"%d 条未读"), feed->unread);
    txt(22, 82, 74, 20, 12, 550, BLUE, status, 0);
#ifdef EDGE_STORE_MSIX
    if (feed->status == NOTICES_DENIED) {
        pill(A_NOTICE_SETTINGS, 176, 82, 198, 20, TR(L"Open Windows privacy settings", L"打开 Windows 隐私设置"), 0, 1);
    } else if (feed->enabled && (feed->status == NOTICES_ALLOWED || feed->status == NOTICES_UNAVAILABLE)) {
        if (feed->status == NOTICES_UNAVAILABLE) {
            txt(106, 82, 173, 20, 11, 500, MUTED, TR(L"Windows feed unavailable", L"暂时无法读取 Windows 通知"), 0);
        }
        pill(A_NOTICE_REFRESH, 287, 82, 87, 20, TR(L"Refresh", L"刷新"), 0, 1);
    }
#endif
    if (!count) {
        txt(20, 127, 356, 55, 15, 600, MUTED, TR(L"No notifications yet", L"暂时没有通知"), 1);
        return;
    }
    for (i = 0; i < NOTICE_ROWS && i + feed->scroll < count; i++) {
        const Notice *n = notice_at(feed, i + feed->scroll);
        int y = 105 + i * 63;
        int hi = add(A_NOTICE_ROW0 + i, 20, y, 356, 59);
        shape(20, y, 356, 59, 12, hi ? HOVER : CARD);
        txt(31, y + 3, 290, 15, 11, 500, MUTED, notice_app(n), 0);
        if (!n->seen) { point(351, y + 8, 7, MINT); }
        txt(31, y + 17, 323, 19, 14, 650, FG, notice_title(n), 0);
        txt(31, y + 36, 327, 18, 12, 400, MUTED, notice_body(n), 0);
    }
    pill(A_NOTICE_MARK, 20, 299, 121, 24, TR(L"Mark all read", L"全部标为已读"), 0, feed->unread > 0);
    if (scroll_end) {
        _snwprintf(status, COUNT(status) - 1, L"%d–%d / %d", feed->scroll + 1,
                   bounded(feed->scroll + NOTICE_ROWS, 1, count), count);
        txt(151, 299, 88, 24, 11, 500, MUTED, status, 1);
        pill(A_NOTICE_UP, 246, 299, 60, 24, TR(L"Up", L"向上"), 0, feed->scroll > 0);
        pill(A_NOTICE_DOWN, 312, 299, 62, 24, TR(L"Down", L"向下"), 0, feed->scroll < scroll_end);
    }
}

unsigned active_clock_tools(void)
{
    return (island.timer.state == RUNNING || island.timer.state == PAUSED ? 1u << TOOL_TIMER : 0) |
           (island.alarm_due ? 1u << TOOL_ALARM : 0) |
           (island.stopwatch.running || island.stopwatch.elapsed ? 1u << TOOL_STOPWATCH : 0);
}

int compact_activity(void)
{
    int mode = island.compact_choice;
    if (island.volume_popup) { return CAPSULE_VOLUME; }
    if (timer_active(&island.focus_timer)) { return CAPSULE_FOCUS; }
    if (island.media.available && (mode == CHOICE_AUTO || mode == CHOICE_MEDIA || active_clock_tools())) {
        return CAPSULE_MEDIA;
    }
    if (island.power_notice && island.now < island.power_until) {
        return CAPSULE_POWER;
    }
    if (mode == CHOICE_TIMER && island.timer.state != READY) {
        return CAPSULE_TIMER;
    }
    if (mode == CHOICE_CLOCK) {
        return CAPSULE_CLOCK;
    }
    if (island.media.available) { return CAPSULE_MEDIA; }
    if (island.timer.state != READY) {
        return CAPSULE_TIMER;
    }
    return CAPSULE_CLOCK;
}
int compact_vertical(void)
{
    return !island.locked && side_edge(island.anchor.edge);
}
int compact_frame(int width, int height)
{
    return compact_vertical() ? width == px(CAPSULE_V_WIDTH) : height == px(CAPSULE_H_HEIGHT);
}
CompactLayout compact_geometry(int length)
{
    int mode = compact_activity(), vertical = compact_vertical(), main;
    int art = timer_active(&island.focus_timer) && island.media.playing && island.media.cover;
    unsigned tools = active_clock_tools() & ~(mode == CAPSULE_TIMER ? 1u << TOOL_TIMER : 0);
    switch (mode) {
    case CAPSULE_MEDIA: main = vertical ? (island.music_clock ? 105 : 88) : island.music_clock ? 316 : 260; break;
    case CAPSULE_FOCUS: main = vertical ? 78 : 188; break;
    case CAPSULE_TIMER: main = vertical ? 78 : 170; break;
    case CAPSULE_VOLUME: main = vertical ? 106 : 234; break;
    case CAPSULE_POWER: main = vertical ? 67 : 188; break;
    default: main = vertical ? (island.battery >= 0 ? 72 : 52) : island.battery >= 0 ? 150 : 104; break;
    }
    return compact_layout(main, vertical, island.notices.unread != 0, tools, island.metric != METRIC_OFF, art, length);
}
static void include_bubble(HRGN region, Box bubble)
{
    if (bubble.w) {
        RECT r = pixels(bubble);
        HRGN circle = CreateEllipticRgn(r.left, r.top, r.right, r.bottom);
        if (circle) {
            CombineRgn(region, region, circle, RGN_OR);
            DeleteObject(circle);
        }
    }
}
HRGN compact_region(const CompactLayout *layout)
{
    RECT body = pixels(layout->body);
    int i, diameter = body.right - body.left;
    if (body.bottom - body.top < diameter) { diameter = body.bottom - body.top; }
    HRGN region = CreateRoundRectRgn(body.left, body.top, body.right, body.bottom, diameter, diameter);
    if (region) {
        include_bubble(region, layout->badge);
        include_bubble(region, layout->bell);
        for (i = 0; i < COUNT(layout->tools); ++i) { include_bubble(region, layout->tools[i]); }
        include_bubble(region, layout->cover);
    }
    return region;
}
static void metric_badge(Box b)
{
    int x = b.x, y = b.y;
    int metric = island.metric;
    int value = metric == METRIC_CPU ? island.cpu : metric == METRIC_RAM ? island.ram : island.disk;
    int color = metric == METRIC_CPU ? MINT : metric == METRIC_RAM ? VIOLET : BLUE;
    const wchar_t *label = metric == METRIC_CPU ? L"CPU" : metric == METRIC_RAM ? L"RAM" : TR(L"Disk", L"磁盘");
    wchar_t text[10];
    int hi = add(A_METRIC_OPEN, x, y, b.w, b.h);
    shape(x, y, b.w, b.h, b.w / 2, hi ? HOVER : CARD);
    arc(x + 1, y + 1, b.w - 2, SOFT, 0, 360, 1.5f);
    if (value > 0) { arc(x + 1, y + 1, b.w - 2, color, -90, value * 3.6f, 1.5f); }
    percent(text, COUNT(text), value);
    txt(x + 1, y + 4, b.w - 2, 10, 8, 600, MUTED, label, 1);
    txt(x + 1, y + 13, b.w - 2, 13, 10, 650, FG, text, 17);
}
static void compact_widgets(const CompactLayout *layout)
{
    int i;
    Box art = layout->cover;
    if (layout->badge.w) { metric_badge(layout->badge); }
    if (layout->bell.w) { notice_button(layout->bell.x, layout->bell.y); }
    for (i = 0; i < COUNT(layout->tools); ++i) {
        Box b = layout->tools[i];
        if (b.w) {
            int hi = add(A_TOOL_TIMER + i, b.x, b.y, b.w, b.h);
            point(b.x, b.y, b.w, hi ? HOVER : TOOL_BG);
            tool_icon(i, b.x + 6, b.y + 6);
        }
    }
    if (art.w) {
        int hi = add(A_FOCUS_COVER, art.x, art.y, art.w, art.h);
        point(art.x, art.y, art.w, hi ? VIOLET : TOOL_BG);
        cover(art.x + 2, art.y + 2, art.w - 4, 1);
    }
}
static const wchar_t *timer_caption(int mode, const Timer *timer)
{
    if (timer->state == PAUSED) { return TR(L"Paused", L"暂停"); }
    if (timer->state == FINISHED) { return TR(L"Done", L"完成"); }
    return mode == CAPSULE_FOCUS ? TR(L"Focus", L"专注") : TR(L"Timer", L"计时");
}
static void compact_vertical_body(Box b, int mode)
{
    int cx = b.x + b.w / 2, y = b.y;
    wchar_t text[28];
    switch (mode) {
    case CAPSULE_MEDIA:
        cover(cx - 16, y + 7, 32, 1);
        txt(b.x, y + 42, b.w, 15, 13, 650, FG, TR(L"Music", L"音乐"), 1);
        waves(cx - 11, y + 70, VIOLET, island.media.playing);
        if (island.music_clock && b.h >= 102) {
            clock_text(text, COUNT(text));
            txt(b.x, y + 85, b.w, 15, 12, 600, MUTED, text, 17);
        }
        break;
    case CAPSULE_TIMER: case CAPSULE_FOCUS: {
        const Timer *timer = mode == CAPSULE_FOCUS ? &island.focus_timer : &island.timer;
        clock_icon(cx - 7, y + 10, VIOLET);
        countdown(timer, text, COUNT(text));
        txt(b.x, y + 28, b.w, 25, timer_left(timer, island.now) >= 6000 ? 13 : 15, 650, FG, text, 17);
        txt(b.x, y + 54, b.w, 15, 11, 550, VIOLET, timer_caption(mode, timer), 1);
        break;
    }
    case CAPSULE_VOLUME:
        vertical_volume(b);
        break;
    case CAPSULE_POWER:
        txt(b.x, y + 10, b.w, 20, 12, 650, island.ac == 1 ? MINT : VIOLET,
            island.power_notice == 3 ? TR(L"Low", L"低电量") :
            island.ac == 1 ? TR(L"AC", L"电源") : TR(L"Battery", L"电池"), 1);
        percent(text, COUNT(text), island.battery);
        txt(b.x, y + 33, b.w, 19, 14, 650, FG, text, 17);
        break;
    default:
        point(cx - 3, y + 9, 6, MINT);
        clock_text(text, COUNT(text));
        txt(b.x, y + 18, b.w, 23, 16, 650, FG, text, 17);
        if (island.battery >= 0) {
            percent(text, COUNT(text), island.battery);
            txt(b.x, y + 42, b.w, 20, 12, 600, MUTED, text, 17);
        }
        break;
    }
}
static void compact_horizontal_body(Box b, int mode)
{
    wchar_t text[28];
    int x = b.x, h = b.h, w = b.w, cy = b.y + h / 2;
    if (mode == CAPSULE_MEDIA) {
        int show_clock = island.music_clock && w >= 170;
        cover(x + 10, cy - 12, 24, 0);
        txt(x + 43, 0, w - (show_clock ? 126 : 86), h, 14, 600, FG,
            *island.media.title ? island.media.title : (island.media.playing ? TR(L"Playing", L"正在播放") :
            TR(L"Current media", L"当前媒体")), 0);
        if (show_clock) {
            clock_text(text, COUNT(text));
            txt(x + w - 91, 0, 46, h, 14, 600, MUTED, text, 18);
        }
        waves(x + w - 37, cy, VIOLET, island.media.playing);
    } else if (mode == CAPSULE_TIMER || mode == CAPSULE_FOCUS) {
        const Timer *timer = mode == CAPSULE_FOCUS ? &island.focus_timer : &island.timer;
        clock_icon(x + 15, cy - 8, VIOLET);
        countdown(timer, text, COUNT(text));
        txt(x + 42, 0, w - 100, h, 17, 650, FG, text, 16);
        txt(x + w - 64, 0, 49, h, 12, 500, VIOLET, timer_caption(mode, timer), 2);
    } else if (mode == CAPSULE_VOLUME) {
        txt(x + 11, 0, 45, h, 12, 600, MUTED, island.volume.muted ? TR(L"Muted", L"静音") : TR(L"Volume", L"音量"), 1);
        volume_slider(A_VOLUME_TRACK, x + 62, cy, bounded(w - 111, 1, PANEL_W), island.volume);
    } else if (mode == CAPSULE_POWER) {
        txt(x + 13, 0, w - 26, h, 14, 600, island.ac == 1 ? MINT : VIOLET,
            island.power_notice == 3 ? TR(L"Low battery", L"电池电量偏低") :
            island.ac == 1 ? TR(L"Plugged in", L"已接上电源") : TR(L"On battery", L"正在使用电池"), 1);
    } else {
        clock_text(text, COUNT(text));
        point(x + 16, cy - 3, 7, MINT);
        txt(x + 33, 0, w - (island.battery >= 0 ? 92 : 43), h, 17, 650, FG, text, 16);
        if (island.battery >= 0) {
            percent(text, COUNT(text), island.battery);
            txt(x + w - 57, 0, 43, h, 12, 600, MUTED, text, 18);
        }
    }
}
static CompactLayout compact_for_size(int width, int height)
{
    return compact_geometry(MulDiv(compact_vertical() ? height : width, 96, island.dpi));
}
static void compact(int width, int height)
{
    CompactLayout layout = compact_for_size(width, height);
    Box b = layout.body;
    int mode = compact_activity();
    /* Keep Tab order aligned with the visual reading order. */
    add(A_OPEN, b.x, b.y, b.w, b.h);
    if (compact_vertical()) { compact_vertical_body(b, mode); }
    else { compact_horizontal_body(b, mode); }
    compact_widgets(&layout);
}
static void fill_background(HDC dst, const RECT *r)
{
    SetDCBrushColor(dst, rgb(BG));
    FillRect(dst, r, (HBRUSH)GetStockObject(DC_BRUSH));
}
static void draw_scene(HDC dst, int width, int height, int panel)
{
    RECT r = {0, 0, width, height};
    int i;
    dc = dst;
    fill_background(dc, &r);
    GdipCreateFromHDC(dc, &g);
    if (g) {
        GdipSetSmoothingMode(g, 4);
    }
    island.hit_count = 0;
    if (!panel) {
        compact(width, height);
    } else {
        header();
        switch (island.page) {
        case HOME:
            home();
            break;
        case MUSIC:
            music();
            break;
        case FOCUS:
            focus();
            break;
        case PERFORMANCE:
            perf();
            break;
        case OPTIONS:
            options();
            break;
        case NOTIFICATIONS:
            notifications();
            break;
        }
    }
    for (i = 0; i < island.hit_count; i++)if (island.keyboard == island.hits[i].id) {
            Hit p = island.hits[i];
            line(p.x + p.w / 2 - 7, p.y + p.h - 3, p.x + p.w / 2 + 7, p.y + p.h - 3, BLUE, 2);
        }
    if (g) {
        GdipDeleteGraphics(g);
    }
    g = NULL;
    dc = NULL;
}
static int wave_center(int *x, int *y)
{
    if (!island.media.available) { return 0; }
    if (island.expanded) {
        if (island.page != MUSIC && island.page != HOME) { return 0; }
        *x = 348;
        *y = island.page == MUSIC ? 74 : 221;
    } else {
        if (island.compact_fading || compact_activity() != CAPSULE_MEDIA) { return 0; }
        Box body = compact_for_size(island.frame.w, island.frame.h).body;
        *x = compact_vertical() ? body.x + body.w / 2 - 11 : body.x + body.w - 37;
        *y = compact_vertical() ? body.y + 70 : body.y + body.h / 2;
    }
    return 1;
}
int wave_area(RECT *area)
{
    int x, y;
    if (!island.media.playing || !wave_center(&x, &y)) { return 0; }
    area->left = px(x - 1);
    area->right = px(x + 25);
    area->top = px(y - 12);
    area->bottom = px(y + 13);
    return 1;
}
static void blend_slice(HDC dst, HDC source, int dx, int dy, int w, int h, int sx, int sy, int alpha)
{
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, (BYTE)alpha, 0};
    if (alpha > 0 && w > 0 && h > 0) {
        if (alpha == 255 || !AlphaBlend(dst, dx, dy, w, h, source, sx, sy, w, h, blend)) {
            BitBlt(dst, dx, dy, w, h, source, sx, sy, SRCCOPY);
        }
    }
}
static void blend_boxes(HDC dst, HDC source, RECT dest, RECT image, int x_anchor, int y_anchor, int alpha)
{
    int dw = dest.right - dest.left, dh = dest.bottom - dest.top;
    int sw = image.right - image.left, sh = image.bottom - image.top;
    int w = sw < dw ? sw : dw, h = sh < dh ? sh : dh;
    blend_slice(dst, source, dest.left + (dw - w) * x_anchor / 2, dest.top + (dh - h) * y_anchor / 2,
        w, h, image.left + (sw - w) * x_anchor / 2, image.top + (sh - h) * y_anchor / 2, alpha);
}
static void copy_widget(Box dest, Box image)
{
    if (dest.w) { blend_boxes(frame.dc, compact_to.dc, pixels(dest), pixels(image), 1, 1, 255); }
}
static int draw_compact_fade(HDC target, int w, int h)
{
    CompactLayout geometry = compact_for_size(w, h);
    RECT area = {0, 0, w, h}, body = pixels(geometry.body);
    int alpha = island.compact_alpha, i;
    if (!compact_from.dc) { return 0; }
    if (!compact_target_ready) {
        int tw, th;
        compact_target = compact_geometry(0);
        tw = px(compact_target.w);
        th = px(compact_target.h);
        if (!reserve(&compact_to, target, tw, th)) { return 0; }
        draw_scene(compact_to.dc, tw, th, 0);
        compact_target_ready = 1;
    }
    fill_background(frame.dc, &area);
    blend_boxes(frame.dc, compact_from.dc, body, compact_from_body, 1, 1, 255 - alpha);
    blend_boxes(frame.dc, compact_to.dc, body, pixels(compact_target.body), 1, 1, alpha);
    copy_widget(geometry.badge, compact_target.badge);
    copy_widget(geometry.bell, compact_target.bell);
    for (i = 0; i < COUNT(geometry.tools); ++i) { copy_widget(geometry.tools[i], compact_target.tools[i]); }
    copy_widget(geometry.cover, compact_target.cover);
    island.hit_count = 0;
    return 1;
}
static int draw_transition(HDC target, int w, int h)
{
    int pw = px(PANEL_W), ph = px(PANEL_H), vertical = compact_vertical();
    CompactLayout geometry = compact_geometry(0);
    int cw = px(geometry.w), ch = px(geometry.h), edge = island.locked ? TOP : island.anchor.edge;
    int x_anchor = edge == LEFT_EDGE ? 0 : edge == RIGHT_EDGE ? 2 : 1;
    int y_anchor = edge == TOP ? 0 : edge == BOTTOM ? 2 : 1;
    int t = bounded(vertical ? (w - cw) * 1000 / (pw - cw) : (h - ch) * 1000 / (ph - ch), 0, 1000);
    int pill_alpha = 255 - 255 * smoothstep(t * 1000 / 540) / 1000;
    int panel_alpha = 255 * smoothstep((t - 90) * 1000 / 600) / 1000;
    RECT client = {0, 0, w, h}, panel = {0, 0, pw, ph}, pill = {0, 0, cw, ch};
    if (!snapshots_ready) {
        if (!reserve(&panel_image, target, pw, ph) || !reserve(&pill_image, target, cw, ch)) { return 0; }
        draw_scene(panel_image.dc, pw, ph, 1);
        draw_scene(pill_image.dc, cw, ch, 0);
        snapshots_ready = 1;
    }
    fill_background(frame.dc, &client);
    /* Draw snapshots at their native DPI while the bounding box opens from the dock. */
    blend_boxes(frame.dc, panel_image.dc, client, panel, x_anchor, y_anchor, panel_alpha);
    blend_boxes(frame.dc, pill_image.dc, client, pill, x_anchor, y_anchor, pill_alpha);
    island.hit_count = 0;
    return 1;
}
static int render_island(HDC target, int w, int h, const RECT *dirty, RECT *changed)
{
    RECT wave;
    int partial, x, y, collapsed = compact_frame(w, h);
    int panel = w >= px(PANEL_W) && h >= px(PANEL_H);
    int transition = !collapsed && !panel;
    int rw = transition ? px(PANEL_W) : w, rh = transition ? px(PANEL_H) : h;
    *changed = (RECT){0, 0, w, h};
    if (!reserve(&frame, target, rw, rh)) {
        last_w = last_h = last_was_compact = 0;
        return 0;
    }
    partial = dirty && !transition && last_w == w && last_h == h && wave_area(&wave) &&
              dirty->left >= wave.left && dirty->right <= wave.right &&
              dirty->top >= wave.top && dirty->bottom <= wave.bottom;
    if (collapsed && island.compact_fading && draw_compact_fade(target, w, h)) {
        discard_transition();
    } else if (partial && wave_center(&x, &y)) {
        fill_background(frame.dc, &wave);
        paint_bars(frame.dc, x, y, VIOLET, 1);
        *changed = wave;
    } else if (!transition || !draw_transition(target, w, h)) {
        draw_scene(frame.dc, w, h, !collapsed);
        discard_transition();
    }
    last_w = w;
    last_h = h;
    last_was_compact = collapsed;
    if (collapsed) { last_compact = compact_for_size(w, h); }
    return 1;
}
void paint_island(HDC target, int w, int h, const RECT *dirty)
{
    RECT changed;
    if (render_island(target, w, h, dirty, &changed)) {
        BitBlt(target, dirty->left, dirty->top, dirty->right - dirty->left, dirty->bottom - dirty->top,
               frame.dc, dirty->left, dirty->top, SRCCOPY);
    } else {
        draw_scene(target, w, h, !compact_frame(w, h));
    }
}
static void mask_shape(RECT shape, const RECT *dirty, int radius)
{
    int w = shape.right - shape.left, h = shape.bottom - shape.top, x, y;
    int left = shape.left > dirty->left ? shape.left : dirty->left;
    int top = shape.top > dirty->top ? shape.top : dirty->top;
    int right = shape.right < dirty->right ? shape.right : dirty->right;
    int bottom = shape.bottom < dirty->bottom ? shape.bottom : dirty->bottom;
    if (right <= left || bottom <= top) { return; }
    radius = bounded(radius, 0, (w < h ? w : h) / 2);
    for (y = top; y < bottom; ++y) {
        const DWORD *src = frame.bits + y * frame.w;
        DWORD *out = layer.bits + y * layer.w;
        int dy = y - shape.top;
        if (dy >= radius && dy < h - radius) {
            for (x = left; x < right; ++x) { out[x] = src[x] | 0xff000000u; }
        } else {
            for (x = left; x < right; ++x) {
                out[x] = premultiply(src[x], rounded_coverage(w, h, radius, x - shape.left, dy));
            }
        }
    }
}
int present_island(const RECT *dirty)
{
    Box b = island.frame;
    RECT area = {0, 0, b.w, b.h}, changed;
    POINT pos = {b.x, b.y}, origin = {0, 0};
    SIZE size = {b.w, b.h};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    if (!render_island(NULL, b.w, b.h, dirty, &changed)) { return 0; }
    /* The drawing surface already reserves space for the whole panel during motion. */
    if (frame.w > layer.w || frame.h > layer.h) {
        if (!reserve(&layer, NULL, frame.w, frame.h)) { return 0; }
        changed = area;
    }
    if (changed.left < 0) { changed.left = 0; }
    if (changed.top < 0) { changed.top = 0; }
    if (changed.right > b.w) { changed.right = b.w; }
    if (changed.bottom > b.h) { changed.bottom = b.h; }
    GdiFlush();
    if (last_was_compact) {
        int i, y, radius = px(CAPSULE_V_WIDTH);
        for (y = changed.top; y < changed.bottom; ++y) {
            memset(layer.bits + y * layer.w + changed.left, 0, (changed.right - changed.left) * sizeof(DWORD));
        }
        mask_shape(pixels(last_compact.body), &changed, radius);
        mask_shape(pixels(last_compact.badge), &changed, radius);
        mask_shape(pixels(last_compact.bell), &changed, radius);
        for (i = 0; i < COUNT(last_compact.tools); ++i) { mask_shape(pixels(last_compact.tools[i]), &changed, radius); }
        mask_shape(pixels(last_compact.cover), &changed, radius);
    } else {
        mask_shape(area, &changed, px(24));
    }
    return UpdateLayeredWindow(island.hwnd, NULL, &pos, &size, layer.dc, &origin, 0, &blend, ULW_ALPHA);
}
