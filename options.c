/* Settings pages exist only while the controls are open. */
#include "app.h"
#include <string.h>

static const WCHAR *const titles[] = {
    L"Sound", L"Drift", L"Settings", L"Listening", L"Mixer", L"Profiles",
    L"Appearance", L"Shortcuts", L"Find My Sound", L"Edit profile", L"Compare", L"Your choice"
};
static const WCHAR *const modes[] = {L"Classic",L"Sensitive"};
static const WCHAR *const fades[] = {L"10 seconds",L"30 seconds",L"1 minute",L"5 minutes",L"15 minutes"};
static const WCHAR *const movements[] = {L"Still",L"Gentle",L"Natural",L"Deep"};
static const WCHAR *const themes[] = {L"Dark",L"True black",L"Muted sage"};
static const WCHAR *const brightness[] = {L"Bright",L"Soft",L"Dim"};
static const WCHAR *const sizes[] = {L"100%",L"125%",L"150%",L"200%"};
static const WCHAR *const delays[] = {L"Normal",L"Delayed",L"Off"};
static const WCHAR *const actions[] = {L"Play favorite",L"Volume down",L"Volume up",L"Stop"};
static const WCHAR *const combinations[] = {
    L"Solo", L"Brown + Rain   70 / 30", L"Fan + Pink   60 / 40",
    L"Ocean + Brown   75 / 25", L"Pink + Filtered   80 / 20"
};
static const WCHAR *const arrow_names[] = {L"Left",L"Up",L"Right",L"Down"};

static int slot;
static WCHAR slot_names[SLOTS][64], detail[96];
static BOOL replacing;

static struct {
    Mix original, a, b;
    int step, heard;
    BOOL active;
    WCHAR left[80], right[80];
} search;

const WCHAR *page_title(void)
{
    return titles[page];
}

static void row(int i, int y, const WCHAR *title)
{
    add_control(ROW+i,24,y,468,52,title);
}

static void action(int id, int y, const WCHAR *title)
{
    add_control(id,24,y,468,52,title);
}

static void slider(int id, int y, const WCHAR *title)
{
    add_control(id,24,y,468,44,title);
}

