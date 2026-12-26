/* Offscreen renders, layout and keyboard checks. */
#include <stdio.h>
#include "test.h"

static BOOL picture(const WCHAR *file)
{
    HDC dc = CreateCompatibleDC(NULL);
    BITMAPINFO b = {0};
    int width = px(WIDTH), height = px(panel_height);
    DWORD length = (DWORD)(width*height*4);
    b.bmiHeader.biWidth = width;
    b.bmiHeader.biHeight = -height;
    b.bmiHeader.biPlanes = 1;
    b.bmiHeader.biBitCount = 32;
    b.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    void *pixels;
    HBITMAP map = CreateDIBSection(dc,&b,DIB_RGB_COLORS,&pixels,NULL,0);
    if (!map) { DeleteDC(dc); return FALSE; }
    HGDIOBJ old = SelectObject(dc,map);
    backdrop(dc);
    for (size_t i=0; i<count; ++i) {
        const Control *c = &layout[i];
        if (!c->id) continue;
        int saved = SaveDC(dc);
        if (c->y >= 57 && c->id!=TOGGLE && c->id!=STOP)
            IntersectClipRect(dc,0,px(57),width,px(panel_height-96));
        SetViewportOrgEx(dc,px(c->x),px(control_y(c)),NULL);
        if (c->id == NAME_FIELD) SendDlgItemMessageW(panel,c->id,WM_PRINTCLIENT,(WPARAM)dc,PRF_CLIENT);
        else control(dc,c,FALSE,FALSE);
        RestoreDC(dc,saved);
    }
    if (tip_index >= 0 && tip) {
        RECT rect;
        GetWindowRect(tip,&rect);
        MapWindowPoints(NULL,panel,(POINT *)&rect,2);
        SetViewportOrgEx(dc,rect.left,rect.top,NULL);
        GetClientRect(tip,&rect);
        paint_tip(dc,rect,tip_index);
    }
    GdiFlush();
    BITMAPFILEHEADER header = {0};
    header.bfType = 0x4d42;
    header.bfOffBits = sizeof(header)+sizeof(BITMAPINFOHEADER);
    header.bfSize = header.bfOffBits+length;
    FILE *f = NULL;
    BOOL ok = !_wfopen_s(&f,file,L"wb") && f;
    if (ok) {
        ok = fwrite(&header,sizeof(header),1,f)==1 &&
             fwrite(&b.bmiHeader,sizeof(b.bmiHeader),1,f)==1 &&
             fwrite(pixels,length,1,f)==1;
        fclose(f);
    }
    SelectObject(dc,old);
    DeleteObject(map);
    DeleteDC(dc);
    return ok;
}

static BOOL height_valid(void)
{
    const Control *stop = lookup(TOGGLE);
    return stop && control_y(stop)>=57 && control_y(stop)+stop->height<=panel_height;
}

BOOL panel_checks(void)
{
    CHECK(panel && !playing && page==MAIN);
    for (size_t i=0; i<count; ++i) CHECK(GetDlgItem(panel,layout[i].id));
    place_controls(panel,96,NULL);
    CHECK(picture(L"build\\idle.bmp"));
    CHECK(!tip && tip_index<0);
    set_colors(TRUE);
    CHECK(bg_color==GetSysColor(COLOR_WINDOW) && ink_color==GetSysColor(COLOR_WINDOWTEXT));
    CHECK(mint==GetSysColor(COLOR_HIGHLIGHT) && dark==GetSysColor(COLOR_HIGHLIGHTTEXT));
    palette();
    MSG tab = {0};
    tab.message=WM_KEYDOWN;
    tab.hwnd=GetDlgItem(panel,SOUNDS+BROWN);
    tab.wParam=VK_TAB;
    CHECK(panel_key(&tab) && keyboard_focus && !playing);
    keyboard_focus=FALSE;
    for (int p=0; p<SOUND_COUNT; ++p) {
        HWND card = GetDlgItem(panel,SOUNDS+p);
        WCHAR accessible[256];
        CHECK(GetWindowTextW(card,accessible,ARRAYSIZE(accessible))>0);
        CHECK(wcsstr(accessible,sounds[p]) && wcsstr(accessible,descriptions[p]));
        int before = mix.preset;
        hovered = card;
        SendMessageW(card,WM_MOUSEHOVER,0,0);
        CHECK(tip && tip_index==p && mix.preset==before && !playing);
        CHECK(SendMessageW(tip,WM_NCHITTEST,0,0)==HTTRANSPARENT);
        if (p==BROWN) CHECK(picture(L"build\\hover.bmp"));
        SendMessageW(card,WM_MOUSELEAVE,0,0);
        CHECK(!hovered && tip_index<0);
        SendMessageW(card,BM_CLICK,0,0);
        CHECK(mix.preset==p && !playing);
        CHECK(IsWindowEnabled(GetDlgItem(panel,TONE))==!fixed_tone(p));
        if (fixed_tone(p)) {
            command(MORE_TONE);
            CHECK(mix.tone==40);
        }
    }
    keyboard_focus=TRUE;
    HWND card = GetDlgItem(panel,SOUNDS+PINK);
    SendMessageW(card,WM_SETFOCUS,0,0);
    CHECK(tip_index==PINK && !playing && mix.preset==FILTERED);
    SendMessageW(card,WM_KILLFOCUS,0,0);
    CHECK(tip_index<0);
    prefs.tips=2;
    show_tip(card);
    CHECK(tip_index<0);
    prefs.tips=0;
    keyboard_focus=FALSE;

    HWND slider = GetDlgItem(panel,VOLUME);
    SendMessageW(slider,WM_LBUTTONDOWN,0,MAKELPARAM(px(320),px(22)));
    SendMessageW(slider,WM_LBUTTONUP,0,0);
    CHECK(mix.level==5);
    SendMessageW(slider,WM_KEYDOWN,VK_END,0);
    SendMessageW(slider,WM_KEYDOWN,VK_END,1L<<30);
    CHECK(mix.level==6);
    WCHAR name[80];
    GetWindowTextW(slider,name,ARRAYSIZE(name));
    CHECK(wcsstr(name,L"3%"));
    SendMessageW(slider,WM_KEYDOWN,VK_HOME,0);
    CHECK(!mix.level);
    SendMessageW(slider,WM_LBUTTONDOWN,0,MAKELPARAM(px(12),px(22)));
    SendMessageW(slider,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(px(344),px(22)));
    SendMessageW(slider,WM_LBUTTONUP,0,0);
    CHECK(mix.level==prefs.ceiling);
    set_slider(VOLUME,4);
    command(SOUNDS+BROWN);
    command(OPTIONS);
    CHECK(page==MENU && picture(L"build\\settings.bmp"));
    command(PAGE_LINK+MIXER);
    CHECK(page==MIXER && picture(L"build\\mixer.bmp"));
    visit(MINI);
    CHECK(picture(L"build\\mini.bmp"));
    visit(MAIN);
    for (int theme=0; theme<3; ++theme) {
        prefs.theme=theme;
        palette();
        for (int zoom=0; zoom<4; ++zoom) {
            prefs.zoom=zoom;
            for (int dpi=96; dpi<=192; dpi+=24) {
                place_controls(panel,dpi,NULL);
                CHECK(height_valid());
                scroll_to(overflow);
                CHECK(scroll==overflow && height_valid());
                scroll_to(0);
                if (dpi==96 && theme==2 && zoom==1) CHECK(picture(L"build\\sage.bmp"));
            }
        }
    }
    prefs.theme = prefs.zoom = 0;
    visit(MAIN);
    return TRUE;
}
