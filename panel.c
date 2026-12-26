/* Coordinates are logical pixels at 96 dpi. Header and Stop stay in view
   when larger text makes the middle of the panel scroll. */
#include "app.h"
#include <dwmapi.h>

HWND panel;
enum Page page;
static const WCHAR panel_class[] = L"DriftSound.Controls.1";
static COLORREF bg_color, card_color, outline, ink_color, secondary, mint, wash, dark, peach;
#define STYLE (WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN)
enum { WIDTH = 516, HEIGHT = 622, COMPACT = 276, BODY = 0, BOLD, SMALL, TITLE, ACTION, FONT_COUNT };
static HFONT fonts[FONT_COUNT];
static int scale = 96, panel_height, scroll, overflow;
static BOOL keyboard_focus;
static Control layout[32];
static size_t count;
static HBRUSH edit_brush;

static void set_colors(BOOL contrast)
{
    BOOL sage = prefs.theme == 2;
    bg_color = sage ? RGB(18,28,24) : prefs.theme ? RGB(0,0,0) : RGB(11,16,20);
    card_color = sage ? RGB(37,51,43) : prefs.theme ? RGB(20,20,20) : RGB(26,34,40);
    outline = sage ? RGB(79,101,84) : RGB(57,71,79);
    const COLORREF shades[] = {RGB(237,243,245), RGB(210,218,213), RGB(181,194,187)};
    ink_color = shades[prefs.brightness];
    secondary = RGB(170,189,185);
    mint = sage ? RGB(185,218,164) : RGB(140,226,200);
    wash = sage ? RGB(42,65,45) : RGB(19,54,51);
    dark = RGB(11,34,32);
    peach = RGB(255,191,165);
    if (contrast) {
        bg_color = card_color = GetSysColor(COLOR_WINDOW);
        ink_color = secondary = outline = GetSysColor(COLOR_WINDOWTEXT);
        peach = mint = GetSysColor(COLOR_HIGHLIGHT);
        dark = GetSysColor(COLOR_HIGHLIGHTTEXT);
        wash = bg_color;
    }
}

static void palette(void)
{
    HIGHCONTRASTW hc = {0};
    hc.cbSize = sizeof(hc);
    SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0);
    set_colors(hc.dwFlags & HCF_HIGHCONTRASTON);
    if (edit_brush) DeleteObject(edit_brush);
    edit_brush = CreateSolidBrush(card_color);
    BOOL use_dark = !(hc.dwFlags & HCF_HIGHCONTRASTON);
    DwmSetWindowAttribute(panel,20,&use_dark,sizeof(use_dark));
    DwmSetWindowAttribute(panel,35,&bg_color,sizeof(bg_color));
}

void add_control(int id, int x, int y, int width, int h, const WCHAR *name)
{
    if (count < ARRAYSIZE(layout)) layout[count++] = (Control){id,x,y,width,h,name};
}

void add_label(int x, int y, int width, const WCHAR *name)
{
    add_control(0,x,y,width,30,name);
}

static BOOL slider_id(int id)
{
    return id == VOLUME || id == TONE || (id >= LIMIT && id <= TRIM);
}

static const Control main_controls[] = {
    {SOUNDS+BROWN,  24,  65, 132, 76, L"Brown noise"},
    {SOUNDS+RAIN,  164,  65, 104, 76, L"Soft rain"},
    {SOUNDS+OCEAN, 276,  65,  92, 76, L"Ocean"},
    {SOUNDS+FAN,   376,  65, 116, 76, L"Steady fan"},
    {SOUNDS+WHITE,  24, 149, 132, 78, L"White noise"},
    {SOUNDS+PINK,  164, 149, 132, 78, L"Pink noise"},
    {SOUNDS+FILTERED,304,149,188, 78, L"Filtered broadband"},
    {LESS_LEVEL,  24, 280,  46, 44, L"Volume down"},
    {VOLUME,      80, 280, 356, 44, L"Volume"},
    {MORE_LEVEL, 446, 280,  46, 44, L"Volume up"},
    {LESS_TONE,   24, 374,  82, 44, L"Darker"},
    {TONE,       114, 374, 288, 44, L"Tone"},
    {MORE_TONE,  410, 374,  82, 44, L"Brighter"},
    {TIMERS,      24, 468, 111, 43, L"Off"},
    {TIMERS+1,   143, 468, 111, 43, L"15 min"},
    {TIMERS+2,   262, 468, 111, 43, L"30 min"},
    {TIMERS+3,   381, 468, 111, 43, L"60 min"},
};

static void make_layout(void)
{
    count = 0;
    SetWindowTextW(panel,page<=MINI ? L"Drift" : page_title());
    if (page <= MINI) {
        add_control(OPTIONS,268,15,106,36,L"Settings");
        if (page == MAIN) {
            for (size_t i=0; i<ARRAYSIZE(main_controls); ++i)
                layout[count++] = main_controls[i];
        } else {
            add_control(LESS_LEVEL,24,119,46,44,L"Volume down");
            add_control(VOLUME,80,119,356,44,L"Volume");
            add_control(MORE_LEVEL,446,119,46,44,L"Volume up");
        }
    } else {
        add_control(BACK,386,15,106,36,L"Back");
        build_page();
    }
    int id = comparing() ? STOP : TOGGLE;
    add_control(id,24,page==MINI ? 186 : 532,468,56,id==STOP ? L"Stop preview" : L"Start sound");
}