void build_page(void)
{
    switch (page) {
    case MENU:
        for (int i=LISTENING; i<=FIND; ++i)
            action(PAGE_LINK+i,68+(i-LISTENING)*63,titles[i]);
        add_label(24,448,460,L"Changes save on this computer.");
        break;
    case LISTENING:
        row(0,68,L"Listening mode");
        row(1,130,L"Sleep fade");
        row(2,192,L"Ocean movement");
        slider(LIMIT,292,L"Volume ceiling");
        slider(TRIM,387,L"Level for primary sound");
        add_label(24,448,468,L"100% keeps the sound at its original level.");
        break;
    case MIXER:
        row(0,68,L"Combination");
        row(1,130,L"Primary sound");
        row(2,192,L"Second sound");
        slider(BALANCE,292,L"Share of second sound");
        slider(TONE2,387,L"Second sound tone");
        add_label(24,448,468,L"Set the share to 0% to hear only the primary sound.");
        break;
    case PROFILES:
        for (int i=0; i<SLOTS; ++i) {
            const Profile *p = &prefs.profiles[i];
            swprintf_s(slot_names[i],64,L"%d   ·   %ls%ls",i+1,
                       p->name[0] ? p->name : L"Empty slot",prefs.favorite==i ? L"   ★" : L"");
            action(SLOT+i,68+i*63,slot_names[i]);
        }
        add_label(24,405,468,L"Pick a slot to save, load or rename a profile.");
        add_label(24,438,468,L"Loading keeps mute and never turns up the volume.");
        break;
    case PROFILE: {
        const Profile *p = &prefs.profiles[slot];
        add_label(24,68,468,L"Profile name");
        add_control(NAME_FIELD,24,106,468,38,p->name);
        action(SAVE,164,replacing ? L"Confirm replacement" : p->name[0] ? L"Replace with current settings" : L"Save current settings");
        if (p->name[0]) {
            action(LOAD_PROFILE,228,L"Load profile");
            action(RENAME,292,L"Rename");
            action(STAR,356,prefs.favorite==slot ? L"Remove favorite" : L"Make favorite");
            Mix m = {.preset=p->preset,.second=p->second,.balance=p->balance};
            WCHAR sound[64], level[12];
            sound_text(sound,ARRAYSIZE(sound),&m);
            volume_text(level,ARRAYSIZE(level),p->level);
            swprintf_s(detail,ARRAYSIZE(detail),L"%ls   ·   %ls   ·   %ls",sound,level,times[p->timer]);
            add_label(24,434,468,detail);
        }
        break;
    }
    case DISPLAY:
        row(0,68,L"Theme");
        row(1,130,L"Text brightness");
        row(2,192,L"Text size");
        row(3,254,L"Sound descriptions");
        row(4,316,L"Minimal player");
        add_label(24,402,468,L"Text scales to fit the width of your screen.");
        add_label(24,435,468,L"Use the wheel or Tab to reach offscreen controls.");
        break;
    case SHORTCUTS_PAGE:
        for (int i=0; i<SHORTCUTS; ++i) row(i,68+i*63,actions[i]);
        add_label(24,350,468,L"Choose a key to pair with Ctrl + Alt, or select Off.");
        add_label(24,383,468,L"Shortcuts work even when Drift is in the tray.");
        add_label(24,416,468,L"Play favorite needs a starred profile.");
        break;
    case FIND:
        add_label(24,86,468,L"Try two sounds at a time and keep the one you like.");
        add_label(24,132,468,L"Each preview starts only when you press Play.");
        add_label(24,178,468,L"Stop between previews. Take as long as you like.");
        add_label(24,224,468,L"The preview level is limited to 2%.");
        add_label(24,270,468,L"Your comparisons disappear when you leave.");
        action(PAGE_LINK+COMPARE,360,L"Begin comparison");
        break;
    case COMPARE:
        add_label(24,68,468,search.step<=6 ? L"Choose a sound" : search.step<=8 ? L"Choose a tone" : L"Choose Ocean movement");
        action(PREVIEW_A,108,search.left);
        action(PREVIEW_B,172,search.right);
        add_label(24,260,468,L"How did B feel compared with A?");
        add_control(BETTER,24,304,150,52,L"Better");
        add_control(SAME,183,304,150,52,L"Same");
        add_control(WORSE,342,304,150,52,L"Worse");
        action(CANCEL_SEARCH,398,L"Cancel");
        break;
    case RESULT:
        add_label(24,86,468,L"Your preferred sound");
        action(PREVIEW_A,138,search.left);
        action(KEEP,250,L"Keep and open profiles");
        action(CANCEL_SEARCH,316,L"Cancel");
        add_label(24,404,468,L"Choose a profile slot to save this choice.");
        break;
    default: break;
    }
}

static void key_text(int key, WCHAR *value, size_t size)
{
    if (!key) wcscpy_s(value,size,L"Off");
    else if (key>=VK_LEFT && key<=VK_DOWN)
        swprintf_s(value,size,L"Ctrl + Alt + %ls",arrow_names[key-VK_LEFT]);
    else {
        WCHAR letter[] = {(WCHAR)key,0};
        swprintf_s(value,size,L"Ctrl + Alt + %ls",letter);
    }
}

void row_value(int index, WCHAR *value, size_t size)
{
    const WCHAR *s = L"";
    switch (page) {
    case LISTENING:
        s = index==0 ? modes[mix.sensitive] : index==1 ? fades[fade_choice] : movements[mix.motion];
        break;
    case MIXER:
        s = index==0 ? (mix.balance ? L"Choose a blend" : L"Solo") :
            sounds[index==1 ? mix.preset : mix.second];
        break;
    case DISPLAY:
        switch (index) {
        case 0: s = themes[prefs.theme]; break;
        case 1: s = brightness[prefs.brightness]; break;
        case 2: s = sizes[prefs.zoom]; break;
        case 3: s = delays[prefs.tips]; break;
        case 4: s = prefs.minimal ? L"On" : L"Off"; break;
        }
        break;
    case SHORTCUTS_PAGE: key_text(prefs.keys[index],value,size); return;
    default: break;
    }
    wcscpy_s(value,size,s);
}

static int choose(int row_id, const WCHAR *const *names, int count, int selected)
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return -1;
    for (int i=0; i<count; ++i)
        AppendMenuW(menu,MF_STRING | (i==selected ? MF_CHECKED : 0),i+1,names[i]);
    RECT pos;
    GetWindowRect(GetDlgItem(panel,row_id),&pos);
    int result = (int)TrackPopupMenu(menu,TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTALIGN,
                                    pos.right,pos.bottom,0,panel,NULL);
    DestroyMenu(menu);
    return result-1;
}

