#include <map>
#include <memory>
#include <string>
#include "pad_capture.h"
#define SetPadState CaptureTestPad
#include "../src/plugin.cpp"
#undef SetPadState
#include "../src/input_continuity.h" // standalone historical observer test, not part of the DLL
static int failures=0;
#define CHECK(x) do {if(!(x)){printf("FAIL %d: %s\n",__LINE__,#x);++failures;}}while(false)
int main() {
    edf6vr::GestureHold hold{};
    for(unsigned t=0;t<3000;t+=10) CHECK(!hold.Step(true,t));
    CHECK(hold.Step(true,3000));CHECK(!hold.Step(true,3010));
    CHECK(!hold.Step(false,3020));CHECK(!hold.Step(true,3030));
    CHECK(!hold.Step(true,7000)); // pause/tracking gap cannot complete a hold
    for(unsigned t=7010;t<10000;t+=10) CHECK(!hold.Step(true,t));
    CHECK(hold.Step(true,10000));CHECK(!hold.Step(true,10)); // reset clock
    hold={};CHECK(!hold.Step(true,100));CHECK(hold.Pulse(100));
    CHECK(!hold.Pulse(179));CHECK(hold.Pulse(180));
    CHECK(!hold.Step(false,221));CHECK(!hold.Pulse(500));
    CHECK(!hold.Step(true,600));CHECK(hold.Pulse(600));
    CHECK(!hold.Step(true,900));CHECK(hold.start==900); // gap restarts feedback too
    CHECK(hold.Pulse(900));
    for(unsigned t=910;t<3900;t+=10)hold.Step(true,t);
    CHECK(hold.Step(true,3900));CHECK(!hold.Pulse(3900));
    const float head[]={5,1.6f,8},other[]={4,1,8};
    const float beside[]={5,1.6f,8.18f}; // yaw=90, right=(-cos yaw,0,sin yaw)
    const float inFront[]={5.18f,1.6f,8};
    CHECK(edf6vr::NearTemple(head,beside,1.5707963f,.18f,0,0,.15f,.05f));
    CHECK(!edf6vr::NearTemple(head,inFront,1.5707963f,.18f,0,0,.15f,.05f));
    CHECK(!edf6vr::NearTemple(nullptr,beside,0,.18f,0,0,.15f,.05f));
    // The cached gameplay head is deliberately wrong. A menu has no soldier
    // updates; BuildPad must use the fresh explicit pose and retain Start/Back.
    g_lastHeadXr={100,100,100};g_lastHeadYaw=0;
    g_vrEnabled=false;g_fpsEnabled=false;g_padMode=1;
    edf6vr::ControllerState c{};c.present[1]=true;c.present[0]=false;
    c.stickClick[0]=c.stickClick[1]=true;c.stick[1][1]=1;c.trigger[1]=1;
    g_padSeenButtons=0;
    BuildPad(c,true,head,beside,other,1.5707963f,false);
    CHECK(g_gestureOn);
    CHECK((g_padSeenButtons&(kPadStart|kPadBack|kPadUp))==(kPadStart|kPadBack|kPadUp));
    CHECK(!(g_padSeenButtons&(kPadY|kPadLeftThumb|kPadRightThumb)));
    CHECK(g_padSeenRight==255); // gesture never interrupts held firing trigger
    g_padSeenButtons=0;
    BuildPad(c,false,head,beside,other,1.5707963f,false);
    CHECK(!g_gestureOn);CHECK((g_padSeenButtons&kPadY)!=0);
    // A tracked left hand can request height reset without a tracked right hand.
    g_vrEnabled=true;g_fpsEnabled=true;c.present[0]=true;c.stick[0][1]=1;
    const auto now=GetTickCount64();
    g_heightHold={now-3001,now,true,false};
    BuildPad(c,false,head,other,beside,1.5707963f,true);
    CHECK(g_heightResetRequested.exchange(false));
    CHECK(edf6vr::capturedTestPad.leftY>30000); // height hold/reset never consumes walking
    BuildPad(c,false,head,other,beside,1.5707963f,true);
    CHECK(!g_heightResetRequested.load()); // one shot until release
    c.stick[0][1]=0;BuildPad(c,false,head,other,beside,1.5707963f,true);
    CHECK(!g_heightHold.active);
    // The placement adjust starts only from the VR setting's rows (no temple hold
    // since 2026-12-06): beside the temple with the stick held, nothing happens.
    g_adjust=Adjusting::Off;g_adjustRequest=0;
    c.stick[0][0]=1;
    for(int i=0;i<5;++i) CHECK(!Adjusting(c));
    CHECK(g_adjust==Adjusting::Off);
    BuildPad(c,false,head,other,beside,1.5707963f,true);
    CHECK(g_adjust==Adjusting::Off && edf6vr::capturedTestPad.leftX>30000);
    c.stick[0][0]=0;
    {
        // The weapon row: on at once, and nothing is read while the A that chose
        // the row (right A, "keep it") or anything else is still down.
        QueryPerformanceFrequency(&g_frequency);                                       // Now() is 0 until the DLL sets this
        edf6vr::ControllerState a{};a.present[0]=a.present[1]=true;a.lower[1]=true;a.stick[0][1]=1;
        const float aheadWas=g_weaponAhead,yawWas=g_weaponYaw;
        g_adjustRequest=kAdjustWeapon;
        CHECK(Adjusting(a) && g_adjust==Adjusting::Active && !g_handAdjust && g_adjustWaiting && !g_adjustRequest.load());
        g_adjustSince=Now()-0.05;
        CHECK(Adjusting(a) && g_adjust==Adjusting::Active && g_weaponAhead==aheadWas);   // still waiting
        a.lower[1]=false;
        CHECK(Adjusting(a) && g_adjustWaiting);                                        // the stick is still forward
        a.stick[0][1]=0;
        CHECK(Adjusting(a) && !g_adjustWaiting);
        a.stick[0][1]=1;g_adjustSince=Now()-0.05;
        CHECK(Adjusting(a) && g_weaponAhead>aheadWas);
        a.stick[0][1]=0;
        BuildPad(a,false,head,other,beside,1.5707963f,true);
        CHECK(g_adjust==Adjusting::Active);                                            // editing owns the pad
        // Either stick pressed in: the starting position, once a press; the press moves nothing.
        g_weaponYaw=0.5f;a.stickClick[0]=true;a.stick[1][0]=1;g_adjustSince=Now()-0.05;
        CHECK(Adjusting(a) && std::fabs(g_weaponYaw-kWeaponYawDefault*3.14159265f/180.0f)<1e-5f && g_weaponAhead==kWeaponAheadDefault);
        g_weaponYaw=0.25f;g_adjustSince=Now()-0.05;
        CHECK(Adjusting(a) && g_weaponYaw==0.25f);                                     // held: not again, not turned
        a.stickClick[0]=false;a.stick[1][0]=0;CHECK(Adjusting(a));                     // let go
        a.stickClick[1]=true;
        CHECK(Adjusting(a) && std::fabs(g_weaponYaw-kWeaponYawDefault*3.14159265f/180.0f)<1e-5f);   // the other stick too
        a.stickClick[1]=false;
        // B on either hand, or left A (the game's B), puts it back.
        for(int way=0;way<3;++way) {
            if(way) { g_adjustRequest=kAdjustWeapon;CHECK(Adjusting(a) && g_adjustWaiting);CHECK(Adjusting(a) && !g_adjustWaiting); }
            g_weaponAhead=0.4f;
            (way==0?a.upper[1]:way==1?a.upper[0]:a.lower[0])=true;
            CHECK(Adjusting(a) && g_adjust==Adjusting::Off && g_weaponAhead==aheadWas && g_weaponYaw==yawWas);
            a.upper[0]=a.upper[1]=a.lower[0]=false;
            CHECK(!Adjusting(a));
        }
        // The hand row: right A keeps it, in the INI's [VR] (no controller kind here).
        wchar_t temp[MAX_PATH]{};GetTempPathW(MAX_PATH,temp);
        wchar_t iniWas[MAX_PATH]{};wcscpy_s(iniWas,g_iniPath);
        swprintf_s(g_iniPath,L"%lsedf6vr_adjust_test_%lu.ini",temp,GetCurrentProcessId());
        const auto trimWas=g_handTrim;
        g_adjustRequest=kAdjustHand;
        CHECK(Adjusting(a) && g_handAdjust);CHECK(Adjusting(a) && !g_adjustWaiting);
        a.stick[0][0]=1;g_adjustSince=Now()-0.05;CHECK(Adjusting(a) && g_handTrim.right>trimWas.right);
        a.stick[0][0]=0;a.lower[1]=true;
        CHECK(Adjusting(a) && g_adjust==Adjusting::Off);
        CHECK(std::fabs(ReadFloat(g_iniPath,L"HandRightMetres",-9.0f,-1.0f,1.0f,L"VR")-g_handTrim.right)<0.001f);
        a.lower[1]=false;
        // A hand reset goes to the measured default, not to the controller's own pose.
        g_adjustRequest=kAdjustHand;CHECK(Adjusting(a));CHECK(Adjusting(a) && !g_adjustWaiting);
        a.stickClick[1]=true;CHECK(Adjusting(a) && g_handTrim.right==edf6vr::HandTrim{}.right && g_handTrim.yawDegrees==edf6vr::HandTrim{}.yawDegrees);
        a.stickClick[1]=false;a.upper[0]=true;CHECK(Adjusting(a) && g_adjust==Adjusting::Off);   // cancelled: back to before
        CHECK(std::fabs(g_handTrim.right-ReadFloat(g_iniPath,L"HandRightMetres",-9.0f,-1.0f,1.0f,L"VR"))<0.001f);
        // The reset row: the placement keys go (a test exe has no shipped defaults to merge back,
        // so the built-in ones are read), the weapon and the hand both, at once.
        RememberIn(L"VR",L"WeaponAheadMetres",0.3f);RememberIn(L"VR",L"WeaponYawDegrees",20.0f);RememberIn(L"VR",L"HandRightMetres",0.2f);
        RememberIn(L"VR",L"TwoHandAheadMetres",0.3f);
        g_weaponAhead=0.3f;g_handTrim.right=0.2f;
        ResetPlacementToDefaults();
        wchar_t left[16]{};
        CHECK(!GetPrivateProfileStringW(L"VR",L"WeaponAheadMetres",L"",left,16,g_iniPath) && !GetPrivateProfileStringW(L"VR",L"HandRightMetres",L"",left,16,g_iniPath));
        CHECK(GetPrivateProfileStringW(L"VR",L"TwoHandAheadMetres",L"",left,16,g_iniPath) && !wcscmp(left,L"0.3000"));   // nothing else
        CHECK(g_weaponAhead==0 && std::fabs(g_weaponYaw-kWeaponYawDefault*3.14159265f/180.0f)<1e-5f);
        CHECK(g_handTrim.right==edf6vr::HandTrim{}.right && g_handTrim.rollDegrees==edf6vr::HandTrim{}.rollDegrees);
        DeleteFileW(g_iniPath);wcscpy_s(g_iniPath,iniWas);g_handTrim=trimWas;
        g_adjustRequest=0;g_adjust=Adjusting::Off;
    }
    edf6vr::InputContinuity trace{};edf6vr::PadState pad{};pad.rightTrigger=255;
    for(unsigned t=0;t<1000;t+=10)trace.Observe(pad,true,t);
    CHECK(trace.channels[1].rises==1 && trace.channels[1].falls==0);
    pad.rightTrigger=0;trace.Observe(pad,true,1000);
    pad.rightTrigger=255;trace.Observe(pad,true,1020);
    CHECK(trace.channels[1].shortGaps==1 && trace.channels[1].rises==2);
    pad.rightTrigger=0;trace.Observe(pad,false,1030);
    pad.rightTrigger=255;trace.Observe(pad,true,1300);
    CHECK(trace.channels[1].shortGaps==1 && trace.absentHands==1 && trace.maxGap==270);
    // The turning stick's up/down buttons (stick_buttons.h): pressed only within
    // 40 degrees of straight up or 37 of straight down, held until the stick comes back.
    {
        const float edge=0.6f,angle=40.0f,down=37.0f;
        auto at=[](float degreesFromUp,float push,float& x,float& y) {
            x=push*std::sin(degreesFromUp*0.01745329f); y=push*std::cos(degreesFromUp*0.01745329f);
        };
        float x=0,y=0;
        edf6vr::StickButtons s{};
        at(0,1,x,y);   edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(s.up && !s.down);
        s={}; at(180,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(!s.up && s.down);
        // A full turn pushed 45 or 50 degrees off vertical pressed Y before (y 0.71, 0.64 > 0.6): not now.
        for(float off:{45.0f,50.0f,90.0f,130.0f,135.0f}) {
            s={}; at(off,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(!s.up && !s.down);
            s={}; at(-off,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(!s.up && !s.down);
        }
        // Inside the cone, both sides, and not before the edge.
        s={}; at(35,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(s.up);
        s={}; at(-35,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(s.up);
        s={}; at(145,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(s.down);
        s={}; at(180-36,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(s.down);
        s={}; at(180+36,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(s.down);
        s={}; at(180-38,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(!s.down);   // down: 37 degrees
        s={}; at(180+38,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(!s.down);
        s={}; at(38,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(s.up);           // up keeps 40
        s={}; at(0,0.55f,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(!s.up);
        // Held: rolling over into a turn keeps it until the stick is back under 0.45.
        s={}; at(0,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(s.up);
        at(60,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(s.up);       // y 0.5
        at(70,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(!s.up);      // y 0.34
        at(60,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(!s.up);      // not pressed again from the side
        // Straight through the middle: up lets go, down presses.
        s={}; at(0,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down);
        at(180,1,x,y); edf6vr::UpdateStickButtons(s,x,y,edge,angle,down); CHECK(!s.up && s.down);
        // A stick that is not a number presses nothing.
        edf6vr::UpdateStickButtons(s,std::nanf(""),1,edge,angle,down); CHECK(!s.up && !s.down);
    }
    {
        // Snap turning (snap_turn.h): one step a sideways push past 0.6, none
        // again until the stick is back under 0.3; nothing near upright, where
        // the stick's buttons are; and after a gap a push already held waits.
        using edf6vr::UpdateSnapTurn;
        edf6vr::SnapTurn s{};
        unsigned long long t=1000;
        CHECK(UpdateSnapTurn(s,0,0,t)==0);                                   // the first tick only looks
        CHECK(UpdateSnapTurn(s,0.5f,0,t+=10)==0);                            // not far enough
        CHECK(UpdateSnapTurn(s,0.9f,0,t+=10)==1);                            // right
        for(int i=0;i<50;++i) CHECK(UpdateSnapTurn(s,1.0f,0,t+=10)==0);       // held: one step only
        CHECK(UpdateSnapTurn(s,0.4f,0,t+=10)==0 && s.held);                  // not back far enough
        CHECK(UpdateSnapTurn(s,0.9f,0,t+=10)==0);
        CHECK(UpdateSnapTurn(s,0.2f,0,t+=10)==0 && !s.held);                 // let go
        CHECK(UpdateSnapTurn(s,-0.9f,0.3f,t+=10)==-1);                       // left, a little up
        CHECK(UpdateSnapTurn(s,0.1f,0,t+=10)==0);
        CHECK(UpdateSnapTurn(s,-0.9f,0,t+=10)==-1);                          // a fresh push turns again
        s={}; t=5000; UpdateSnapTurn(s,0,0,t);
        CHECK(UpdateSnapTurn(s,0.9f,0,t+=10)==1);
        CHECK(UpdateSnapTurn(s,-0.9f,0,t+=10)==0);                           // through the middle in one tick: held until it rests
        // Near upright (the Y and L3 buttons): no turn, at any push.
        s={}; t=9000; UpdateSnapTurn(s,0,0,t);
        CHECK(UpdateSnapTurn(s,0.65f,0.76f,t+=10)==0);                       // 40 degrees off up
        CHECK(UpdateSnapTurn(s,0.7f,-0.71f,t+=10)==0);                       // 45 degrees and a hair, off down
        CHECK(UpdateSnapTurn(s,0.0f,0.0f,t+=10)==0);
        CHECK(UpdateSnapTurn(s,0.71f,0.70f,t+=10)==1);                       // just nearer level
        // A gap (a seat, a menu): a stick still held over does not turn on return.
        CHECK(UpdateSnapTurn(s,0.9f,0,t+=1000)==0 && s.held);
        CHECK(UpdateSnapTurn(s,0.9f,0,t+=10)==0);
        CHECK(UpdateSnapTurn(s,0,0,t+=10)==0);
        CHECK(UpdateSnapTurn(s,-0.9f,0,t+=10)==-1);
        // Centred after a gap: the next push turns at once.
        CHECK(UpdateSnapTurn(s,0,0,t+=1000)==0 && !s.held);
        CHECK(UpdateSnapTurn(s,0.9f,0,t+=10)==1);
        // Not a number: no turn, and held until the stick reads centred again.
        CHECK(UpdateSnapTurn(s,0,0,t+=10)==0);
        CHECK(UpdateSnapTurn(s,std::nanf(""),0,t+=10)==0 && s.held);
        CHECK(UpdateSnapTurn(s,0.9f,0,t+=10)==0);
        // The clock going backwards counts as a gap.
        CHECK(UpdateSnapTurn(s,0,0,t-=500)==0 && !s.held);
    }
    {
        // The Start menu's "VR setting" rows (vr_menu_items.h): the state the INI
        // is in, the state a press goes to, and what the row shows.
        using namespace edf6vr;
        static_assert(kVrMenuItemCount==21,"the rows of the VR setting menu");
        // The first two start the placement adjust (a press closes the menus); the third puts both back
        // to the shipped values. No setting, no INI key.
        for(int i=0;i<3;++i) {
            const auto& action=kVrMenuItems[i];
            CHECK(action.kind==VrMenuKind::Action && !action.section && action.count==1);
            CHECK(VrMenuStateOf(action,nullptr,nullptr)==0 && VrMenuNext(action,0,nullptr)==0);
            CHECK(!wcscmp(VrMenuLabel(action,0,true,L""),i<2?L"押すと開始（A決定・Bキャンセル）":L"押すとリセット"));
        }
        CHECK(!wcscmp(kVrMenuItems[0].key,L"AdjustWeapon") && !wcscmp(kVrMenuItems[1].key,L"AdjustHand")
              && !wcscmp(kVrMenuItems[2].key,L"ResetPlacement"));
        const auto& scope=kVrMenuItems[3];
        CHECK(VrMenuStateOf(scope,L"1",nullptr)==0 && VrMenuNext(scope,0,L"1")==1);                          // Native -> Digital
        CHECK(!wcscmp(scope.states[VrMenuNext(scope,VrMenuStateOf(scope,L"2",nullptr),L"2")].value,L"0"));   // Digital -> Off
        CHECK(!wcscmp(scope.states[VrMenuNext(scope,VrMenuStateOf(scope,L"0",nullptr),L"0")].value,L"1"));   // Off -> Native
        const auto& strike=kVrMenuItems[4];
        CHECK(!wcscmp(strike.key,L"AirStrikeCamera"));
        CHECK(VrMenuStateOf(strike,L"0",nullptr)==0 && VrMenuNext(strike,0,L"0")==1 && VrMenuNext(strike,1,L"1")==0);
        CHECK(VrMenuStateOf(strike,L"2",nullptr)==2 && VrMenuNext(strike,2,L"2")==0);   // the hand-set level horizon: shown, a press leaves it
        CHECK(!wcscmp(VrMenuLabel(strike,0,true,L"0"),L"2D表示（軽い）") && !wcscmp(VrMenuLabel(strike,1,false,L"1"),L"VR (lower FPS)"));
        const auto& leaf=kVrMenuItems[5];
        CHECK(!wcscmp(leaf.key,L"OcclusionLeafOnly") && VrMenuStateOf(leaf,leaf.fallback,nullptr)==0);   // on unless switched off
        const auto& stick=kVrMenuItems[6];
        CHECK(VrMenuStateOf(stick,L"1",nullptr)==0 && VrMenuStateOf(stick,L"0",nullptr)==1 && VrMenuStateOf(stick,L"7",nullptr)==0);
        CHECK(!wcscmp(stick.states[VrMenuNext(stick,0,L"1")].value,L"0") && !wcscmp(stick.states[VrMenuNext(stick,1,L"0")].value,L"1"));
        const auto& snap=kVrMenuItems[7];   // snap_turn.h: off, then 45 degrees a press, from 180 back to off
        CHECK(!wcscmp(snap.key,L"SnapTurn") && VrMenuStateOf(snap,snap.fallback,nullptr)==0 && snap.cycle==5);
        CHECK(VrMenuNext(snap,0,L"0")==1 && !wcscmp(snap.states[1].value,L"45") && !wcscmp(snap.states[4].value,L"180"));
        CHECK(VrMenuNext(snap,4,L"180")==0);
        CHECK(VrMenuStateOf(snap,L"60",nullptr)==-1 && !wcscmp(snap.states[VrMenuNext(snap,-1,L"60")].value,L"90"));   // typed by hand
        CHECK(!wcscmp(VrMenuLabel(snap,3,true,L"135"),L"135度") && !wcscmp(VrMenuLabel(snap,0,false,L"0"),L"Off (smooth turning)"));
        const auto& mark=kVrMenuItems[8];   // the aim mark's size: 0.25 0.5 0.75 1 1.5 2
        CHECK(!wcscmp(mark.key,L"ReticleScale"));
        CHECK(VrMenuStateOf(mark,L"0.5",nullptr)==1 && VrMenuStateOf(mark,L"0.5000",nullptr)==1 && VrMenuStateOf(mark,L"0.6",nullptr)==-1);
        CHECK(VrMenuNext(mark,-1,L"0.6")==2);                                   // between two steps: the step above
        CHECK(VrMenuNext(mark,5,L"2")==0);                                      // and round again
        CHECK(VrMenuNext(mark,-1,L"3")==0 && VrMenuNext(mark,-1,L"abc")==0);
        CHECK(!wcscmp(VrMenuLabel(mark,-1,false,L"0.6"),L"0.6") && !wcscmp(VrMenuLabel(mark,0,true,L"0.25"),L"0.25"));
        for(int i=0;i<kVrMenuItemCount;++i)                                     // left the menu on 2026-12-06
            CHECK(kVrMenuItems[i].kind==VrMenuKind::Action || (wcscmp(kVrMenuItems[i].key,L"RecoilKick")
                  && wcscmp(kVrMenuItems[i].key,L"ShotBuzz") && wcscmp(kVrMenuItems[i].key,L"DesktopMirror")));
        const auto& hud=kVrMenuItems[9];
        CHECK(hud.key2 && !wcscmp(hud.key2,L"UiClusterPlace"));
        CHECK(VrMenuStateOf(hud,L"1",L"0")==0 && VrMenuStateOf(hud,L"1",L"2")==2 && VrMenuStateOf(hud,L"0",L"2")==3);
        CHECK(VrMenuNext(hud,2,L"1")==3 && hud.states[3].value2==nullptr);      // off leaves the place as it is
        CHECK(VrMenuNext(hud,3,L"0")==0);
        for(int i=0;i<kVrMenuItemCount;++i) {
            const auto& item=kVrMenuItems[i];
            if(item.kind==VrMenuKind::Action) continue;
            CHECK(item.cycle>=2 && item.cycle<=item.count && item.count<=8);
            CHECK(VrMenuStateOf(item,item.fallback,item.fallback2)>=0);         // the default is one of its states
            for(int s=0;s<item.count;++s) {
                CHECK(VrMenuStateOf(item,item.states[s].value,item.states[s].value2?item.states[s].value2:L"0")==s);
                CHECK(VrMenuLabel(item,s,false,L"")[0] && VrMenuLabel(item,s,true,L"")[0]);
            }
        }
        // The callback's arguments as the game hands them over: a std::map of wide strings.
        std::map<std::wstring,std::wstring> arguments{{L"item",L"17"},{L"other",L"x"},{L"a_long_key_name_over_seven",L"3"}};
        const auto* map=reinterpret_cast<const unsigned char*>(&arguments);
        int item=-1;
        CHECK(VrMenuArgument(map,L"item",item) && item==17);
        CHECK(VrMenuArgument(map,L"a_long_key_name_over_seven",item) && item==3);
        CHECK(!VrMenuArgument(map,L"none",item));
        CHECK(!VrMenuArgument(map,L"other",item));                              // not a number
        std::map<std::wstring,std::wstring> none;
        CHECK(!VrMenuArgument(reinterpret_cast<const unsigned char*>(&none),L"item",item));
        VrMenuString name; VrMenuName(name,L"VrVal",7);
        CHECK(!wcscmp(name.text,L"VrVal07") && name.size==7 && name.capacity==7);
        static_assert(sizeof(VrMenuString)==sizeof(std::wstring) && sizeof(VrMenuShared)==sizeof(std::shared_ptr<int>),"the game's own shapes");
    }
    printf("Gesture input: %d failures\n",failures);return failures?1:0;
}