static int px(int n) { return MulDiv(n, scale, 96); }
static RECT box(int x, int y, int width, int height)
{
    RECT r = {px(x), px(y), px(x+width), px(y+height)};
    return r;
}

static void shape(HDC dc, RECT r, int radius, COLORREF fill, COLORREF edge)
{
    HGDIOBJ pen = SelectObject(dc, GetStockObject(DC_PEN));
    HGDIOBJ brush = SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCPenColor(dc, edge);
    SetDCBrushColor(dc, fill);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, px(radius*2), px(radius*2));
    SelectObject(dc, brush);
    SelectObject(dc, pen);
}

static void text(HDC dc, RECT r, int face, COLORREF color, UINT align, const WCHAR *s)
{
    HGDIOBJ previous = SelectObject(dc, fonts[face]);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, -1, &r, align | DT_SINGLELINE | DT_END_ELLIPSIS | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, previous);
}

/* Dark, non-activating tips. Nothing here starts or changes sound. */
static const WCHAR *const descriptions[] = {
    L"A deep, steady rumble. You may find it soothing when sharper sounds feel tiring.",
    L"A soft, steady wash like distant rain, with no thunder. Try it as a quiet backdrop for reading.",
    L"A wash of sound that slowly rises and falls. Try it if a gentle rhythm helps you unwind.",
    L"A bright, steady hiss like radio static. It can make changes in background noise less noticeable.",
    L"A steady rush with more bass than white noise. Try it if white noise feels too sharp.",
    L"A low whir under a steady rush of air. A familiar background sound with no change in speed.",
    L"A wide wash of noise. Move the cutoff slider left to soften the higher frequencies."
};
_Static_assert(ARRAYSIZE(descriptions)==SOUND_COUNT,"Each sound needs a description");

static HWND tip, hovered;
static int tip_index = -1;
static const WCHAR tip_class[] = L"DriftSound.Tip.1";

static void dismiss_tip(void)
{
    if (tip_index < 0) return;
    if (tip) ShowWindow(tip,SW_HIDE);
    tip_index = -1;
}

static int tip_content(HDC dc, int p, int width, BOOL measure)
{
    RECT r = {px(15),px(37),width-px(15),px(300)};
    HGDIOBJ previous = SelectObject(dc,fonts[SMALL]);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,ink_color);
    UINT flags = DT_WORDBREAK | DT_NOPREFIX | DT_LEFT;
    int height = DrawTextW(dc,descriptions[p],-1,&r,flags | (measure ? DT_CALCRECT : 0));
    SelectObject(dc,previous);
    return px(37)+height+px(14);
}

static void paint_tip(HDC dc, RECT r, int p)
{
    SetDCBrushColor(dc,card_color);
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,mint);
    FrameRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    text(dc,box(15,8,260,25),BODY,mint,DT_LEFT,sounds[p]);
    tip_content(dc,p,r.right-r.left,FALSE);
}

static LRESULT CALLBACK tip_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT paint;
        RECT r;
        HDC dc = BeginPaint(w,&paint);
        GetClientRect(w,&r);
        if (tip_index >= 0) paint_tip(dc,r,tip_index);
        EndPaint(w,&paint);
        return 0;
    }
    if (m == WM_DESTROY) { tip = NULL; tip_index = -1; }
    return DefWindowProcW(w,m,wp,lp);
}

static void show_tip(HWND button)
{
    int p = GetDlgCtrlID(button)-SOUNDS;
    if ((unsigned)p >= SOUND_COUNT || !panel || prefs.tips==2) return;
    if (!tip) {
        WNDCLASSW wc = {0};
        wc.hInstance = instance;
        wc.lpfnWndProc = tip_proc;
        wc.lpszClassName = tip_class;
        if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return;
        tip = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT,
                             tip_class,L"",WS_POPUP,0,0,0,0,panel,NULL,instance,NULL);
        if (!tip) return;
    }
    RECT anchor;
    GetWindowRect(button,&anchor);
    MONITORINFO monitor = {0};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromRect(&anchor,MONITOR_DEFAULTTONEAREST),&monitor)) return;
    RECT work = monitor.rcWork;
    int width = min(px(318),work.right-work.left);
    HDC dc = GetDC(button);
    int height = tip_content(dc,p,width,TRUE);
    ReleaseDC(button,dc);
    int x = (anchor.left+anchor.right-width)/2;
    RECT client;
    GetClientRect(panel,&client);
    MapWindowPoints(panel,NULL,(POINT *)&client,2);
    x = max(client.left+px(24),min(client.right-px(24)-width,x));
    int y = anchor.bottom+px(6);
    if (y + height > work.bottom) y = anchor.top-height-px(6);
    tip_index = p;
    UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER;
#ifndef QUIET_TEST
    flags |= SWP_SHOWWINDOW;