static void choose_key(int index)
{
    const WCHAR *names[41] = {0};
    WCHAR labels[41][24];
    int keys[41] = {0}, n=1, selected=0;
    for (int k=VK_LEFT; k<=VK_DOWN; ++k) keys[n++]=k;
    for (int k='A'; k<='Z'; ++k) keys[n++]=k;
    for (int k='0'; k<='9'; ++k) keys[n++]=k;
    for (int i=0; i<n; ++i) {
        key_text(keys[i],labels[i],24);
        names[i] = labels[i];
        if (keys[i]==prefs.keys[index]) selected=i;
    }
    int pick = choose(ROW+index,names,n,selected);
    if (pick >= 0) change_shortcut(index,keys[pick]);
}

static void apply_choice(int index, int choice)
{
    if (choice < 0) return;
    switch (page) {
    case LISTENING:
        if (index == 0) {
            prefs.sensitive = mix.sensitive = choice;
            if (choice) mix.level = min(mix.level,4);
        } else if (index == 1) prefs.fade = fade_choice = choice;
        else prefs.motion = mix.motion = choice;
        break;
    case MIXER: {
        static const int pairs[][3] = {
            {BROWN,RAIN,30}, {FAN,PINK,40}, {OCEAN,BROWN,25}, {PINK,FILTERED,20}
        };
        if (index == 1) command(SOUNDS+choice);
        else if (index == 2) {
            mix.second = choice;
            if (!mix.balance) mix.balance = 25;
        } else if (!choice) mix.balance = 0;
        else {
            const int *pair = pairs[choice-1];
            mix.preset = pair[0];
            mix.second = pair[1];
            mix.balance = pair[2];
        }
        refresh_mix();
        return;
    }
    case DISPLAY:
        switch (index) {
        case 0: prefs.theme = choice; break;
        case 1: prefs.brightness = choice; break;
        case 2: prefs.zoom = choice; break;
        case 3: prefs.tips = choice; break;
        case 4: prefs.minimal = choice; break;
        }
        visit(DISPLAY);
        break;
    default: return;
    }
    preferences_changed();
}

static void pick_row(int index)
{
    static const WCHAR *const states[] = {L"Off",L"On"};
    int id = ROW+index;
    int value = -1;
    switch (page) {
    case LISTENING:
        if (index==0) value = choose(id,modes,2,mix.sensitive);
        if (index==1) value = choose(id,fades,5,fade_choice);
        if (index==2) value = choose(id,movements,4,mix.motion);
        break;
    case MIXER:
        if (index==0) value = choose(id,combinations,5,mix.balance ? -1 : 0);
        else value = choose(id,sounds,SOUND_COUNT,index==1 ? mix.preset : mix.second);
        break;
    case DISPLAY:
        switch (index) {
        case 0: value = choose(id,themes,3,prefs.theme); break;
        case 1: value = choose(id,brightness,3,prefs.brightness); break;
        case 2: value = choose(id,sizes,4,prefs.zoom); break;
        case 3: value = choose(id,delays,3,prefs.tips); break;
        case 4: value = choose(id,states,2,prefs.minimal); break;
        }
        break;
    case SHORTCUTS_PAGE: choose_key(index); return;
    default: return;
    }
    apply_choice(index,value);
}

static void edit_profile(BOOL rename)
{
    Profile *p = &prefs.profiles[slot];
    WCHAR name[NAME_LEN];
    GetDlgItemTextW(panel,NAME_FIELD,name,NAME_LEN);
    if (!name[wcsspn(name,L" \t")]) {
        notice = L"Enter a profile name first.";
        refresh_panel();
        return;
    }
    BOOL valid = WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,-1,NULL,0,NULL,NULL)>0;
    for (int i=0; name[i]; ++i) if (name[i]<L' ') valid=FALSE;
    if (!valid) {
        notice = L"Please use a shorter name without control characters.";
        refresh_panel();
        return;
    }
    if (!rename && p->name[0] && !replacing) {
        replacing = TRUE;
        visit(PROFILE);
        SetDlgItemTextW(panel,NAME_FIELD,name);
        return;
    }
    if (!rename) {
        *p = (Profile){mix.preset,mix.tone,mix.second,mix.tone2,mix.balance,
                       mix.motion,mix.level,timer_choice,fade_choice,{0}};
    }
    wcscpy_s(p->name,NAME_LEN,name);
    preferences_changed();
    visit(PROFILES);
}

