#include "test.h"

BOOL options_checks(void)
{
    command(OPTIONS);
    command(PAGE_LINK+LISTENING);
    CHECK(page==LISTENING);
    apply_choice(0,0);
    CHECK(!mix.sensitive && mix.level==4);
    set_slider(LIMIT,200);
    set_slider(VOLUME,171);
    apply_choice(0,1);
    CHECK(mix.level==4);
    set_slider(LIMIT,2);
    CHECK(mix.level==2);
    set_slider(LIMIT,40);
    CHECK(mix.level==2);
    set_slider(VOLUME,4);
    for (int i=0;i<4;++i) {
        apply_choice(2,i);
        CHECK(mix.motion==i);
    }
    command(BACK);
    command(PAGE_LINK+MIXER);
    for (int i=1;i<=4;++i) {
        apply_choice(0,i);
        CHECK(mix.balance>0 && mix.preset!=mix.second);
    }
    apply_choice(0,0);
    CHECK(!mix.balance);
    apply_choice(1,FAN);
    apply_choice(2,OCEAN);
    set_slider(TONE2,77);
    set_slider(BALANCE,30);
    CHECK(mix.preset==FAN && mix.second==OCEAN && mix.tone2==77 && mix.balance==30);

    command(BACK);
    command(PAGE_LINK+PROFILES);
    for (int i=0;i<SLOTS;++i) {
        command(SLOT+i);
        CHECK(page==PROFILE);
        SetDlgItemTextW(panel,NAME_FIELD,L"bad\tname");
        command(SAVE);
        CHECK(page==PROFILE && !prefs.profiles[i].name[0]);
        SetDlgItemTextW(panel,NAME_FIELD,L"Quiet — 夜");
        command(SAVE);
        CHECK(page==PROFILES && !wcscmp(prefs.profiles[i].name,L"Quiet — 夜"));
        command(SLOT+i);
        SetDlgItemTextW(panel,NAME_FIELD,L"Renamed");
        command(RENAME);
        CHECK(!wcscmp(prefs.profiles[i].name,L"Renamed"));
        command(SLOT+i);
        command(STAR);
        CHECK(prefs.favorite==i);
    }
    command(SLOT);
    command(SAVE);
    CHECK(replacing && page==PROFILE);
    command(SAVE);
    CHECK(page==PROFILES);
    command(SLOT);
    command(LOAD_PROFILE);
    CHECK(!playing && page==MAIN && mix.tone2==77 && mix.balance==30);
    command(OPTIONS);
    command(PAGE_LINK+DISPLAY);
    for (int i=0;i<3;++i) {
        apply_choice(0,i);
        apply_choice(1,i);
        apply_choice(3,i);
    }
    apply_choice(4,1);
    command(BACK);
    command(BACK);
    CHECK(page==MINI);
    command(OPTIONS);
    command(PAGE_LINK+DISPLAY);
    apply_choice(4,0);
    command(BACK);
    command(PAGE_LINK+FIND);
    command(PAGE_LINK+COMPARE);
    CHECK(!playing && page==COMPARE);
    command(START);
    CHECK(!playing);
    command(LOUDER);
    CHECK(mix.level<=4);
    command(BETTER);
    CHECK(search.step==1 && !playing);
    command(PREVIEW_A);
    CHECK(playing && mix.level<=4);
    command(LOUDER);
    CHECK(mix.level<=4);
    command(CANCEL_SEARCH);
    CHECK(!playing && page==FIND && settled() && mix.preset==FAN);
    command(PAGE_LINK+COMPARE);
    for (int i=1;i<=11;++i) {
        CHECK(search.step==i && page==COMPARE && !playing);
        command(PREVIEW_A);
        CHECK(playing && mix.level<=4);
        command(STOP);
        CHECK(settled());
        command(PREVIEW_B);
        CHECK(playing && mix.level<=4);
        command(i==2 ? BETTER : i%2 ? SAME : WORSE);
        CHECK(!playing && settled());
    }
    CHECK(page==RESULT);
    command(PREVIEW_A);
    CHECK(playing && mix.preset==OCEAN);
    command(KEEP);
    CHECK(!playing && settled() && page==PROFILES && !search.active && !search.heard);
    command(BACK);
    command(BACK);
    return TRUE;
}