#endif
    SetWindowPos(tip,HWND_TOP,max(work.left,min(work.right-width,x)),max(work.top,y),
                 width,height,flags);
    InvalidateRect(tip,NULL,FALSE);
}

static LRESULT CALLBACK sound_button_proc(HWND w, UINT m, WPARAM wp, LPARAM lp,
                                          UINT_PTR token, DWORD_PTR data)
{
    (void)token; (void)data;
    switch (m) {
    case WM_MOUSEMOVE:
        if (hovered!=w) {
            dismiss_tip();
            TRACKMOUSEEVENT track = {sizeof(track),TME_HOVER|TME_LEAVE,w,prefs.tips==1 ? 1200u : 420u};
            if (TrackMouseEvent(&track)) hovered = w;
        }
        break;
    case WM_MOUSEHOVER:
        if (!(wp & (MK_LBUTTON|MK_RBUTTON|MK_MBUTTON)) && hovered==w) show_tip(w);
        return 0;
    case WM_MOUSELEAVE:
        if (hovered==w) {
            hovered = NULL;
            if (tip_index==GetDlgCtrlID(w)-SOUNDS) dismiss_tip();
        }
        return 0;
    case WM_SETFOCUS:
        if (keyboard_focus) show_tip(w);
        break;
    case WM_LBUTTONDOWN: case WM_KILLFOCUS: case WM_KEYDOWN:
        dismiss_tip();
        break;
    case WM_NCDESTROY:
        if (hovered==w) hovered=NULL;
        RemoveWindowSubclass(w,sound_button_proc,1);
        break;
    }
    return DefSubclassProc(w,m,wp,lp);
}

static void line(HDC dc, int x, int y, int u, int v)
{
    MoveToEx(dc, px(x), px(y), NULL);
    LineTo(dc, px(u), px(v));
}

static void draw_symbol(HDC dc, int id, int x, int y, COLORREF ink)
{
    HPEN pen = CreatePen(PS_SOLID, max(2,px(2)), ink);
    HGDIOBJ last = SelectObject(dc, pen);
    if (id == SOUNDS) {
        const int heights[] = {3,7,5,12,8,4,6};
        for (int i = 0; i < 7; ++i) {
            int u = x - 15 + i*5;
            line(dc,u,y-heights[i],u,y+heights[i]+1);
        }
    } else if (id == SOUNDS+1) {
        for (int i = -1; i <= 1; ++i) {
            int u = x + i*10;
            line(dc,u+4,y-11,u,y-3);
            line(dc,u,y+2,u-4,y+10);
        }
    } else if (id == SOUNDS+2) {
        for (int v = y-5; v <= y+5; v+=10) {
            POINT wave[] = {{px(x-17),px(v)}, {px(x-5),px(v-12)},
                            {px(x+5),px(v+12)}, {px(x+17),px(v)}};
            PolyBezier(dc, wave, ARRAYSIZE(wave));
        }
    } else if (id == SOUNDS+WHITE || id == SOUNDS+PINK) {
        for (int i=0; i<7; ++i) {
            int u = x-15+i*5;
            int height = id == SOUNDS+WHITE ? 9 : 12-i*3/2;
            line(dc,u,y-height,u,y+height+1);
        }
    } else if (id == SOUNDS+FAN) {
        for (int i = 0; i < 4; ++i) {
            POINT blade[] = {{1,-3},{-1,-16},{16,-13},{11,-6},{9,-3},{5,-5},{3,-2}};
            for (int j = 0; j < 7; ++j) {
                int u = blade[j].x, v = blade[j].y;
                for (int k=0; k<i; ++k) { int t=u; u=-v; v=t; }
                blade[j].x = px(x+u);
                blade[j].y = px(y+v);
            }
            PolyBezier(dc,blade,ARRAYSIZE(blade));
        }
        shape(dc,box(x-2,y-2,5,5),3,ink,ink);
    } else if (id == SOUNDS+FILTERED) {
        for (int i = 0; i < 3; ++i) {
            int v = y-8+i*8, u = x+(i==1 ? 7 : i==0 ? -6 : -1);
            line(dc,x-15,v,x+16,v);
            shape(dc,box(u-3,v-3,7,7),4,ink,ink);
        }
    } else {
        line(dc,x-7,y,x+8,y);
        if (id == MORE_LEVEL) line(dc,x,y-7,x,y+8);
    }
    SelectObject(dc, last);
    DeleteObject(pen);
}

void redraw_countdown(void)
{
    InvalidateRect(panel,NULL,FALSE);
}