static void describe(WCHAR *text, const WCHAR *letter, const Mix *m)
{
    swprintf_s(text,80,L"Play %ls    ·    %ls",letter,sounds[m->preset]);
    size_t n = wcslen(text);
    if (search.step == 7 || search.step == 8)
        swprintf_s(text+n,80-n,L"    ·    %d%% tone",m->tone);
    else if (search.step>=9 && m->preset==OCEAN)
        swprintf_s(text+n,80-n,L"    ·    %ls",movements[m->motion]);
}

static void next_comparison(void)
{
    ++search.step;
    if (search.step==7 && fixed_tone(search.a.preset)) search.step = 9;
    if (search.step==9 && search.a.preset!=OCEAN) search.step = 12;
    search.b = search.a;
    search.heard = 0;
    if (search.step<=6) search.b.preset = search.step;
    else if (search.step<=8) search.b.tone = search.step==7 ? 15 : 75;
    else if (search.step<=11) {
        const int motion[] = {0,1,3};
        search.b.motion = motion[search.step-9];
    }
    describe(search.left,search.step==12 ? L"result" : L"A",&search.a);
    describe(search.right,L"B",&search.b);
    visit(search.step==12 ? RESULT : COMPARE);
}

void leave_search(void)
{
    if (!search.active) return;
    stop_sound();
    int current = mix.level;
    mix = search.original;
    mix.level = min(current,mix.level);
    memset(&search,0,sizeof(search));
    refresh();
}

static void compare_command(int id)
{
    if (id == PREVIEW_A || id == PREVIEW_B) {
        if (playing) {
            notice = L"Stop the current preview first.";
            refresh_panel();
            return;
        }
        Mix choice = id==PREVIEW_A ? search.a : search.b;
        choice.level = min(mix.level,choice.level);
        if (!choice.level) {
            notice = L"Unmute before previewing.";
            refresh_panel();
            return;
        }
        if (!choice.trim[choice.preset]) {
            notice = L"This sound is at 0%. Check Listening settings.";
            refresh_panel();
            return;
        }
        preview(&choice);
        if (playing) search.heard |= id==PREVIEW_A ? 1 : 2;
    } else if (id == KEEP) {
        search.original = search.a;
        visit(PROFILES);
    } else if (id == CANCEL_SEARCH) visit(FIND);
    else if (id == BETTER || id == SAME || id == WORSE) {
        if (search.heard != 3) {
            notice = L"Play both options before choosing.";
            refresh_panel();
            return;
        }
        stop_sound();
        if (id == BETTER) search.a = search.b;
        next_comparison();
    }
}

void page_command(int id)
{
    if (id == BACK) {
        if (page == MENU) visit(home());
        else if (page == PROFILE) visit(PROFILES);
        else if (page == COMPARE || page == RESULT) visit(FIND);
        else visit(MENU);
    } else if (id == PAGE_LINK+COMPARE) {
        if (playing || !mix.level) {
            notice = playing ? L"Stop playback before comparing." : L"Set a low volume before comparing.";
            refresh_panel();
            return;
        }
        search.original = search.a = mix;
        search.a.preset = BROWN;
        search.a.balance = 0;
        search.a.tone = 40;
        search.a.motion = 2;
        search.a.level = min(4,mix.level);
        search.active = TRUE;
        next_comparison();
    } else if (id >= PAGE_LINK+LISTENING && id <= PAGE_LINK+FIND)
        visit((enum Page)(id-PAGE_LINK));
    else if (id>=ROW && id<ROW+5) pick_row(id-ROW);
    else if (id>=SLOT && id<SLOT+SLOTS) {
        slot = id-SLOT;
        replacing = FALSE;
        visit(PROFILE);
    } else if (id == SAVE || id == RENAME) edit_profile(id==RENAME);
    else if (id == LOAD_PROFILE) {
        load_profile(slot);
        visit(home());
    } else if (id == STAR) {
        prefs.favorite = prefs.favorite==slot ? -1 : slot;
        preferences_changed();
        visit(PROFILES);
    } else if (search.active) compare_command(id);
}

#ifdef QUIET_TEST
#include "options_test.h"
#endif