static void backdrop(HDC dc)
{
    RECT r = box(0,0,WIDTH,panel_height);
    SetDCBrushColor(dc,bg_color);
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    text(dc,box(24,14,page<=MINI ? 232 : 350,36),TITLE,ink_color,DT_LEFT,page == MINI && deadline ? L"" : page_title());
    const WCHAR *status = !playing ? L"Stopped" : mix.level ? L"Playing" : L"Muted";
    if (page <= MINI) {
        BOOL active = playing && mix.level;
        COLORREF accent = active ? mint : secondary;
        shape(dc,box(386,19,106,29),14,active ? wash : card_color,active ? wash : card_color);
        shape(dc,box(399,30,7,7),4,accent,accent);
        text(dc,box(407,18,78,30),SMALL,accent,DT_CENTER,status);
    }
    const WCHAR *hint = page == MINI ? L"Esc stops sound" : L"Esc stops sound     ·     Close hides to tray";
    text(dc,box(8,panel_height-33,500,26),SMALL,notice ? peach : secondary,DT_CENTER,notice ? notice : hint);

    int saved = SaveDC(dc);
    IntersectClipRect(dc,0,px(57),px(WIDTH),px(panel_height-96));
    OffsetViewportOrgEx(dc,0,-px(scroll),NULL);
    WCHAR value[96], name[64];
    sound_text(name,ARRAYSIZE(name),&mix);
    int seconds = (int)((remaining()+999)/1000);
    if (page == MAIN || page == MINI) {
        int y = page == MINI ? 78 : 243;
        text(dc,box(24,y,350,30),BOLD,ink_color,DT_LEFT,
             page == MINI || mix.balance ? name : L"Volume");
        volume_text(value,ARRAYSIZE(value),mix.level);
        text(dc,box(378,y,114,30),BOLD,mint,DT_RIGHT,value);
        if (page == MAIN) {
            text(dc,box(24,337,220,30),BOLD,ink_color,DT_LEFT,
                 mix.preset == FILTERED ? L"Filter cutoff" : L"Tone");
            if (fixed_tone(mix.preset)) {
                text(dc,box(147,337,345,30),BODY,secondary,DT_RIGHT,
                     mix.preset == WHITE ? L"Fixed for white noise" : L"Fixed for pink noise");
            } else {
                if (mix.preset == FILTERED)
                    swprintf_s(value,ARRAYSIZE(value),L"%d Hz",(int)(filtered_cutoff(mix.tone)+0.5));
                else swprintf_s(value,ARRAYSIZE(value),L"%d%%",mix.tone);
                text(dc,box(334,337,158,30),BOLD,mint,DT_RIGHT,value);
            }
            text(dc,box(24,431,240,30),BOLD,ink_color,DT_LEFT,L"Sleep timer");
        }
    } else {
        for (size_t i=0; i<count; ++i) {
            const Control *c = &layout[i];
            if (c->id == 0) text(dc,box(c->x,c->y,c->width,c->height),BODY,secondary,DT_LEFT,c->name);
            if (slider_id(c->id)) {
                text(dc,box(24,c->y-31,335,30),BODY,ink_color,DT_LEFT,c->name);
                int amount = slider_value(c->id);
                if (c->id == LIMIT) volume_text(value,ARRAYSIZE(value),amount);
                else if (c->id == TONE2 && fixed_tone(mix.second)) wcscpy_s(value,ARRAYSIZE(value),L"Fixed");
                else swprintf_s(value,ARRAYSIZE(value),L"%d%%",amount);
                text(dc,box(360,c->y-31,132,30),BOLD,mint,DT_RIGHT,value);
            }
        }
        swprintf_s(value,ARRAYSIZE(value),L"%ls   ·   %ls",status,name);
        text(dc,box(24,488,350,30),SMALL,secondary,DT_LEFT,value);
    }
    if (deadline && page!=MINI) {
        swprintf_s(value,ARRAYSIZE(value),L"%d:%02d left",seconds/60,seconds%60);
        text(dc,box(375,page==MAIN ? 431 : 488,117,30),BODY,mint,DT_RIGHT,value);
    }
    if (saved) RestoreDC(dc,saved);
    if (deadline && page==MINI) {
        swprintf_s(value,ARRAYSIZE(value),L"%d:%02d left",seconds/60,seconds%60);
        text(dc,box(24,14,220,36),TITLE,mint,DT_LEFT,value);
    }
}

static void control(HDC dc, const Control *c, BOOL pressed, BOOL focus)
{
    int id = c->id, w = c->width, h = c->height;
    RECT r = box(0,0,w,h);
    SetDCBrushColor(dc, bg_color);
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    BOOL chosen = id == SOUNDS+mix.preset || id == TIMERS+timer_choice;
    COLORREF bg = chosen ? wash : card_color;
    COLORREF ink = chosen ? mint : ink_color;
    COLORREF edge = chosen ? mint : outline;
    if (pressed) bg = RGB(43,68,74);
    if ((fixed_tone(mix.preset) && (id == LESS_TONE || id == MORE_TONE || id == TONE)) ||
        (id == TONE2 && fixed_tone(mix.second))) {
        if (slider_id(id)) shape(dc,box(12,19,w-24,6),3,card_color,card_color);
        else {
            shape(dc,r,12,bg_color,outline);
            text(dc,r,SMALL,RGB(120,137,145),DT_CENTER,c->name);
        }
    } else if (slider_id(id)) {
        int amount = slider_value(id);
        int x = 12 + MulDiv(w - 24,amount,slider_max(id));
        shape(dc,box(12,19,w-24,6),3,outline,outline);
        if (amount) shape(dc,box(12,19,x-12,6),3,mint,mint);
        shape(dc,box(x-10,12,20,20),10,mint,mint);
    } else if (id == TOGGLE || id == STOP) {
        bg = playing ? peach : mint;
        if (pressed) bg = playing ? RGB(226,159,133) : RGB(100,198,172);
        shape(dc,r,14,bg,bg);
        const WCHAR *action = id == STOP ? L"Stop preview" : playing ? L"Stop sound" : L"Start sound";
        text(dc,r,ACTION,dark,DT_CENTER,action);
    } else {
        shape(dc,r,12,bg,edge);
        if (id >= SOUNDS && id < SOUNDS+SOUND_COUNT) {
            draw_symbol(dc,id,w/2,24,chosen ? mint : secondary);
            text(dc,box(0,39,w,31),BODY,ink,DT_CENTER,c->name);
            if (chosen) shape(dc,box(w-17,10,7,7),4,mint,mint);
        } else if (id == LESS_LEVEL || id == MORE_LEVEL) {
            draw_symbol(dc,id,w/2,h/2,ink_color);
        } else if (id >= ROW && id < SLOT) {
            WCHAR value[96];
            row_value(id-ROW,value,ARRAYSIZE(value));
            text(dc,box(16,0,191,h),BODY,ink_color,DT_LEFT,c->name);
            text(dc,box(208,0,w-226,h),BODY,mint,DT_RIGHT,value);
        } else if (id >= PAGE_LINK && id < ROW) {
            text(dc,box(16,0,w-52,h),BODY,ink_color,DT_LEFT,c->name);
            text(dc,box(w-42,0,28,h),TITLE,mint,DT_CENTER,L"›");
        } else {
            text(dc,r,id == LESS_TONE || id == MORE_TONE ? SMALL : BODY,ink,DT_CENTER,c->name);
            if (chosen) shape(dc,box(w-14,8,6,6),3,mint,mint);
        }
    }
    if (focus && keyboard_focus) {
        InflateRect(&r,-px(4),-px(4));
        HGDIOBJ brush = SelectObject(dc,GetStockObject(NULL_BRUSH));
        HGDIOBJ pen = SelectObject(dc,GetStockObject(DC_PEN));
        SetDCPenColor(dc,(id == TOGGLE || id == STOP) ? dark : ink_color);
        RoundRect(dc,r.left,r.top,r.right,r.bottom,px(12),px(12));
        SelectObject(dc,pen);
        SelectObject(dc,brush);
    }
}

static const Control *lookup(int id)
{
    for (size_t i = 0; i < count; ++i)
        if (layout[i].id == id) return &layout[i];
    return NULL;
}

/* A native trackbar provides the value and accessible slider role.
   Paint the track and handle pointer position ourselves for the large grip. */
static LRESULT CALLBACK slider_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp,
                                    UINT_PTR token, DWORD_PTR data)
{
    (void)token;
    const Control *c = (const Control *)data;
    BOOL volume = c->id == VOLUME;
    int step = volume ? increment() : 1;
    int value = slider_value(c->id);
    static BOOL drag;
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w,&ps);
        control(dc,c,FALSE,GetFocus()==w);
        EndPaint(w,&ps);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        SetFocus(w);
        int thumb = px(12)+MulDiv(px(c->width-24),value,slider_max(c->id));
        drag = !volume || abs(GET_X_LPARAM(lp)-thumb) <= px(12);
        if (drag) SetCapture(w);
        break;
    }
    case WM_MOUSEMOVE:
        if (GetCapture() != w || !drag) return 0;
        break;
    case WM_LBUTTONUP:
        if (GetCapture() == w) ReleaseCapture();
        return 0;
    case WM_MOUSEWHEEL: return SendMessageW(panel,msg,wp,lp);
    case WM_KEYDOWN: {
        int amount = value;
        switch (wp) {
        case VK_HOME: amount = 0; break;
        case VK_END: amount = volume ? value + step : slider_max(c->id); break;
        case VK_LEFT: case VK_DOWN: amount -= step; break;
        case VK_RIGHT: case VK_UP: amount += step; break;
        case VK_PRIOR: amount += volume ? step : 5; break;
        case VK_NEXT: amount -= 5; break;
        default: return DefSubclassProc(w,msg,wp,lp);
        }
        if (volume && amount > value && (lp & (1L<<30))) return 0;
        set_slider(c->id,amount);
        return 0;
    }
    case WM_SETFOCUS: case WM_KILLFOCUS:
        InvalidateRect(w,NULL,FALSE);
        return DefSubclassProc(w,msg,wp,lp);
    default: return DefSubclassProc(w,msg,wp,lp);
    }
    int amount = MulDiv(GET_X_LPARAM(lp)-px(12),slider_max(c->id),px(c->width-24));
    if (volume && msg != WM_MOUSEMOVE) amount = min(amount,value+step);
    set_slider(c->id,amount);
    return 0;
}

static void set_label(HWND child, const WCHAR *name)
{
    WCHAR old[240];
    GetWindowTextW(child,old,ARRAYSIZE(old));
    if (wcscmp(old,name)) SetWindowTextW(child,name);
}

static void update_slider(HWND child, const Control *c)
{
    int id = c->id;
    int amount = slider_value(id);
    SendMessageW(child,TBM_SETPOS,FALSE,amount);
    WCHAR value[32], label[100];
    if (id==VOLUME || id==LIMIT) volume_text(value,ARRAYSIZE(value),amount);
    else if ((id==TONE && mix.preset==FILTERED) || (id==TONE2 && mix.second==FILTERED))
        swprintf_s(value,ARRAYSIZE(value),L"%d Hz",(int)(filtered_cutoff(amount)+0.5));
    else swprintf_s(value,ARRAYSIZE(value),L"%d%%",amount);
    swprintf_s(label,ARRAYSIZE(label),L"%ls, %ls",c->name,value);
    set_label(child,label);
    HWND description = GetWindow(child,GW_HWNDPREV);
    if (description && !GetDlgCtrlID(description)) set_label(description,label);
    InvalidateRect(child,NULL,FALSE);
}

void refresh_slider(int id)
{
    if (id == BALANCE) { refresh_panel(); return; }
    HWND child = GetDlgItem(panel,id);
    const Control *c = lookup(id);
    if (child && c) update_slider(child,c);
    InvalidateRect(panel,NULL,FALSE);
}

void refresh_panel(void)
{
    for (size_t i=0; i<count; ++i) {
        const Control *c = &layout[i];
        int id = c->id;
        if (!id) continue;
        HWND child = GetDlgItem(panel,id);
        if (!child) continue;
        if ((id >= SOUNDS && id < SOUNDS+SOUND_COUNT) || (id>=TIMERS && id<TIMERS+4)) {
            WCHAR label[240];
            BOOL chosen = id == SOUNDS+mix.preset || id == TIMERS+timer_choice;
            swprintf_s(label,ARRAYSIZE(label),L"%ls%ls. %ls",c->name,chosen ? L", selected" : L"",
                       (unsigned)(id-SOUNDS)<SOUND_COUNT ? descriptions[id-SOUNDS] : L"Sleep timer");
            set_label(child,label);
        }
        if (id>=BETTER && id<=WORSE) {
            WCHAR label[85];
            swprintf_s(label,ARRAYSIZE(label),L"B compared with A, %ls",c->name);
            set_label(child,label);
        }
        if (id == TOGGLE) set_label(child,playing ? L"Stop sound" : L"Start sound");
        if (id == TONE || id == LESS_TONE || id == MORE_TONE)
            EnableWindow(child,!fixed_tone(mix.preset));
        if (id == TONE2) EnableWindow(child,!fixed_tone(mix.second));
        if (slider_id(id)) {
            SendMessageW(child,TBM_SETRANGE,FALSE,MAKELPARAM(id==LIMIT,slider_max(id)));
            update_slider(child,c);
        }
        if (id >= ROW && id < SLOT) {
            WCHAR value[96], label[160];
            row_value(id-ROW,value,ARRAYSIZE(value));
            swprintf_s(label,ARRAYSIZE(label),L"%ls, %ls",c->name,value);
            set_label(child,label);
        }
    }
    RedrawWindow(panel,NULL,NULL,RDW_INVALIDATE | RDW_ALLCHILDREN);
}

static void drop_fonts(void)
{
    for (int i = 0; i < FONT_COUNT; ++i) {
        if (fonts[i]) DeleteObject(fonts[i]);
        fonts[i] = NULL;
    }
}

static int control_y(const Control *c)
{
    if (c->y < 57) return c->y;
    if (c->id == TOGGLE || c->id == STOP) return panel_height-90;
    return c->y-scroll;
}

static void arrange(void)
{
    for (size_t i=0; i<count; ++i) {
        const Control *c = &layout[i];
        if (!c->id) continue;
        HWND child = GetDlgItem(panel,c->id);
        int y = control_y(c);
        MoveWindow(child,px(c->x),px(y),px(c->width),px(c->height),FALSE);
        if (c->y >= 57 && c->id != TOGGLE && c->id != STOP) {
            int top = max(0,57-y), bottom = min(c->height,panel_height-96-y);
            HRGN clip = NULL;
            if (top || bottom < c->height)
                clip = CreateRectRgn(0,px(top),px(c->width),px(max(top,bottom)));
            if (!SetWindowRgn(child,clip,FALSE) && clip) DeleteObject(clip);
        }
    }
    if (overflow) {
        SCROLLINFO si = {sizeof(si),SIF_ALL,0,overflow+panel_height-154,(UINT)(panel_height-153),scroll,0};
        SetScrollInfo(panel,SB_VERT,&si,TRUE);
    }
    RedrawWindow(panel,NULL,NULL,RDW_INVALIDATE | RDW_ALLCHILDREN);
}

static void scroll_to(int y)
{
    int next = min(overflow,max(0,y));
    if (next != scroll) {
        dismiss_tip();
        scroll = next;
        arrange();
    }
}

static void place_controls(HWND w, int dpi, const RECT *position)
{
    HMONITOR monitor = position ? MonitorFromRect(position,MONITOR_DEFAULTTONEAREST)
                                : MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = {0};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(monitor,&info);
    RECT work = info.rcWork;
    int width = work.right-work.left, available = work.bottom-work.top;
    RECT frame = {0};
    AdjustWindowRectExForDpi(&frame,STYLE,FALSE,0,dpi);
    int dw = frame.right-frame.left, dh = frame.bottom-frame.top;
    const int zoom[] = {100,125,150,200};
    int desired = page == MINI ? COMPACT : HEIGHT;
    int bar = GetSystemMetricsForDpi(SM_CXVSCROLL,dpi);
    int max_width = (width-dw-bar-8)*96/WIDTH;
    int max_height = (available-dh-8)*96/COMPACT;
    scale = max(48,min(MulDiv(dpi,zoom[prefs.zoom],100),min(max_width,max_height)));
    panel_height = min(desired,(available-dh-8)*96/scale);
    overflow = desired-panel_height;
    scroll = min(overflow,scroll);
    ShowScrollBar(w,SB_VERT,overflow>0);
    int ww = px(WIDTH)+dw+(overflow ? bar : 0), wh = px(panel_height)+dh;
    int x = position ? position->left : work.left+(width-ww)/2;
    int y = position ? position->top : work.top+(available-wh)/2;
    SetWindowPos(w,NULL,max(work.left,min(x,work.right-ww)),max(work.top,min(y,work.bottom-wh)),
                 ww,wh,SWP_NOZORDER | SWP_NOACTIVATE);

    drop_fonts();
    const int size[] = {17,19,15,25,19};
    _Static_assert(ARRAYSIZE(size)==FONT_COUNT,"Each font needs a size");
    for (int i = 0; i < FONT_COUNT; ++i) {
        fonts[i] = CreateFontW(-px(size[i]),0,0,0,i == SMALL ? FW_NORMAL : FW_SEMIBOLD,
                    FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    }
    for (size_t i=0; i<count; ++i) {
        const Control *c = &layout[i];
        if (!c->id) continue;
        HWND child = GetDlgItem(w,c->id);
        BOOL edit = c->id == NAME_FIELD;
        if (!child) {
            BOOL slider = slider_id(c->id);
            /* Windows takes the accessible name of an edit or trackbar
               from the static label immediately before it in tab order. */
            if (edit || slider)
                CreateWindowExW(0,L"STATIC",edit ? L"Profile name" : c->name,WS_CHILD | WS_VISIBLE,
                                0,0,0,0,w,NULL,instance,NULL);
            DWORD style = slider ? TBS_NOTICKS : edit ? ES_AUTOHSCROLL : BS_OWNERDRAW;
            child = CreateWindowExW(edit ? WS_EX_CLIENTEDGE : 0,
                    slider ? TRACKBAR_CLASSW : edit ? L"EDIT" : L"BUTTON",c->name,
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | style,0,0,0,0,
                    w,(HMENU)(INT_PTR)c->id,instance,NULL);
            if (c->id >= SOUNDS && c->id < SOUNDS+SOUND_COUNT) {
                SetWindowSubclass(child,sound_button_proc,1,0);
            } else if (slider) SetWindowSubclass(child,slider_proc,1,(DWORD_PTR)c);
            else if (edit) SendMessageW(child,EM_SETLIMITTEXT,NAME_LEN-1,0);
        }
        if (edit) SendMessageW(child,WM_SETFONT,(WPARAM)fonts[BODY],TRUE);
    }
    arrange();
    refresh_panel();
}

void visit(enum Page destination)
{
    if (!panel) return;
    dismiss_tip();
    if (comparing() && destination != RESULT && destination != COMPARE)
        leave_search();
    while (GetWindow(panel,GW_CHILD)) DestroyWindow(GetWindow(panel,GW_CHILD));
    page = destination;
    scroll = 0;
    make_layout();
    palette();
    RECT old;
    GetWindowRect(panel,&old);
    place_controls(panel,(int)GetDpiForWindow(panel),&old);
#ifndef QUIET_TEST
    SetFocus(GetDlgItem(panel,page==MAIN ? SOUNDS+mix.preset : layout[0].id));
#endif
}

static LRESULT CALLBACK panel_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CTLCOLORSTATIC:
        SetTextColor((HDC)wp,secondary);
        SetBkMode((HDC)wp,TRANSPARENT);
        SetDCBrushColor((HDC)wp,bg_color);
        return (LRESULT)GetStockObject(DC_BRUSH);
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp,ink_color);
        SetBkColor((HDC)wp,card_color);
        return (LRESULT)edit_brush;
    case WM_MOUSEWHEEL:
        scroll_to(scroll-GET_WHEEL_DELTA_WPARAM(wp)*60/WHEEL_DELTA);
        return 0;
    case WM_VSCROLL:
        switch (LOWORD(wp)) {
        case SB_LINEDOWN: scroll_to(scroll+32); break;
        case SB_LINEUP: scroll_to(scroll-32); break;
        case SB_PAGEDOWN: scroll_to(scroll+panel_height-180); break;
        case SB_PAGEUP: scroll_to(scroll-panel_height+180); break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: scroll_to(HIWORD(wp)); break;
        }
        return 0;
    case WM_SETTINGCHANGE: case WM_DISPLAYCHANGE:
        if (panel) { palette(); place_controls(w,(int)GetDpiForWindow(w),NULL); }
        return 0;
    case WM_CLOSE: DestroyWindow(w); return 0;
    case WM_MOVE: case WM_SHOWWINDOW: case WM_ENTERSIZEMOVE:
        dismiss_tip();
        break;
    case WM_ACTIVATE:
        if (LOWORD(wp)==WA_INACTIVE) dismiss_tip();
        break;
    case WM_SIZE:
        if (wp == SIZE_MINIMIZED) PostMessageW(w,WM_CLOSE,0,0);
        return 0;
    case WM_SYSCOMMAND:
        if ((wp & 0xfff0) == SC_MINIMIZE) { DestroyWindow(w); return 0; }
        break;
    case WM_SETFOCUS:
        if (panel) SetFocus(GetDlgItem(w,page==MAIN ? SOUNDS+mix.preset : layout[0].id));
        return 0;
    case WM_DPICHANGED:
        dismiss_tip();
        if (panel) place_controls(w,LOWORD(wp),(RECT *)lp);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w,&ps);
        backdrop(dc);
        EndPaint(w,&ps);
        return 0;
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp;
        const Control *c = lookup((int)d->CtlID);
        if (c) control(d->hDC,c,d->itemState & ODS_SELECTED,d->itemState & ODS_FOCUS);
        return TRUE;
    }
    case WM_COMMAND:
        dismiss_tip();
        if (LOWORD(wp) != NAME_FIELD && HIWORD(wp) == BN_CLICKED) command(LOWORD(wp));
        return 0;
    case WM_HSCROLL:
        if (lp) {
            int id = GetDlgCtrlID((HWND)lp);
            int value = (int)SendMessageW((HWND)lp,TBM_GETPOS,0,0);
            if (id==VOLUME) value = min(value,mix.level+increment());
            set_slider(id,value);
        }
        return 0;
    case WM_DESTROY:
        if (comparing()) leave_search();
        page = home();
        if (tip) DestroyWindow(tip);
        if (edit_brush) DeleteObject(edit_brush);
        edit_brush = NULL;
        hovered = NULL;
        keyboard_focus = FALSE;
        panel = NULL;
        drop_fonts();
        schedule_tick();
        return 0;
    }
    return DefWindowProcW(w,m,wp,lp);
}

BOOL register_panel(void)
{
    WNDCLASSW wc = {0};
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance,MAKEINTRESOURCEW(101));
    wc.lpszClassName = panel_class;
    wc.hCursor = LoadCursorW(NULL,IDC_ARROW);
    wc.lpfnWndProc = panel_proc;
    return RegisterClassW(&wc) != 0;
}

void show_panel(void)
{
    if (!panel) {
        INITCOMMONCONTROLSEX cc = {sizeof(cc),ICC_BAR_CLASSES};
        InitCommonControlsEx(&cc);
        panel = CreateWindowExW(0,panel_class,L"Drift",STYLE,CW_USEDEFAULT,CW_USEDEFAULT,
                               WIDTH,HEIGHT,NULL,NULL,instance,NULL);
        if (!panel) return;
        page = home();
        make_layout();
        palette();
        scroll = 0;
        place_controls(panel,(int)GetDpiForWindow(panel),NULL);
        schedule_tick();
    }
#ifndef QUIET_TEST
    ShowWindow(panel,SW_SHOWNORMAL);
    SetForegroundWindow(panel);
#endif
}

BOOL panel_key(const MSG *msg)
{
    if (msg->hwnd != panel && !IsChild(panel,msg->hwnd)) return FALSE;
    if (msg->message == WM_LBUTTONDOWN) keyboard_focus = FALSE;
    if (msg->message != WM_KEYDOWN) return FALSE;
    BOOL held = (msg->lParam & (1L << 30)) != 0;
    if (msg->wParam == VK_ESCAPE) {
        dismiss_tip();
        if (!held) {
            if (playing) stop_sound();
            else if (page > MINI) command(BACK);
            else DestroyWindow(panel);
        }
        return TRUE;
    }
    if (msg->wParam == VK_TAB) {
        keyboard_focus = TRUE;
        HWND next = GetNextDlgTabItem(panel,GetFocus(),GetKeyState(VK_SHIFT)<0);
        if (next) {
            const Control *c = lookup(GetDlgCtrlID(next));
            if (c && c->y >= 57 && c->id != TOGGLE && c->id != STOP && overflow) {
                if (c->y - scroll < 88) scroll_to(c->y-88);
                else if (c->y+c->height-scroll > panel_height-96)
                    scroll_to(c->y+c->height-panel_height+96);
            }
            SetFocus(next);
        }
        return TRUE;
    }
    int id = GetDlgCtrlID(msg->hwnd);
    if (msg->wParam == VK_RETURN && id == NAME_FIELD) return TRUE;
    if (msg->wParam == VK_RETURN && !slider_id(id)) {
        if (!held) SendMessageW(msg->hwnd,BM_CLICK,0,0);
        return TRUE;
    }
    return FALSE;
}

#ifdef QUIET_TEST
#include "panel_test.h"
#endif
