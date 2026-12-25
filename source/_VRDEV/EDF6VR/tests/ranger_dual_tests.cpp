// Production hooks against synthetic owners. Native holster code is also run
// against these fixtures, with only its external effect cleanup stubbed out.
#include "pad_capture.h"
#define SetPadState CaptureTestPad
#include "../src/plugin.cpp"
#undef SetPadState
#include <limits>
#include <array>
static int failures=0,ticks=0,poses=0,zoomCalls=0,holsterCalls=0,draws=0;
#define CHECK(x) do {if(!(x)){printf("FAIL %d: %s\n",__LINE__,#x);++failures;}}while(false)
alignas(16) static unsigned char soldier[0x2200]{},otherSoldier[0x2200]{},weapons[3][0x2000]{},slots[0x150]{},body[0x220]{},bones[2][0x220]{},attachments[2][0xF0]{};
static void* owned[3]{};
static bool expectDual=false,raiseTick=false;
static bool burstMode=false;
static unsigned switchSounds=0;
static void __fastcall FakeSwitchSound(void* manager,void* source,const wchar_t* key,void* extra) {
    CHECK(manager==otherSoldier && source==soldier+0x90 && extra==nullptr);
    CHECK(!std::wcscmp(key,L"\u6B66\u5668\u5207\u308A\u66FF\u3048"));
    const bool unlocked=TryAcquireSRWLockExclusive(&g_lock)!=0;
    CHECK(unlocked);if(unlocked)ReleaseSRWLockExclusive(&g_lock);
    ++switchSounds;
}
static void CheckSwitchSound() {
    auto managerSlot=reinterpret_cast<void**>(g_image.base+0x20B2950);
    auto oldManager=*managerSlot;bool changed=false;
    CHECK(edf6vr::ReplacePointer(managerSlot,oldManager,otherSoldier,changed));
    g_dualSwitchSound=FakeSwitchSound;
    unsigned char savedWeapons[sizeof weapons],savedSlots[sizeof slots];
    std::memcpy(savedWeapons,weapons,sizeof weapons);std::memcpy(savedSlots,slots,sizeof slots);
    PlayRangerDualSwitchSound(soldier);CHECK(switchSounds==1);
    CHECK(!std::memcmp(savedWeapons,weapons,sizeof weapons) && !std::memcmp(savedSlots,slots,sizeof slots));
    CHECK(edf6vr::ReplacePointer(managerSlot,otherSoldier,nullptr,changed));
    PlayRangerDualSwitchSound(soldier);CHECK(switchSounds==1);
    CHECK(edf6vr::ReplacePointer(managerSlot,nullptr,oldManager,changed));
    g_dualSwitchSound=nullptr;
}
static int burstShots[2]{};
static DualZoom nativeTestHolster=nullptr;
static void __fastcall FakeEffectCleanup(void*) {}
static int visibleChanges=0,fireCalls=0,spreadCalls=0;
static bool raiseFire=false,expectTrackedShot=true;
static float coneSeen=0;
static void __fastcall FakeVisibility(void* weapon,bool visible) {
    ++visibleChanges;CHECK(weapon==weapons[0]);
    DualAt<unsigned char>(weapon,0x78C)=visible?1:0;
    DualAt<unsigned char>(weapon,0xF30+0x480)=visible?1:0;
}
static void* __fastcall FakeSpread(void* output,const float*,float minimum,float maximum,std::uint64_t*) {
    ++spreadCalls;CHECK(minimum==0);coneSeen=maximum;return output;
}
static float __fastcall TestSin(float x) {return std::sin(x);}
static float __fastcall TestCos(float x) {return std::cos(x);}
static float __fastcall TestSqrt(float x) {return std::sqrt(x);}
static float __fastcall TestAtan2(float y,float x) {return std::atan2(y,x);}
static int nativeVisibilityChanges=0;
static void __fastcall TestChildVisibility(void*,unsigned index,bool) {CHECK(index==0);++nativeVisibilityChanges;}
static void BindMath(unsigned rva,void* target) {
    auto slot=reinterpret_cast<void**>(g_image.base+rva);bool changed=false;
    CHECK(edf6vr::ReplacePointer(slot,*slot,target,changed));
}
static void CheckNativeAccuracyAndVisibility() {
    // Resolve only four math imports used by the original native accuracy
    // routine. No game process, scripts, renderer or audio engine is started.
    BindMath(0x1756400,reinterpret_cast<void*>(&TestCos));
    BindMath(0x1756408,reinterpret_cast<void*>(&TestSin));
    BindMath(0x1756438,reinterpret_cast<void*>(&TestSqrt));
    BindMath(0x1756450,reinterpret_cast<void*>(&TestAtan2));
    g_dualSpread=reinterpret_cast<DualSpread>(g_image.base+0x4E820);
    const float dir[4]={0,0,1,0};float native[4]{},wrapped[4]{};
    std::uint64_t seed=17,other=17;
    g_dualShot={};g_dualSpread(native,dir,0,.01f,&seed);
    CHECK(HookDualSpread(wrapped,dir,0,.01f,&other)==wrapped);
    CHECK(!std::memcmp(native,wrapped,sizeof native) && seed==other); // single wield exact
    float largest=0;
    g_dualShot={true,false,0,1};
    for(int i=0;i<128;++i) {
        HookDualSpread(wrapped,dir,0,0,&other);
        const float norm=std::sqrt(wrapped[0]*wrapped[0]+wrapped[1]*wrapped[1]+wrapped[2]*wrapped[2]);
        CHECK(std::fabs(norm-1)<.0001f);
        const float angle=std::acos(std::clamp(wrapped[2]/norm,-1.0f,1.0f));
        CHECK(angle<=.34908f);largest=std::max(largest,angle);
    }
    CHECK(largest>.30f);g_dualShot={}; // reaches beyond the former 12-degree cap
    // Exercise actual 696150 -> 6C04B0; stub only scene-node notification.
    bool changed=false;
    auto notify=reinterpret_cast<void**>(g_image.base+0x17E36E0+0x60);
    CHECK(edf6vr::ReplacePointer(notify,*notify,reinterpret_cast<void*>(&FakeEffectCleanup),changed));
    CHECK(edf6vr::RedirectCall(g_image.base+0x6C04CF,g_image.base+0x11B3480,
        reinterpret_cast<void*>(&TestChildVisibility),changed));
    DualAt<unsigned char>(weapons[0],0x78C)=1;
    DualAt<unsigned char>(weapons[0],0xF30+0x31C)=1;
    DualAt<unsigned char>(weapons[0],0xF30+0x480)=1;
    g_dualVisibility(weapons[0],false);
    CHECK(!DualAt<unsigned char>(weapons[0],0x78C) && !DualAt<unsigned char>(weapons[0],0xF30+0x480));
    g_dualVisibility(weapons[0],true);
    CHECK(DualAt<unsigned char>(weapons[0],0x78C)==1 && DualAt<unsigned char>(weapons[0],0xF30+0x480)==1);
    CHECK(nativeVisibilityChanges==2);
}
static unsigned audioWarnings=0;
static unsigned writableResult=0,writableCalls=0,obbCalls=0;
static edf6vr::Matrix observedObb{};
static unsigned __fastcall TestWritable(void*) {++writableCalls;return writableResult;}
static void __fastcall TestObb(void* object,const edf6vr::Matrix* matrix) {
    CHECK(object==otherSoldier);++obbCalls;observedObb=*matrix;
}
static void CheckTrackedBoundsAndOutput() {
    bool changed=false;
    CHECK(InstallTrackedBounds(changed) && changed);CHECK(!InstallTrackedBounds(changed) && !changed);
    auto slot=reinterpret_cast<void**>(g_image.base+0x17567D0);
    CHECK(edf6vr::ReplacePointer(slot,*slot,reinterpret_cast<void*>(&TestObb),changed));
    auto model=weapons[1]+edf6vr::kWeaponModelOffset;
    DualAt<void*>(model,0x10)=otherSoldier;
    g_fastDrawWeapon=model;g_holdCommand.hand={{{1,0,0},{0,1,0},{0,0,1}},{1,2,3}};
    for(int j=0;j<3;++j){g_holdCommand.rootWorld[j]=0;DualAt<float>(soldier,0x90+j*4)=0;}
    for(int roll=0;roll<360;roll+=15) {
        const float a=roll*3.14159265f/180,c=std::cos(a),s=std::sin(a);
        const edf6vr::Matrix root={{{c,s,0,0},{-s,c,0,0},{0,0,1,0},{0,-1,0,1}}};
        DualAt<edf6vr::Matrix>(bones[1],0xB0)=root;
        edf6vr::Matrix native=root;for(int j=0;j<3;++j){native.m[0][j]*=2;native.m[1][j]*=3;native.m[2][j]*=4;}
        native.m[3][0]=.2f*c-.1f*s;native.m[3][1]=-1+.2f*s+.1f*c;native.m[3][2]=.3f;
        const auto saved=native;
        g_holdCommand.refreshed=GetTickCount64();PublishActionHands(true);
        // Real 11B30C0 forwards OBB to stub Umbra and updates model center/radius.
        HookTrackedBounds(model,&native);
        CHECK(std::fabs(observedObb.m[3][0]-1.2f)<.0001f && std::fabs(observedObb.m[3][1]-2.1f)<.0001f
            && std::fabs(observedObb.m[3][2]-3.3f)<.0001f);
        CHECK(std::fabs(DualAt<float>(model,0x54)-2.1f)<.0001f && std::fabs(DualAt<float>(model,0x64)-std::sqrt(29.0f))<.0001f);
        CHECK(!std::memcmp(&native,&saved,64) && !std::memcmp(bones[1]+0xB0,&root,64));
    }
    CHECK(obbCalls==24 && g_boundsCarried.load()==24);
    edf6vr::Matrix output{};const auto root=DualAt<edf6vr::Matrix>(bones[1],0xB0);
    PublishActionHands(false);CHECK(!PrepareTrackedBounds(model,&root,output));
    CHECK(InstallAudioOutputHealth(changed) && changed);CHECK(!InstallAudioOutputHealth(changed) && !changed);
    g_audioWritable=TestWritable;
    alignas(16) unsigned char backend[0x60]{};
    DualAt<void*>(backend,0x40)=otherSoldier;DualAt<unsigned>(backend,0x58)=3200;DualAt<unsigned>(backend,0x1C)=48000;
    writableResult=800;CHECK(HookAudioWritable(backend)==800 && g_outputEmpty.load()==0);
    writableResult=3200;CHECK(HookAudioWritable(backend)==3200 && g_outputEmpty.load()==1);
    writableResult=~0u;CHECK(HookAudioWritable(backend)==~0u && g_outputInvalid.load()==1);
    DualAt<unsigned char>(backend,5)=1;writableResult=0;CHECK(HookAudioWritable(backend)==0 && g_outputInvalid.load()==2);
    CHECK(writableCalls==4 && g_outputCalls.load()==4);
}
static void __fastcall TestAudioWarning(unsigned level,const char* text) {
    CHECK(level==1 && text==reinterpret_cast<const char*>(g_image.base+0x18F67A0));
    CHECK(TryAcquireSRWLockExclusive(&g_lock)!=0);ReleaseSRWLockExclusive(&g_lock);
    ++audioWarnings;
}
static void CheckActionVisibilityAndAudioHealth() {
    bool changed=false;
    CHECK(InstallActionVisibility(changed) && changed);
    CHECK(!InstallActionVisibility(changed) && !changed);
    // Use the real native visibility functions with the existing notification
    // stub. Gameplay visibility remains false while only model visibility is on.
    g_holdCommand={};g_holdCommand.weapon=weapons[1];g_holdCommand.model=weapons[1]+edf6vr::kWeaponModelOffset;
    g_holdCommand.soldier=soldier;g_holdCommand.objectId=17;g_holdCommand.count=2;
    g_holdCommand.weaponNodes=bones[1];g_holdCommand.bodyNodes=body;g_holdCommand.armsNode=body;
    g_leftHoldCommand={};
    DualAt<float>(soldier,0x2F8)=100;
    DualAt<unsigned char>(weapons[1],0xF30+0x31C)=1;
    auto model=weapons[1]+edf6vr::kWeaponModelOffset;
    const auto ammo=DualAt<int>(weapons[1],0xBE8),reload=DualAt<int>(weapons[1],0xE68);
    for(unsigned table:{0x17CDF28u,0x17D0FF8u,0x17CF100u}) {
        DualAt<void*>(soldier,0)=g_image.base+table;
        g_holdCommand.refreshed=GetTickCount64();PublishActionHands(true);
        CHECK(KeepActionWeaponModel(weapons[1]));
        // Resolve and invoke the installed CALL's actual branch island.
        const auto site=g_image.base+0x59AAE6;
        auto target=site+5+*reinterpret_cast<const std::int32_t*>(site+1);
        reinterpret_cast<ActionVisibility>(target)(weapons[1],false);
        CHECK(!DualAt<unsigned char>(weapons[1],0x78C) && DualAt<unsigned char>(model,0x480));
        CHECK(DualAt<int>(weapons[1],0xBE8)==ammo && DualAt<int>(weapons[1],0xE68)==reload);
    }
    CHECK(g_actionModelsKept.load()==3);
    CHECK(!KeepActionWeaponModel(weapons[0])); // stowed/NPC pointer
    DualAt<void*>(slots,0x40)=owned;CHECK(!KeepActionWeaponModel(weapons[1]));DualAt<void*>(slots,0x40)=owned+1;
    DualAt<unsigned>(soldier,0x314)=18;CHECK(!KeepActionWeaponModel(weapons[1]));DualAt<unsigned>(soldier,0x314)=17;
    DualAt<void*>(weapons[1],0x120)=otherSoldier;CHECK(!KeepActionWeaponModel(weapons[1]));DualAt<void*>(weapons[1],0x120)=soldier;
    DualAt<float>(soldier,0x2F8)=0;CHECK(!KeepActionWeaponModel(weapons[1]));DualAt<float>(soldier,0x2F8)=100;
    DualAt<unsigned>(soldier,0x39C)=3;CHECK(!KeepActionWeaponModel(weapons[1]));DualAt<unsigned>(soldier,0x39C)=0;
    DualAt<void*>(soldier,0)=g_image.base+0x17CF5B8;CHECK(!KeepActionWeaponModel(weapons[1]));
    DualAt<void*>(soldier,0)=g_image.base+0x17CDF28;
    g_holdCommand.refreshed=1;PublishActionHands(true);CHECK(!KeepActionWeaponModel(weapons[1]));
    g_holdCommand.refreshed=GetTickCount64();PublishActionHands(true);CHECK(KeepActionWeaponModel(weapons[1]));
    PublishActionHands(false);HookActionWeaponVisibility(weapons[1],false);
    CHECK(!DualAt<unsigned char>(model,0x480) && g_actionModelsKept.load()==3);
    HookActionWeaponVisibility(weapons[1],true);CHECK(DualAt<unsigned char>(model,0x480));
    CHECK(InstallAudioHealth(changed) && changed);CHECK(!InstallAudioHealth(changed) && !changed);
    g_audioWarning=TestAudioWarning;
    const auto site=g_image.base+0x106C0B6;
    auto target=site+5+*reinterpret_cast<const std::int32_t*>(site+1);
    reinterpret_cast<AudioWarning>(target)(1,reinterpret_cast<const char*>(g_image.base+0x18F67A0));
    CHECK(audioWarnings==1 && g_audioUnderruns.load()==1);
}
static void __fastcall FakeFire(void* weapon,unsigned index,void* alternate,void* counter,bool consume) {
    ++fireCalls;CHECK(index==0 && !alternate && counter==soldier && consume);
    const unsigned h=weapon==weapons[0]?0:1;
    if(expectTrackedShot) {
        const auto& matrix=DualAt<edf6vr::Matrix>(attachments[h],0x50);
        const auto& hand=g_dualState.hands[h].hand;
        for(unsigned i=0;i<3;++i) {
            CHECK(std::fabs(matrix.m[3][i]-hand.palm[i])<.0001f);
            for(unsigned j=0;j<3;++j)CHECK(std::fabs(matrix.m[i][j]-hand.axes[i][j])<.0001f);
        }
    }
    const float forward[4]={0,0,1,0};std::uint64_t rng=17;float out[16]{};
    // Many pellets in a single discharge must contribute only one recoil event.
    for(int i=0;i<10;++i)CHECK(HookDualSpread(out,forward,0,.01f,&rng)==out);
    if(raiseFire)RaiseException(0xE0423624,0,0,nullptr);
}
static edf6vr::Matrix palette[2][2]{};
static void __fastcall FakeHolster(void* weapon) {
    ++holsterCalls;CHECK(weapon==weapons[0]);CHECK(DualAt<unsigned char>(weapon,0x13E)==1);
    if(nativeTestHolster)nativeTestHolster(weapon);
    else {DualAt<int>(weapon,0xE18)=0;DualAt<unsigned char>(weapon,0x13E)=0;}
}
static void __fastcall FakeDraw(void* model,void*,int,void*) {
    ++draws;const unsigned h=model==weapons[0]+edf6vr::kWeaponModelOffset?0:1;
    const auto& expected=g_dualState.hands[h].hand;
    for(unsigned j=0;j<3;++j) CHECK(std::fabs(palette[h][0].m[3][j]-expected.palm[j])<.0001f);
}
static int __fastcall FakeIndex(void* slot,int index) {CHECK(slot==slots);return index;}
static void __fastcall FakeZoom(void* weapon) {++zoomCalls;DualAt<unsigned char>(weapon,0x780)=0;}
static void __fastcall FakePose(void* attachment,void* matrix) {
    ++poses;
    auto weapon=static_cast<unsigned char*>(matrix)-0x150;
    const unsigned h=weapon==weapons[0]?0:1;
    const auto source=DualAt<edf6vr::Matrix>(bones[h],0xB0);
    DualAt<edf6vr::Matrix>(attachment,0x50)=source;DualAt<edf6vr::Matrix>(attachment,0x90)=source;
}
static void __fastcall FakeTick(void* weapon,void* context) {
    ++ticks;CHECK(context==soldier);
    // Native callbacks may take these locks: neither may be held across forward.
    CHECK(TryAcquireSRWLockExclusive(&g_dualLock)!=0);ReleaseSRWLockExclusive(&g_dualLock);
    CHECK(TryAcquireSRWLockExclusive(&g_lock)!=0);ReleaseSRWLockExclusive(&g_lock);
    const unsigned h=weapon==weapons[0]?0:1;
    if(expectDual) {
        CHECK(DualAt<unsigned char>(weapon,0xE6E)==1);
        CHECK(DualAt<unsigned char>(weapon,0x13E)==1);
        CHECK(DualAt<unsigned char>(weapon,0x13B)==0);
        // Some subclasses overwrite E6E before their base. The pose call is
        // inside that base, immediately before the proven reload branch.
        DualAt<unsigned char>(weapon,0xE6E)=0;
        HookDualPose(attachments[h],static_cast<unsigned char*>(weapon)+0x150);
        CHECK(DualAt<unsigned char>(weapon,0xE6E)==1);
        const auto& m=DualAt<edf6vr::Matrix>(attachments[h],0x50);
        CHECK(!std::memcmp(&m,bones[h]+0xB0,64)); // animation/model updates retain native pose
    }
    if(burstMode) {
        // Independent scheduled-fire fixture: trigger release must not stop an
        // already scheduled burst. The wrapper must never restore its counters.
        auto& pending=DualAt<int>(weapon,0xE18);
        auto& ammo=DualAt<int>(weapon,0xBE8);
        const auto trigger=DualAt<unsigned char>(weapon,0x139);
        if(trigger && !DualAt<unsigned char>(weapon,0x13A) && pending==0 && ammo>0)pending=3;
        DualAt<unsigned char>(weapon,0x13A)=trigger;
        if(pending>0 && ammo>0) {--pending;--ammo;++burstShots[h];}
        if(!DualAt<unsigned char>(weapon,0xE6E) && DualAt<unsigned char>(weapon,0x13E))--DualAt<int>(weapon,0xE68);
        DualAt<unsigned char>(weapon,0x139)=0;
        return;
    }
    // Model native ammo/update progress independently: pausing the whole update or
    // restoring BE8/E18 afterward would fail these assertions.
    if(DualAt<unsigned char>(weapon,0x139) && DualAt<int>(weapon,0xBE8)>0) --DualAt<int>(weapon,0xBE8);
    --DualAt<int>(weapon,0xE18);
    if(!DualAt<unsigned char>(weapon,0xE6E) && DualAt<unsigned char>(weapon,0x13E)) --DualAt<int>(weapon,0xE68);
    DualAt<unsigned char>(weapon,0x139)=0;
    if(raiseTick) RaiseException(0xE0423623,0,0,nullptr);
}
static void CheckTickException() {
    bool caught=false;raiseTick=true;
    __try {HookDualWeaponTick(weapons[0],soldier);}
    __except(GetExceptionCode()==0xE0423623?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {caught=true;}
    raiseTick=false;CHECK(caught);CHECK(!g_dualTick.weapon && !g_dualTick.active);
    CHECK(DualAt<unsigned char>(weapons[0],0xE6E)==0);CHECK(DualAt<unsigned char>(weapons[0],0x13E)==0);
}
static WeaponHoldCommand Command(unsigned h) {
    WeaponHoldCommand c{};c.handIndex=h;c.soldier=soldier;c.objectId=17;
    c.weapon=weapons[h];c.model=weapons[h]+edf6vr::kWeaponModelOffset;c.weaponNodes=bones[h];c.count=2;
    c.armsNode=body;c.bodyNodes=body;c.refreshed=GetTickCount64();
    c.hand.axes[0][h]=1;c.hand.axes[1][2]=1;c.hand.axes[2][1-h]=h==0?-1.0f:1.0f;
    c.hand.palm[0]=h==0?-1.0f:1.0f;c.hand.palm[1]=1.6f;c.hand.palm[2]=3;
    return c;
}
static void CheckFireBoundary(RangerDualState state) {
    g_dualState=state;g_dualActive=true;g_dualFire=FakeFire;g_dualSpread=FakeSpread;
    for(unsigned h=0;h<2;++h) {
        g_dualRecoil[h]={};g_dualFires[h]=0;
        g_dualTick={state.hands[h],weapons[h],true};
        // Reproduce native muzzle rebuild AFTER HookDualPose. Old code fired
        // using this original matrix and never reached the left destination.
        FakePose(attachments[h],weapons[h]+0x150);
        const auto native=DualAt<edf6vr::Matrix>(attachments[h],0x50);
        HookDualFire(weapons[h],0,nullptr,soldier,true);
        CHECK(coneSeen==.01f && g_dualFires[h].load()==1);
        CHECK(!std::memcmp(&native,attachments[h]+0x50,64) && !g_dualShot.active);
        HookDualFire(weapons[h],0,nullptr,soldier,true);
        CHECK(coneSeen>.01f && g_dualFires[h].load()==2);
        CHECK(!std::memcmp(&native,attachments[h]+0x50,64));
    }
    CHECK(fireCalls==4 && spreadCalls==40);
    bool caught=false;raiseFire=true;
    const auto native=DualAt<edf6vr::Matrix>(attachments[1],0x50);
    __try {HookDualFire(weapons[1],0,nullptr,soldier,true);}
    __except(GetExceptionCode()==0xE0423624?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {caught=true;}
    raiseFire=false;CHECK(caught && !g_dualShot.active);
    CHECK(!std::memcmp(&native,attachments[1]+0x50,64));
    g_dualTick={};g_dualActive=false;expectTrackedShot=false;
    HookDualFire(weapons[0],0,nullptr,soldier,true);CHECK(coneSeen==.01f);
    expectTrackedShot=true;
    for(unsigned h=0;h<2;++h)DualAt<unsigned char>(weapons[h],0xE6E)=0;
}
// hand_aim_sync.h (the sending half; EDF6MultiSlot turns others' shots): the
// slot, the turn of a muzzle's rows, and the shot-by-shot send hook on the real
// call.
static edf6vr::Matrix HandAimTestIdentity() {edf6vr::Matrix m{};for(int i=0;i<4;++i)m.m[i][i]=1;return m;}
static void CheckHandAimSync() {
    alignas(16) static unsigned char weapon[0x1000]{},owner[0x2000]{};
    static void* list[3]{};
    const float local[3]={0,0,1};std::memcpy(weapon+0x350,local,sizeof local);
    list[0]=weapon+0x800;list[1]=weapon;list[2]=weapon+0x900;   // the weapon is second in its owner's list
    DualAt<void**>(owner,0x1950)=list;DualAt<std::uint64_t>(owner,0x1960)=3;
    CHECK(HandAimSlot(owner,weapon)==1 && HandAimSlot(owner,weapon+0x10)==-1);
    // The turn PrepareLeftFireTurn's direction is put on with: rows onto it, the point kept.
    edf6vr::Matrix m=HandAimTestIdentity();m.m[3][0]=1.5f;
    const float from[3]={0,0,1},to[3]={.6f,0,.8f};
    CHECK(HandAimTurnRows(m,from,to));
    float got[3]{};CHECK(HandAimFireDirection(weapon,m,got));
    CHECK(std::fabs(got[0]-.6f)<1e-4f && std::fabs(got[1])<1e-4f && std::fabs(got[2]-.8f)<1e-4f);
    CHECK(m.m[3][0]==1.5f);
    // The shot-by-shot send hook goes on the real call at 690D3B (E8 -> 694910), once.
    CHECK(g_image.base[0x690D3B]==0xE8);
    CHECK(InstallHandAimSend());
    CHECK(g_shotSendOriginal==reinterpret_cast<ShotSendFn>(g_image.base+0x694910));
    CHECK(!InstallHandAimSend());   // the call no longer reaches 694910 directly
    // The catch-up calls stay as HookDualFire left them: EDF6MultiSlot's mid-hooks sit around them.
    CHECK(g_image.base[0x6904F7]==0xE8 && g_image.base[0x690603]==0xE8);
    // A send away from the tick: both matrices' rows turned onto the hand's
    // direction by the first one's arc, both points kept.
    alignas(16) static unsigned char entry[0xF0]{};
    edf6vr::Matrix first=HandAimTestIdentity(),second=HandAimTestIdentity();
    first.m[3][0]=2;first.m[3][1]=1;second.m[3][2]=-3;
    std::memcpy(entry+0x50,&first,sizeof first);std::memcpy(entry+0x90,&second,sizeof second);
    CHECK(HandAimTurnEntry(weapon,entry,to));
    edf6vr::Matrix turnedFirst{},turnedSecond{};
    std::memcpy(&turnedFirst,entry+0x50,sizeof turnedFirst);std::memcpy(&turnedSecond,entry+0x90,sizeof turnedSecond);
    CHECK(HandAimFireDirection(weapon,turnedFirst,got));
    CHECK(std::fabs(got[0]-.6f)<1e-4f && std::fabs(got[2]-.8f)<1e-4f);
    CHECK(std::fabs(turnedSecond.m[2][0]-.6f)<1e-4f && std::fabs(turnedSecond.m[2][2]-.8f)<1e-4f);
    CHECK(turnedFirst.m[3][0]==2 && turnedFirst.m[3][1]==1 && turnedSecond.m[3][2]==-3);
    // Which Fencer weapons give no direction (they strike only on the animation
    // event, and their hits stay the game's) and which are never turned away
    // from the tick (shot_origin.h's sweeps), by the real vtables.
    static void* katana[2]={g_image.base+0x17e5950};
    static void* spear[2]={g_image.base+0x17e5950};
    static void* hammer[2]={g_image.base+0x17e42a0};
    static void* shield[2]={g_image.base+0x17e51a0};
    static void* cannon[2]={g_image.base+0x17e3f18};
    static void* pile[2]={g_image.base+0x17e4a80};
    g_fencerSpearAnswers.Put(spear,1);
    CHECK(HandAimGameSwing(katana) && HandAimGameSwing(hammer));
    CHECK(!HandAimGameSwing(spear) && !HandAimGameSwing(shield) && !HandAimGameSwing(cannon) && !HandAimGameSwing(pile));
    CHECK(HandAimFencerSweeps(katana) && HandAimFencerSweeps(hammer) && HandAimFencerSweeps(shield));
    CHECK(!HandAimFencerSweeps(spear) && !HandAimFencerSweeps(cannon) && !HandAimFencerSweeps(pile));
    // No Fencer in play: nothing is turned away from the tick.
    WeaponHoldCommand command{};
    CHECK(!HandAimAwayCommand(cannon,command));
}
// menu_board.h: each menu's OnUpdate (slot 1) is replaced once on the real
// image, and a menu update puts the display on the board until it goes quiet.
static void CheckMenuBoard() {
    for(const auto& c:kMenuClasses) CHECK(*reinterpret_cast<void**>(g_image.base+c.table+8)==g_image.base+c.update);
    bool changed=false;
    CHECK(InstallMenuBoard(changed) && changed);
    for(unsigned i=0;i<kMenuClassCount;++i)
        CHECK(*reinterpret_cast<void**>(g_image.base+kMenuClasses[i].table+8)==reinterpret_cast<void*>(kMenuHooks[i])
              && g_menuUpdateOriginal[i]==reinterpret_cast<MenuUpdate>(g_image.base+kMenuClasses[i].update));
    CHECK(!InstallMenuBoard(changed));   // the slots no longer hold the game's functions
    CHECK(!edf6vr::g_openxr.MenuOpen());
    edf6vr::g_openxr.MarkMenuOpen();
    CHECK(edf6vr::g_openxr.MenuOpen());
    Sleep(350);
    CHECK(!edf6vr::g_openxr.MenuOpen());
}
// ranger_dual.h NoteSpreadInput / SpreadInputFor and the turn shot_origin.h
// makes with them: a bullet built inside its cone around the noted direction is
// turned from that direction onto the barrel, so its angle off the barrel is
// its cone deviation (the game's accuracy kept) and nothing of an aim the
// direction was off (the hand cannon's 10 degrees gone).
static void CheckBarrelFromCone() {
    auto unit=[](float x,float y,float z){float l=std::sqrt(x*x+y*y+z*z);return std::array<float,3>{x/l,y/l,z/l};};
    auto angle=[](const float* a,const float* b){float c=a[0]*b[0]+a[1]*b[1]+a[2]*b[2];return std::acos(std::clamp(c,-1.0f,1.0f));};
    const float noted[3]={0,0,2};
    NoteSpreadInput(noted,0.05f);
    const auto dir=unit(0,0,1);
    const auto inside=unit(std::sin(0.03f),0,std::cos(0.03f));   // 0.03 rad off: inside a 0.05 cone
    const auto outside=unit(std::sin(0.07f),0,std::cos(0.07f));  // past 0.05 + half a degree
    const ULONGLONG now=GetTickCount64();
    const float* got=SpreadInputFor(inside.data(),now);
    CHECK(got && std::fabs(got[2]-1)<1e-6f);
    CHECK(!SpreadInputFor(outside.data(),now));
    CHECK(!SpreadInputFor(inside.data(),now+300));                 // stale
    // The turn: the game aimed 10 degrees under the barrel; the bullet left 0.03 rad
    // to the side of that aim.
    const float down=10*0.01745329f;
    const auto aim=unit(0,-std::sin(down),std::cos(down));
    float built[3][4]{};
    {   // the bullet's rows: forward = the aim turned 0.03 rad to the side
        float rows[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};
        CHECK(FencerTurnRows(rows,dir.data(),inside.data()));
        CHECK(FencerTurnRows(rows,dir.data(),aim.data()));
        std::memcpy(built,rows,sizeof built);
    }
    float forward[3]={built[2][0],built[2][1],built[2][2]};
    NoteSpreadInput(aim.data(),0.05f);
    const float* before=SpreadInputFor(forward,GetTickCount64());
    CHECK(before && angle(before,aim.data())<1e-5f);
    const auto barrel=unit(0.2f,0.1f,1);
    float rows[3][4];std::memcpy(rows,built,sizeof rows);
    CHECK(FencerTurnRows(rows,before,barrel.data()));
    const float now2[3]={rows[2][0],rows[2][1],rows[2][2]};
    CHECK(std::fabs(angle(now2,barrel.data())-0.03f)<2e-3f);       // the cone survives, the 10 degrees do not
    // The old turn, from the soldier's aim (level, 10 degrees above the built aim), kept them.
    std::memcpy(rows,built,sizeof rows);
    CHECK(FencerTurnRows(rows,dir.data(),barrel.data()));
    const float old[3]={rows[2][0],rows[2][1],rows[2][2]};
    CHECK(angle(old,barrel.data())>9*0.01745329f);
    float bad[3]={NAN,0,1};NoteSpreadInput(bad,0.05f);CHECK(!SpreadInputFor(forward,GetTickCount64()));
}
// The Ranger's left gun has a second reticle: published after the left hold
// command is built (PublishRangerSecondAim), not where the right one is
// (PublishSecondAim), where AfterUpdate has just wiped that command.
static void CheckRangerSecondAim() {
    const bool vr=g_vrEnabled,hand=g_handAiming,dual=g_dualActive.load(),fencer=g_fencerActive.load();
    const float yaw=g_yawOffset;
    const auto saved=g_leftHoldCommand;
    g_vrEnabled=true;g_handAiming=true;g_dualActive=true;g_fencerActive=false;g_yawOffset=0.4f;
    float got[3]{};
    // Mid-update, the command wiped: the second reticle is not touched.
    const float before[3]={0,0,-1};
    edf6vr::g_openxr.SetAimDirection2(before);
    g_leftHoldCommand={};
    PublishSecondAim();
    CHECK(edf6vr::g_openxr.AimDirection2(got) && got[2]==-1.0f);
    // A wiped command after the build (the left hand lost): no reticle.
    PublishRangerSecondAim(true);
    CHECK(!edf6vr::g_openxr.AimDirection2(got));
    // Built: along the hand's forward, the way the main reticle maps the aim.
    g_leftHoldCommand.tracked=true;
    const float pitch=0.3f,turn=-1.1f;
    g_leftHoldCommand.hand.axes[2][0]=std::sin(turn)*std::cos(pitch);
    g_leftHoldCommand.hand.axes[2][1]=std::sin(pitch);
    g_leftHoldCommand.hand.axes[2][2]=std::cos(turn)*std::cos(pitch);
    PublishRangerSecondAim(true);
    const auto want=edf6vr::AimToReference(turn,pitch,g_yawOffset);
    CHECK(edf6vr::g_openxr.AimDirection2(got));
    CHECK(std::fabs(got[0]-want.x)<1e-4f && std::fabs(got[1]-want.y)<1e-4f && std::fabs(got[2]-want.z)<1e-4f);
    // ...and it is the hand's own direction, not the right gun's.
    CHECK(std::fabs(got[1]-std::sin(pitch))<1e-4f);
    // A hand weapon's command is not always unit length: still the same way.
    for(auto& v:g_leftHoldCommand.hand.axes[2]) v*=2;
    PublishRangerSecondAim(true);
    CHECK(edf6vr::g_openxr.AimDirection2(got) && std::fabs(got[0]-want.x)<1e-4f && std::fabs(got[1]-want.y)<1e-4f);
    // The mid-update call leaves the Ranger's alone.
    PublishSecondAim();
    CHECK(edf6vr::g_openxr.AimDirection2(got) && std::fabs(got[0]-want.x)<1e-4f);
    // Out of the soldier's view (a vehicle), out of VR, or without hand aim: none.
    PublishRangerSecondAim(false);CHECK(!edf6vr::g_openxr.AimDirection2(got));
    g_vrEnabled=false;PublishRangerSecondAim(true);CHECK(!edf6vr::g_openxr.AimDirection2(got));g_vrEnabled=true;
    g_handAiming=false;PublishRangerSecondAim(true);CHECK(!edf6vr::g_openxr.AimDirection2(got));g_handAiming=true;
    // The left gun put away: none, from either call.
    PublishRangerSecondAim(true);CHECK(edf6vr::g_openxr.AimDirection2(got));
    g_dualActive=false;
    PublishRangerSecondAim(true);CHECK(!edf6vr::g_openxr.AimDirection2(got));
    edf6vr::g_openxr.SetAimDirection2(before);
    PublishSecondAim();CHECK(!edf6vr::g_openxr.AimDirection2(got));
    // The Fencer's is PublishSecondAim's: the Ranger's call leaves it.
    g_fencerActive=true;
    edf6vr::g_openxr.SetAimDirection2(before);
    PublishRangerSecondAim(true);CHECK(edf6vr::g_openxr.AimDirection2(got) && got[2]==-1.0f);
    edf6vr::g_openxr.SetAimDirection2(nullptr);
    g_leftHoldCommand=saved;g_vrEnabled=vr;g_handAiming=hand;g_dualActive=dual;g_fencerActive=fencer;g_yawOffset=yaw;
}
// Vehicle hand aim, on at first in the Nix only: an older INI's seats are
// turned off once, and a seat ticked again afterwards stays on.
static void CheckVehicleHandAimDefaults() {
    wchar_t dir[MAX_PATH]{},path[MAX_PATH]{};GetTempPathW(MAX_PATH,dir);
    swprintf_s(path,L"%sedf6vr_handaim_%lu.ini",dir,GetCurrentProcessId());
    const char older[]="[VR]\r\nVehicleHandAimNix=1\r\nVehicleHandAimDepth=0\r\nVehicleHandAimBarga=0\r\nVehicleHandAimTank=1\r\n"
                       "VehicleHandAimCombat=1\r\nVehicleHandAimHeli=1\r\nVehicleHandAimGunner=1\r\nVehicleHandAimBruteGunner=1\r\n";
    FILE* file=nullptr;_wfopen_s(&file,path,L"wb");CHECK(file!=nullptr);if(!file)return;
    fwrite(older,1,sizeof(older)-1,file);fclose(file);
    bool saved[kHandAimClasses];std::memcpy(saved,g_vehicleHandAimOn,sizeof saved);
    CHECK(RetireVehicleHandAimDefaults(path));
    ReadVehicleHandAim(path);
    for(int i=0;i<kHandAimClasses;++i)CHECK(g_vehicleHandAimOn[i]==(i==0));
    CHECK(GetPrivateProfileIntW(L"VR",L"VehicleHandAimDefaults",0,path)==2);
    // Ticked again (the settings program writes 1): kept from now on.
    WritePrivateProfileStringW(L"VR",L"VehicleHandAimTank",L"1",path);
    CHECK(!RetireVehicleHandAimDefaults(path));
    ReadVehicleHandAim(path);
    CHECK(g_vehicleHandAimOn[static_cast<int>(edf6vr::HandAimClass::Tank)]);
    CHECK(g_vehicleHandAimOn[static_cast<int>(edf6vr::HandAimClass::Nix)]);
    // The Nix switched off by the player is not turned back on.
    DeleteFileW(path);_wfopen_s(&file,path,L"wb");CHECK(file!=nullptr);if(!file)return;
    const char nixOff[]="[VR]\r\nVehicleHandAimNix=0\r\n";fwrite(nixOff,1,sizeof(nixOff)-1,file);fclose(file);
    CHECK(RetireVehicleHandAimDefaults(path));ReadVehicleHandAim(path);
    for(int i=0;i<kHandAimClasses;++i)CHECK(!g_vehicleHandAimOn[i]);
    // No keys at all: the code's own defaults, the Nix only.
    DeleteFileW(path);
    ReadVehicleHandAim(path);
    for(int i=0;i<kHandAimClasses;++i)CHECK(g_vehicleHandAimOn[i]==(i==0));
    DeleteFileW(path);
    std::memcpy(g_vehicleHandAimOn,saved,sizeof saved);
}
// The vehicle recoil draw keeps its hands off an old state's node array: the
// vehicle it names may be gone (the next mission's start, 2026-10-05).
static void CheckVehicleRecoilStaleState() {
    void* reserved=VirtualAlloc(nullptr,0x10000,MEM_RESERVE,PAGE_NOACCESS);CHECK(reserved!=nullptr);if(!reserved)return;
    static unsigned char model[0x40]{},other[0x40]{};
    VehicleRecoilPublished state{};
    state.model=model;state.partCount=1;state.parts[0].moves[0]=3;state.parts[0].moveCount=1;
    state.nodes=static_cast<unsigned char*>(reserved);state.nodeCount=8;
    state.seen=GetTickCount64()-60000;
    AcquireSRWLockExclusive(&g_vehicleRecoilLock);const auto savedState=g_vehicleRecoilDraw;g_vehicleRecoilDraw=state;ReleaseSRWLockExclusive(&g_vehicleRecoilLock);
    const auto savedFrame=g_vehicleRecoilFrame;g_vehicleRecoilFrame={};
    const bool recoil=g_vehicleRecoilOn;g_vehicleRecoilOn=true;
    static std::atomic<int> faults{0};faults=0;
    void* handler=AddVectoredExceptionHandler(1,[](EXCEPTION_POINTERS* e)->LONG{
        if(e->ExceptionRecord->ExceptionCode==EXCEPTION_ACCESS_VIOLATION) faults.fetch_add(1);
        return EXCEPTION_CONTINUE_SEARCH;});
    CHECK(!VehicleRecoilDraw(other,nullptr,0,nullptr));
    CHECK(faults==0);
    CHECK(g_vehicleRecoilFrame.valid && !g_vehicleRecoilFrame.pivotOk[0]);
    // A fresh state still has its pivot read (here from a readable array).
    alignas(16) static unsigned char nodes[8*0x110]{};
    reinterpret_cast<float*>(nodes+3*0x110+0xB0)[12]=1.5f;
    state.nodes=nodes;state.seen=GetTickCount64();
    AcquireSRWLockExclusive(&g_vehicleRecoilLock);g_vehicleRecoilDraw=state;ReleaseSRWLockExclusive(&g_vehicleRecoilLock);
    g_vehicleRecoilFrame={};
    VehicleRecoilDraw(other,nullptr,0,nullptr);
    CHECK(faults==0 && g_vehicleRecoilFrame.pivotOk[0] && g_vehicleRecoilFrame.pivot[0][0]==1.5f);
    RemoveVectoredExceptionHandler(handler);
    g_vehicleRecoilOn=recoil;g_vehicleRecoilFrame=savedFrame;
    AcquireSRWLockExclusive(&g_vehicleRecoilLock);g_vehicleRecoilDraw=savedState;ReleaseSRWLockExclusive(&g_vehicleRecoilLock);
    VirtualFree(reserved,0,MEM_RELEASE);
}
// Fencer shoulder weapons that fire straight ahead (the mortars): which ones,
// by the real vtables and the launch vector at weapon+0x350; the shell turned
// from its cone's input onto the hand's aim; the guide line's throw turned the
// same way with the game's start and owner motion kept, in the drawn arc and
// in the landing rays. The dip is the one measured on 2026-10-09: 12 degrees.
static float* g_seenVelocity=nullptr;static float g_seenVelocityCopy[3]{};
static void* __fastcall FakeGuideArc(void*,float*,float* velocity,float*) {
    for(int j=0;j<3;++j) g_seenVelocityCopy[j]=velocity[j];g_seenVelocity=velocity;return nullptr;
}
static float g_seenRay[2][3]{};
static void* __fastcall FakeGuideRay(void*,void*,unsigned char* items,int,int) {
    std::memcpy(g_seenRay[0],items,12);std::memcpy(g_seenRay[1],items+0x10,12);return nullptr;
}
// hand_aim_sync.h 6 and fencer_dual.h FencerShieldBashTurn (2026-10-27): a
// straight shoulder weapon's send goes out on the hand's aim, not the game's
// dipped muzzle, and a shield's reflect field is turned onto its hand's aim.
static float g_sentDir[3]{},g_sentAt[3]{};
static int g_sends=0;
static void __fastcall FakeShotSend(void* weapon,int index,unsigned,unsigned) {
    ++g_sends;
    unsigned char* entry=DualAt<unsigned char*>(weapon,0x1D0)+index*0xF0;
    for(int j=0;j<3;++j) { g_sentDir[j]=reinterpret_cast<const float*>(entry+0x70)[j]; g_sentAt[j]=reinterpret_cast<const float*>(entry+0x80)[j]; }
}
static void CheckShoulderAndShieldSends() {
    auto angle=[](const float* a,const float* b){float c=a[0]*b[0]+a[1]*b[1]+a[2]*b[2];return std::acos(std::clamp(c,-1.0f,1.0f));};
    alignas(16) static unsigned char weapon[0x1000]{},entries[0xF0]{},owner[0x2000]{},shield[0x1000]{},attachment[0xF0]{};
    const bool shoulder0=g_fencerShoulder[0],shoulder1=g_fencerShoulder[1],active=g_fencerActive.load(),sync=g_handAimSync;
    void* const was0=g_fencerWeapons[0].load();void* const was1=g_fencerWeapons[1].load();
    const auto sendWas=g_shotSendOriginal;const auto tickWas=g_dualTick;
    FencerShadow savedShadow{};AcquireSRWLockShared(&g_fencerShadowLock);savedShadow=g_fencerShadow;ReleaseSRWLockShared(&g_fencerShadowLock);
    AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadow={};g_fencerShadow.valid=true;ReleaseSRWLockExclusive(&g_fencerShadowLock);
    const float ahead[3]={0,0,1},straight[4]={0,0,1,1};
    // A light mortar on the left shoulder; its muzzle dipped 12 degrees by the barrel's animation.
    DualAt<void*>(weapon,0)=g_image.base+0x17E3F18;            // Weapon_HeavyShoot
    std::memcpy(weapon+0x350,straight,16);
    DualAt<void*>(weapon,0x120)=owner;
    DualAt<unsigned char*>(weapon,0x1D0)=entries;DualAt<std::uint64_t>(weapon,0x1E0)=1;
    const float dip=12*0.01745329f;
    const float r0[4]={1,0,0,0},r1[4]={0,std::cos(dip),std::sin(dip),0},r2[4]={0,-std::sin(dip),std::cos(dip),0},at[4]={5,1,-3,1};
    for(int m=0;m<2;++m) {
        std::memcpy(entries+0x50+m*0x40,r0,16);std::memcpy(entries+0x60+m*0x40,r1,16);std::memcpy(entries+0x70+m*0x40,r2,16);
    }
    std::memcpy(entries+0x80,at,16);
    unsigned char before[0xF0];std::memcpy(before,entries,sizeof before);
    g_fencerActive=true;g_fencerWeapons[0].store(weapon);g_fencerWeapons[1].store(nullptr);
    g_fencerShoulder[0]=true;g_fencerShoulder[1]=false;g_handAimSync=true;g_dualTick={};
    float dir[3]{};
    CHECK(HandAimShoulderDirection(weapon,dir) && angle(dir,ahead)<1e-5f);
    g_shotSendOriginal=FakeShotSend;g_sends=0;
    const auto turnsBefore=g_handAimShoulderSends.load();
    HookShotSend(weapon,0,0,0);
    CHECK(g_sends==1 && angle(g_sentDir,ahead)<1e-4f);                         // sent along the aim, not 12 degrees under it
    CHECK(g_sentAt[0]==5 && g_sentAt[1]==1 && g_sentAt[2]==-3);               // from where the game put it
    CHECK(!std::memcmp(before,entries,sizeof before));                        // the muzzle is the game's again after
    CHECK(g_handAimShoulderSends.load()==turnsBefore+1);
    // In a hand (not on a shoulder) it is not this: the send goes as before (no tick, no turn).
    g_fencerShoulder[0]=false;
    CHECK(!HandAimShoulderDirection(weapon,dir));
    g_sends=0;HookShotSend(weapon,0,0,0);
    CHECK(g_sends==1 && angle(g_sentDir,r2)<1e-5f && g_handAimShoulderSends.load()==turnsBefore+1);
    g_fencerShoulder[0]=true;
    // The javelins' designed lob is not this either.
    const float javelin[4]={0,1,1,1};std::memcpy(weapon+0x350,javelin,16);
    CHECK(!HandAimShoulderDirection(weapon,dir));
    std::memcpy(weapon+0x350,straight,16);
    // A reflector in the left hand: its discharge 30 degrees up off the shadow's
    // aim is turned onto it, both matrices, the point kept; a mortar is not turned.
    DualAt<void*>(shield,0)=g_image.base+0x17E51A0;            // Weapon_Shield
    std::memcpy(shield+0x350,straight,16);
    const float up=30*0.01745329f;
    const float s1[4]={0,std::cos(up),-std::sin(up),0},s2[4]={0,std::sin(up),std::cos(up),0},sat[4]={1,2,3,1};
    for(int m=0;m<2;++m) {
        std::memcpy(attachment+0x50+m*0x40,r0,16);std::memcpy(attachment+0x60+m*0x40,s1,16);std::memcpy(attachment+0x70+m*0x40,s2,16);
    }
    std::memcpy(attachment+0x80,sat,16);
    const auto bashes=g_fencerBashTurns[0].load();
    CHECK(FencerShieldBashTurn(shield,0,owner,attachment));
    float fired[3]{};
    CHECK(DualFireDirection(shield,attachment,fired) && angle(fired,ahead)<1e-4f);
    CHECK(angle(reinterpret_cast<const float*>(attachment+0xB0),ahead)<1e-4f);  // the second matrix's row 2 too
    CHECK(reinterpret_cast<const float*>(attachment+0x80)[0]==1 && reinterpret_cast<const float*>(attachment+0x80)[2]==3);
    CHECK(g_fencerBashTurns[0].load()==bashes+1 && std::fabs(g_fencerBashTurnDeg[0].load()-30)<0.01f);
    unsigned char mortar[0xF0];std::memcpy(mortar,entries,sizeof mortar);
    CHECK(!FencerShieldBashTurn(weapon,0,owner,entries) && !std::memcmp(mortar,entries,sizeof mortar));
    // The right hand: the soldier's own smoothed aim (+0x1240: pitch, yaw), here 0.5 rad to the side.
    const float smooth[4]={0,0.5f,0,0};std::memcpy(owner+0x1240,smooth,16);
    for(int m=0;m<2;++m) { std::memcpy(attachment+0x60+m*0x40,s1,16);std::memcpy(attachment+0x70+m*0x40,s2,16); }
    CHECK(FencerShieldBashTurn(shield,1,owner,attachment));
    const float side[3]={std::sin(0.5f),0,std::cos(0.5f)};
    CHECK(DualFireDirection(shield,attachment,fired) && angle(fired,side)<1e-4f);
    // Put back.
    g_shotSendOriginal=sendWas;g_dualTick=tickWas;g_handAimSync=sync;
    g_fencerShoulder[0]=shoulder0;g_fencerShoulder[1]=shoulder1;g_fencerActive=active;g_fencerWeapons[0].store(was0);g_fencerWeapons[1].store(was1);
    AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadow=savedShadow;ReleaseSRWLockExclusive(&g_fencerShadowLock);
}
// hand_aim_sync.h 7 (2026-11-03): a gun of the boarded Nix goes out to the
// others turned by its arm's turn about the shoulder, exactly as NixArmFire
// then fires it here; the muzzle is the game's again after. A stale turn,
// another weapon, HandAimSync=0 or NixArmAim=0 send the game's own muzzle.
static float g_nixFiredDir[3]{},g_nixFiredAt[3]{};
static int g_nixFires=0;
static void __fastcall FakeNixFire(void* weapon,unsigned index,void*,void*,bool) {
    ++g_nixFires;
    unsigned char* entry=DualAt<unsigned char*>(weapon,0x1D0)+index*0xF0;
    for(int j=0;j<3;++j) { g_nixFiredDir[j]=reinterpret_cast<const float*>(entry+0x70)[j]; g_nixFiredAt[j]=reinterpret_cast<const float*>(entry+0x80)[j]; }
}
static void CheckNixArmSend() {
    alignas(16) static unsigned char gun[0x1000]{},entries[2*0xF0]{},other[0x1000]{},otherEntries[0xF0]{},nodes[4*0x110]{};
    const bool armOn=g_nixArmAimOn,sync=g_handAimSync;
    const auto sendWas=g_shotSendOriginal;const auto fireWas=g_dualFire;const auto tickWas=g_dualTick;
    NixArmShared savedShared{};AcquireSRWLockShared(&g_nixArmLock);savedShared=g_nixArmShared;ReleaseSRWLockShared(&g_nixArmLock);
    NixArmMemo savedMemo[kVehicleRecoilWeapons]{};
    AcquireSRWLockExclusive(&g_nixArmMemoLock);
    for(unsigned i=0;i<kVehicleRecoilWeapons;++i) { savedMemo[i]=g_nixArmMemo[i];g_nixArmMemo[i]={}; }
    ReleaseSRWLockExclusive(&g_nixArmMemoLock);
    // A two-barrel gun firing its second barrel: the barrel straight ahead (+Z), its muzzle at (2,1,5).
    const float ahead[4]={0,0,1,0},identity[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}},at[4]={2,1,5,1};
    for(auto* w:{gun,other}) std::memcpy(w+0x350,ahead,16);
    DualAt<unsigned char*>(gun,0x1D0)=entries;DualAt<std::uint64_t>(gun,0x1E0)=2;
    DualAt<unsigned char*>(other,0x1D0)=otherEntries;DualAt<std::uint64_t>(other,0x1E0)=1;
    for(unsigned char* e:{entries,entries+0xF0,otherEntries}) for(int m=0;m<2;++m) {
        std::memcpy(e+0x50+m*0x40,identity,sizeof identity);std::memcpy(e+0x80+m*0x40,at,16);
    }
    // The shoulder (node 2) at (1,1,0); the arm turned 15 degrees to the right (row vectors, v M).
    const float pivotAt[4]={1,1,0,1};std::memcpy(nodes+2*0x110+0xB0+48,pivotAt,16);
    const float t=15*0.01745329f,c=std::cos(t),s=std::sin(t);
    const float M[3][3]={{c,0,-s},{0,1,0},{s,0,c}};
    NixArmShared shared{};shared.nodes=nodes;shared.nodeCount=4;shared.weapons[0]=gun;shared.part[0]=0;shared.weaponCount=1;
    shared.pivot[0]=2;shared.at=GetTickCount64();
    AcquireSRWLockExclusive(&g_nixArmLock);g_nixArmShared=shared;ReleaseSRWLockExclusive(&g_nixArmLock);
    auto memo=[&](ULONGLONG when){
        AcquireSRWLockExclusive(&g_nixArmMemoLock);
        g_nixArmMemo[0]={};g_nixArmMemo[0].weapon=gun;std::memcpy(g_nixArmMemo[0].turn,M,sizeof M);
        g_nixArmMemo[0].turnAt=when;g_nixArmMemo[0].turnValid=true;
        ReleaseSRWLockExclusive(&g_nixArmMemoLock);
    };
    memo(GetTickCount64());
    g_nixArmAimOn=true;g_handAimSync=true;g_dualTick={};
    g_shotSendOriginal=FakeShotSend;g_dualFire=FakeNixFire;
    unsigned char before[2*0xF0];std::memcpy(before,entries,sizeof before);
    const float wantDir[3]={s,0,c};
    const float wantAt[3]={1+(1*c+5*s),1,0+(-1*s+5*c)};
    auto near3=[](const float* a,const float* b){return std::fabs(a[0]-b[0])<1e-4f && std::fabs(a[1]-b[1])<1e-4f && std::fabs(a[2]-b[2])<1e-4f;};
    const auto sendsBefore=g_handAimNixSends.load();
    g_sends=0;HookShotSend(gun,1,0,0);
    CHECK(g_sends==1 && near3(g_sentDir,wantDir) && near3(g_sentAt,wantAt));     // turned about the shoulder
    CHECK(!std::memcmp(before,entries,sizeof before));                           // the game's muzzle again after
    CHECK(g_handAimNixSends.load()==sendsBefore+1);
    // The shot fired here takes the very same turn.
    g_nixFires=0;
    CHECK(NixArmFire(gun,1,nullptr,nullptr,true));
    CHECK(g_nixFires==1 && near3(g_nixFiredDir,g_sentDir) && near3(g_nixFiredAt,g_sentAt));
    CHECK(!std::memcmp(before,entries,sizeof before));
    // Its muzzle flash, prepared once the entry is the game's again, takes the same turn (NixArmFlash, 2026-11-20:
    // the Eiren's laser flash stood on the game's barrel as a second beam), through the flash hook's own gate: a
    // MuzzleFlash01 (or 02) whose parent is the gun; not an EFS flash, not one already on the turned barrel.
    const auto* gameBarrel=reinterpret_cast<const edf6vr::Matrix*>(entries+0xF0+0x50);
    {
        alignas(16) edf6vr::Matrix flash{},viaHook{};
        CHECK(NixArmFlash(gun,gameBarrel,flash) && near3(flash.m[2],g_sentDir) && near3(flash.m[3],g_sentAt));
        CHECK(!std::memcmp(before,entries,sizeof before));   // the entry itself is left alone
        alignas(16) static unsigned char effect[0x200]{};
        *reinterpret_cast<void**>(effect)=g_image.base+0x17A6478;*reinterpret_cast<void**>(effect+0x38)=gun;
        CHECK(PrepareNixFlash(effect+0x130,gameBarrel,viaHook) && !std::memcmp(&viaHook,&flash,sizeof flash));
        *reinterpret_cast<void**>(effect)=g_image.base+0x17A6578;
        CHECK(PrepareNixFlash(effect+0x130,gameBarrel,viaHook) && !std::memcmp(&viaHook,&flash,sizeof flash));
        *reinterpret_cast<void**>(effect)=g_image.base+0x17A6068;
        CHECK(!PrepareNixFlash(effect+0x130,gameBarrel,viaHook));
        CHECK(!PrepareNixFlash(effect+0x20,gameBarrel,viaHook) && !PrepareNixFlash(effect+0x130,nullptr,viaHook));
        AcquireSRWLockExclusive(&g_nixArmMemoLock);g_nixArmMemo[0].have=true;g_nixArmMemo[0].written[1]=flash;ReleaseSRWLockExclusive(&g_nixArmMemoLock);
        CHECK(!NixArmFlash(gun,&flash,viaHook));
        AcquireSRWLockExclusive(&g_nixArmMemoLock);g_nixArmMemo[0].have=false;ReleaseSRWLockExclusive(&g_nixArmMemoLock);
        CHECK(!NixArmFlash(other,gameBarrel,viaHook));
    }
    // Sent as the game has it: a stale turn, a weapon of no machine, HandAimSync=0, NixArmAim=0.
    const float plainDir[3]={0,0,1};
    memo(GetTickCount64()-1000);
    g_sends=0;HookShotSend(gun,1,0,0);
    CHECK(g_sends==1 && near3(g_sentDir,plainDir) && near3(g_sentAt,at));
    { alignas(16) edf6vr::Matrix flash{}; CHECK(!NixArmFlash(gun,gameBarrel,flash)); }   // a stale turn: the game's flash
    memo(GetTickCount64());
    g_sends=0;HookShotSend(other,0,0,0);
    CHECK(g_sends==1 && near3(g_sentDir,plainDir));
    g_handAimSync=false;g_sends=0;HookShotSend(gun,1,0,0);
    CHECK(g_sends==1 && near3(g_sentDir,plainDir));
    g_handAimSync=true;g_nixArmAimOn=false;g_sends=0;HookShotSend(gun,1,0,0);
    CHECK(g_sends==1 && near3(g_sentDir,plainDir) && !NixArmFire(gun,1,nullptr,nullptr,true));
    { alignas(16) edf6vr::Matrix flash{}; CHECK(!NixArmFlash(gun,gameBarrel,flash)); }   // NixArmAim=0
    CHECK(g_handAimNixSends.load()==sendsBefore+1 && !std::memcmp(before,entries,sizeof before));
    // Put back.
    g_nixArmAimOn=armOn;g_handAimSync=sync;g_shotSendOriginal=sendWas;g_dualFire=fireWas;g_dualTick=tickWas;
    AcquireSRWLockExclusive(&g_nixArmLock);g_nixArmShared=savedShared;ReleaseSRWLockExclusive(&g_nixArmLock);
    AcquireSRWLockExclusive(&g_nixArmMemoLock);
    for(unsigned i=0;i<kVehicleRecoilWeapons;++i) g_nixArmMemo[i]=savedMemo[i];
    ReleaseSRWLockExclusive(&g_nixArmMemoLock);
}
// fencer_dual.h HookFencerSecondary (2026-10-27): a left weapon's dash or jump
// runs with the soldier's own aims, then the shadow goes back; other
// secondaries and the right hand keep what the tick gave them.
static float g_secondarySawYaw=0;
static unsigned char* g_secondarySoldier=nullptr;
static int g_secondaryCalls=0;
static void __fastcall FakeSecondary(void*) {
    ++g_secondaryCalls;
    g_secondarySawYaw=*reinterpret_cast<const float*>(g_secondarySoldier+0x1244);
    *reinterpret_cast<float*>(g_secondarySoldier+0x1244)+=0.25f;   // the dash turns the soldier
}
static void CheckFencerSecondary() {
    alignas(16) static unsigned char fencerBody[0x2000]{},left[0x1000]{},right[0x1000]{};
    const bool active=g_fencerActive.load();void* const was0=g_fencerWeapons[0].load();void* const was1=g_fencerWeapons[1].load();
    const auto originalWas=g_secondaryOriginal;
    g_fencerActive=true;g_fencerWeapons[0].store(left);g_fencerWeapons[1].store(right);
    const float native[8]={0.1f,1.0f,0,0,0.1f,1.0f,0,0},shadow[8]={-0.2f,2.0f,0,0,-0.2f,2.0f,0,0};
    std::memcpy(fencerBody+0x1230,shadow,32);
    std::memcpy(g_fencerSwapSaved,native,32);
    g_fencerSwapSoldier=fencerBody;g_fencerSwapLive=true;
    g_secondarySoldier=fencerBody;g_secondaryOriginal=FakeSecondary;
    const auto before=g_fencerSecondaryNative.load();
    DualAt<int>(left,0x690)=5;                                  // dash
    g_secondaryCalls=0;HookFencerSecondary(left);
    CHECK(g_secondaryCalls==1 && g_secondarySawYaw==1.0f);      // the game's yaw, not the left hand's 2.0
    CHECK(DualAt<float>(fencerBody,0x1244)==2.0f && DualAt<float>(fencerBody,0x1240)==-0.2f);   // the shadow back for the rest of the tick
    CHECK(g_fencerSwapSaved[5]==1.25f);                         // the turn the dash made stays the game's
    CHECK(g_fencerSecondaryNative.load()==before+1);
    DualAt<int>(left,0x690)=4;                                  // jump: the same
    HookFencerSecondary(left);
    CHECK(g_secondarySawYaw==1.25f && DualAt<float>(fencerBody,0x1244)==2.0f);
    DualAt<int>(left,0x690)=1;                                  // zoom: the left aim
    HookFencerSecondary(left);
    CHECK(g_secondarySawYaw==2.0f);
    std::memcpy(fencerBody+0x1230,shadow,32);
    DualAt<int>(right,0x690)=5;                                 // the right hand's: as the game had it
    HookFencerSecondary(right);
    CHECK(g_secondarySawYaw==2.0f);
    std::memcpy(fencerBody+0x1230,shadow,32);
    g_fencerSwapLive=false;DualAt<int>(left,0x690)=5;           // outside the left tick: untouched
    HookFencerSecondary(left);
    CHECK(g_secondarySawYaw==2.0f && g_fencerSecondaryNative.load()==before+2 && g_secondaryCalls==5);
    // On the real image: the call at 693939 and the jumps at 692449 / 693270.
    g_secondaryOriginal=originalWas;
    CHECK(g_image.base[0x693939]==0xE8 && g_image.base[0x692449]==0xE9 && g_image.base[0x693270]==0xE9);
    CHECK(InstallFencerSecondaryHook()==3 && g_secondaryOriginal==reinterpret_cast<SecondaryDispatch>(g_image.base+0x698570));
    CHECK(InstallFencerSecondaryHook()==0);                     // the sites no longer reach 698570
    g_fencerSwapSoldier=nullptr;
    g_fencerActive=active;g_fencerWeapons[0].store(was0);g_fencerWeapons[1].store(was1);
}
// fencer_dual.h FencerGuardTest (2026-11-01): each guarding shield is a fan of
// its own angle on its own hand; only the shields that hold a hit cut it and
// pay for it; an explosion and a repeated hit stay the game's.
static int g_guardCalls=0,g_drains[2]{};
static float g_hitYaw=0,g_hitDamage=0;
static bool g_hitExplosion=false;
static unsigned char* g_guardShields[2]{};
static bool FakeGuard(void* who,const float* from,float limit) {   // 5957C0 as read: a fan of +0x1A38 round +0x1244
    ++g_guardCalls;
    const float guard=DualAt<float>(who,0x1A38),yaw=DualAt<float>(who,0x1244);
    if(!(guard>0)) return false;
    return std::fabs(std::remainder(from[0]-yaw,6.28318530718f))<limit*guard;
}
static std::uintptr_t __fastcall FakeGuardDamage(void* who,void* info) {   // 599650 as read
    if(static_cast<unsigned char*>(info)[0x60]&0x40) return 1;
    const float from[4]={g_hitYaw,0,0,0};
    const bool blocked=g_hitExplosion?DualAt<float>(who,0x1A38)>0:HookGuardTestDamage(who,from,1.0f);
    if(blocked) g_hitDamage*=DualAt<float>(who,0x1A3C);
    return 1;
}
static void __fastcall FakeShieldDrain(void* shield,float) {
    for(unsigned h=0;h<2;++h) if(shield==g_guardShields[h]) ++g_drains[h];
}
static void CheckFencerGuardFans() {
    alignas(16) static unsigned char fencer[0x2200]{},left[0x1000]{},right[0x1000]{},info[0x80]{};
    const bool active=g_fencerActive.load();void* const was0=g_fencerWeapons[0].load();void* const was1=g_fencerWeapons[1].load();
    WeaponHoldCommand savedLeft{},savedRight{};
    AcquireSRWLockShared(&g_fencerHandLock);savedLeft=g_fencerLeft;savedRight=g_fencerRight;ReleaseSRWLockShared(&g_fencerHandLock);
    FencerShadow savedShadow{};AcquireSRWLockShared(&g_fencerShadowLock);savedShadow=g_fencerShadow;ReleaseSRWLockShared(&g_fencerShadowLock);
    const auto guardWas=g_guardOriginal;const auto damageWas=g_guardDamageOriginal;const auto drainWas=g_shieldDrainOriginal;
    const FencerGuardHit hitWas=g_fencerGuardHit;
    g_guardOriginal=FakeGuard;g_guardDamageOriginal=FakeGuardDamage;g_shieldDrainOriginal=FakeShieldDrain;
    g_guardShields[0]=left;g_guardShields[1]=right;
    const float half=1.5707963f;
    // Two shields, 70% cut and 0.79 rad each; arms spread: left hand -90 degrees, right +90.
    for(unsigned char* s:{left,right}) {
        DualAt<void*>(s,0)=g_image.base+0x17E51A0;DualAt<void*>(s,0x120)=fencer;
        DualAt<unsigned>(s,0xEE0)=0x18;DualAt<float>(s,0xEF0)=0.3f;DualAt<float>(s,0xEF4)=0.79f;   // 696210 with r8 = 1: bits 8 and 16
    }
    DualAt<float>(fencer,0x1AA4)=0;DualAt<float>(fencer,0x1244)=half;
    DualAt<float>(fencer,0x1A38)=1.58f;DualAt<float>(fencer,0x1A3C)=0.09f;   // as 59ABB0 made them: summed, multiplied
    g_fencerActive=true;g_fencerWeapons[0].store(left);g_fencerWeapons[1].store(right);
    WeaponHoldCommand l{},r{};l.soldier=fencer;l.weapon=left;r.soldier=fencer;r.weapon=right;
    AcquireSRWLockExclusive(&g_fencerHandLock);g_fencerLeft=l;g_fencerRight=r;ReleaseSRWLockExclusive(&g_fencerHandLock);
    auto shadowYaw=[](float yaw){AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadow={};g_fencerShadow.valid=true;g_fencerShadow.smooth[1]=yaw;ReleaseSRWLockExclusive(&g_fencerShadowLock);};
    shadowYaw(-half);
    g_fencerGuardHit={};
    auto hitFrom=[&](float yaw,unsigned char flags=0,bool explosion=false){
        g_hitYaw=yaw;g_hitExplosion=explosion;g_hitDamage=100;info[0x60]=flags;g_drains[0]=g_drains[1]=0;
        HookGuardDamage(fencer,info);
        if(g_hitDamage<100) { HookShieldDrain(left,100);HookShieldDrain(right,100); }   // 5985C0's toll, blocked hits only
    };
    auto close=[](float a,float b){return std::fabs(a-b)<1e-4f;};
    // From the left: the left shield holds it, cuts it by its own 70% and pays alone.
    hitFrom(-half);
    CHECK(close(g_hitDamage,30) && g_drains[0]==1 && g_drains[1]==0 && g_fencerGuardHit.caught==1);
    CHECK(close(DualAt<float>(fencer,0x1A38),1.58f) && close(DualAt<float>(fencer,0x1244),half));   // the soldier's fields as they were
    // From the right: the right one alone.
    hitFrom(half);
    CHECK(close(g_hitDamage,30) && g_drains[0]==0 && g_drains[1]==1 && close(DualAt<float>(fencer,0x1A3C),0.3f));
    // Straight ahead, between the two fans: open (one summed fan on the right hand reached it).
    hitFrom(0);
    CHECK(g_hitDamage==100 && g_drains[0]==0 && g_drains[1]==0 && close(DualAt<float>(fencer,0x1A3C),0.09f));
    // Both raised to the front: both hold it, both cuts, both pay -- the game's own.
    shadowYaw(0);DualAt<float>(fencer,0x1244)=0.1f;
    hitFrom(0.05f);
    CHECK(close(g_hitDamage,9) && g_drains[0]==1 && g_drains[1]==1 && g_fencerGuardHit.caught==3);
    // The next blocked hit repeats this one (0x40): the same shields pay.
    hitFrom(3.0f,0x40);
    CHECK(g_hitDamage==100 && g_fencerGuardHit.caught==3);
    // An explosion: blocked from any side by the game, every shield, every cut.
    shadowYaw(-half);DualAt<float>(fencer,0x1244)=half;
    hitFrom(-half);CHECK(g_fencerGuardHit.caught==1 && close(DualAt<float>(fencer,0x1A3C),0.3f));
    hitFrom(0,0,true);
    CHECK(close(g_hitDamage,9) && g_drains[0]==1 && g_drains[1]==1 && g_fencerGuardHit.caught==kFencerGuardEvery);
    // Another guard on the soldier (a full circle, cut 0.5) stays on his aim: from behind it alone holds it.
    DualAt<float>(fencer,0x1A38)=1.58f+6.2831853f;DualAt<float>(fencer,0x1A3C)=0.045f;
    hitFrom(3.1f);
    CHECK(close(g_hitDamage,50) && g_drains[0]==0 && g_drains[1]==0 && g_fencerGuardHit.caught==kFencerGuardRest);
    hitFrom(-half);
    CHECK(close(g_hitDamage,15) && g_drains[0]==1 && g_drains[1]==0);   // the left shield and the circle
    DualAt<float>(fencer,0x1A38)=1.58f;DualAt<float>(fencer,0x1A3C)=0.09f;
    // A shield not guarding is no fan; the guard it left is nobody's.
    DualAt<unsigned>(left,0xEE0)=0;DualAt<float>(fencer,0x1A38)=0.79f;DualAt<float>(fencer,0x1A3C)=0.3f;
    hitFrom(-half);CHECK(g_hitDamage==100);
    hitFrom(half);CHECK(close(g_hitDamage,30) && g_drains[1]==1);
    DualAt<unsigned>(left,0xEE0)=0x18;DualAt<float>(fencer,0x1A38)=1.58f;DualAt<float>(fencer,0x1A3C)=0.09f;
    // The soldier's +0x1AA0 scales the shields' product (bit 16) under 0.99: 0.09 * 0.5 as the game made it;
    // held by the left alone, 0.3 * 0.5.
    DualAt<float>(fencer,0x1AA0)=0.5f;DualAt<float>(fencer,0x1A3C)=0.045f;
    hitFrom(-half);CHECK(close(g_hitDamage,15) && g_drains[0]==1 && g_drains[1]==0);
    DualAt<float>(fencer,0x1AA0)=0;DualAt<float>(fencer,0x1A3C)=0.09f;
    // A guard without bit 16 (the 6A0790 kind) is the plain product: the same split.
    DualAt<unsigned>(left,0xEE0)=8;DualAt<unsigned>(right,0xEE0)=8;
    hitFrom(half);CHECK(close(g_hitDamage,30) && g_drains[0]==0 && g_drains[1]==1);
    DualAt<unsigned>(left,0xEE0)=0x18;DualAt<unsigned>(right,0xEE0)=0x18;
    // No guard at all (the game's -1): nothing blocked, the game asked as it was.
    DualAt<float>(fencer,0x1A38)=-1;DualAt<float>(fencer,0x1A3C)=1;
    g_guardCalls=0;hitFrom(-half);CHECK(g_hitDamage==100 && g_guardCalls==1);
    DualAt<float>(fencer,0x1A38)=1.58f;DualAt<float>(fencer,0x1A3C)=0.09f;
    // Someone else (an AI Fencer): the game's own test, the game's toll.
    alignas(16) static unsigned char other[0x2200]{};
    std::memcpy(other,fencer,sizeof other);
    const float from[4]={-half,0,0,0};
    g_guardCalls=0;CHECK(!HookGuardTest(other,from,1.0f) && g_guardCalls==1);   // his one summed fan, +90 +-1.58, misses -90
    DualAt<float>(other,0x1244)=-half;
    g_guardCalls=0;CHECK(HookGuardTest(other,from,1.0f) && g_guardCalls==1);
    // A shield of his after the VR Fencer's hit that the right one sat out: it pays.
    hitFrom(-half);CHECK(g_fencerGuardHit.caught==1 && g_drains[1]==0);
    DualAt<void*>(right,0x120)=other;g_drains[1]=0;HookShieldDrain(right,100);CHECK(g_drains[1]==1);
    DualAt<void*>(right,0x120)=fencer;
    // Not a VR Fencer at all: as the game has it.
    g_fencerActive=false;
    hitFrom(0);CHECK(close(g_hitDamage,9) && g_drains[0]==1 && g_drains[1]==1);
    g_fencerActive=true;
    // On the real image: the slots and the four calls.
    g_fencerGuardHit={};
    CHECK(g_image.base[0x5996A9]==0xE8 && g_image.base[0x5957BA]==0xE9);
    CHECK(InstallFencerGuardHooks()==6);
    CHECK(*reinterpret_cast<void**>(g_image.base+0x17CF5B8+0x80)==reinterpret_cast<void*>(&HookGuardDamage));
    CHECK(*reinterpret_cast<void**>(g_image.base+0x17E51A0+0xC0)==reinterpret_cast<void*>(&HookShieldDrain));
    CHECK(g_guardOriginal==reinterpret_cast<GuardTest>(g_image.base+0x5957C0) && g_shieldDrainOriginal==reinterpret_cast<ShieldDrain>(g_image.base+0x6AAD60));
    CHECK(InstallFencerGuardHooks()==0);
    // Put back.
    g_fencerGuardHit=hitWas;
    g_fencerActive=active;g_fencerWeapons[0].store(was0);g_fencerWeapons[1].store(was1);
    AcquireSRWLockExclusive(&g_fencerHandLock);g_fencerLeft=savedLeft;g_fencerRight=savedRight;ReleaseSRWLockExclusive(&g_fencerHandLock);
    AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadow=savedShadow;ReleaseSRWLockExclusive(&g_fencerShadowLock);
    (void)guardWas;(void)damageWas;(void)drainWas;
}
// fencer_dual.h FencerShieldUp (2026-11-01): a shield's up on a trailing aim is
// the wrist's roll laid against the aim's upright, never turned over however
// far the aim is from the controller.
static void CheckShieldUpOnTrailingAim() {
    const float offsetWas=g_yawOffset;g_yawOffset=0.3f;
    auto dot=[](const float* a,const float* b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
    for(const float rollDeg:{0.0f,30.0f,-50.0f}) {
        // The controller level and pointing ahead, turned about its own forward (XR -Z) by the roll.
        const float half=rollDeg*0.5f*0.01745329f;
        const edf6vr::Quat grip{0,0,std::sin(half),std::cos(half)};
        edf6vr::HeadBasis basis{};CHECK(edf6vr::HeadBasisFromXr(grip,basis));
        const auto f=edf6vr::RotateY(basis.forward,g_yawOffset);
        const float hand[3]={f.x,f.y,f.z},handYaw=basis.yaw+g_yawOffset;
        float wrist[3]{},own[3][3]{};
        CHECK(FencerHandUp(grip,hand,wrist));FencerAimFrameYaw(hand,handYaw,own);
        const float across=dot(wrist,own[0]),along=dot(wrist,own[1]);
        CHECK(std::fabs(std::fabs(across)-std::fabs(std::sin(rollDeg*0.01745329f)))<1e-3f);
        // Aims trailing the hand by ever more: a little, half a turn round, and steeply down behind.
        const float aims[][2]={{0.0f,0.2f},{0.0f,2.8f},{-1.2f,2.6f},{1.3f,-2.9f}};   // pitch up, yaw from the hand
        for(const auto& a:aims) {
            const float yaw=handYaw+a[1];
            const float dir[3]={std::sin(yaw)*std::cos(a[0]),std::sin(a[0]),std::cos(yaw)*std::cos(a[0])};
            float aim[3][3]{},up[3]{};FencerAimFrameYaw(dir,yaw,aim);
            CHECK(FencerShieldUp(grip,hand,handYaw,aim,up));
            CHECK(std::fabs(dot(up,dir))<1e-4f);                        // square to the aim
            CHECK(std::fabs(dot(up,aim[1])-along)<1e-3f && std::fabs(dot(up,aim[0])-across)<1e-3f);   // the same roll
            CHECK(dot(up,aim[1])>0.5f);                                 // upright side up: never over
        }
    }
    // FencerShieldPlace: the hand's place turned about the chest by the hand-to-aim turn.
    const float eyeWas[3]={g_eyeWorld[0],g_eyeWorld[1],g_eyeWorld[2]};
    g_eyeWorld[0]=10;g_eyeWorld[1]=2;g_eyeWorld[2]=-5;
    const float pivot[3]={10,2-kFencerShieldPivotDrop,-5};
    const float handYaw=0.4f,hand[3]={std::sin(handYaw),0,std::cos(handYaw)};
    const float grip[3]={10+0.5f*std::sin(handYaw)-0.2f*std::cos(handYaw),1.6f,-5+0.5f*std::cos(handYaw)+0.2f*std::sin(handYaw)};
    auto placeOn=[&](float pitch,float yaw,float out[3]){
        const float dir[3]={std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)};
        float aim[3][3]{};FencerAimFrameYaw(dir,yaw,aim);
        return FencerShieldPlace(grip,hand,handYaw,aim,out);
    };
    float at[3]{};
    CHECK(placeOn(0,handYaw,at) && std::fabs(at[0]-grip[0])<1e-4f && std::fabs(at[1]-grip[1])<1e-4f && std::fabs(at[2]-grip[2])<1e-4f);   // caught up: the hand
    auto reach=[&](const float* p){float d=0;for(int j=0;j<3;++j)d+=(p[j]-pivot[j])*(p[j]-pivot[j]);return std::sqrt(d);};
    for(const float lag:{0.6f,1.6f,3.0f,-2.2f}) {
        CHECK(placeOn(0,handYaw+lag,at));
        CHECK(std::fabs(reach(at)-reach(grip))<1e-4f && std::fabs(at[1]-grip[1])<1e-4f);   // round the chest, same height on a level turn
        // turned by the lag about the vertical
        const float g0=grip[0]-pivot[0],g2=grip[2]-pivot[2],a0=at[0]-pivot[0],a2=at[2]-pivot[2];
        const float turned=std::remainder(std::atan2(a0,a2)-std::atan2(g0,g2),6.28318530718f);
        CHECK(std::fabs(turned-std::remainder(lag,6.28318530718f))<1e-3f);
    }
    CHECK(placeOn(-1.0f,handYaw,at) && std::fabs(reach(at)-reach(grip))<1e-4f && at[1]<grip[1]);   // the aim pitched down: lower
    // Pointing up: the hand's ray 85 degrees up, the aim 84 degrees up but named 150 degrees round in yaw.
    // The two rays are 11 degrees apart; the shield stays by the hand and right way up.
    {
        const float hp=85*0.01745329f,ap=84*0.01745329f,ay=handYaw+150*0.01745329f;
        const float up85[3]={std::sin(handYaw)*std::cos(hp),std::sin(hp),std::cos(handYaw)*std::cos(hp)};
        const float dir[3]={std::sin(ay)*std::cos(ap),std::sin(ap),std::cos(ay)*std::cos(ap)};
        float aim[3][3]{};FencerAimFrameYaw(dir,ay,aim);
        CHECK(FencerYawTrust(up85)==0.0f && FencerYawTrust(hand)==1.0f);
        float steep[3]{};CHECK(FencerShieldPlace(grip,up85,handYaw,aim,steep));
        float apart=0;for(int j=0;j<3;++j)apart+=(steep[j]-grip[j])*(steep[j]-grip[j]);
        CHECK(std::sqrt(apart)<0.25f*reach(grip));                                    // by the hand, not round the chest
        // An up on the steep ray (its upright up, leaning back) is carried the short way onto the aim.
        float rows[3][4]={{-std::sin(handYaw)*std::sin(hp),std::cos(hp),-std::cos(handYaw)*std::sin(hp),0}};
        float onAim[3][4]={{rows[0][0],rows[0][1],rows[0][2],0}};CHECK(FencerTurnRows(onAim,up85,dir));
        float own[3][3]{};FencerAimFrameYaw(up85,handYaw,own);
        float carried[3]{};CHECK(FencerShieldCarry(rows[0],up85,own,aim,carried));
        CHECK(std::fabs(carried[0]-onAim[0][0])<1e-4f && std::fabs(carried[1]-onAim[0][1])<1e-4f && std::fabs(carried[2]-onAim[0][2])<1e-4f);
    }
    g_eyeWorld[0]=eyeWas[0];g_eyeWorld[1]=eyeWas[1];g_eyeWorld[2]=eyeWas[2];
    g_yawOffset=offsetWas;
}
// fencer_dual.h HookShieldEventFire (2026-11-01): a shield's bash on the
// animation event runs with its hand's command as its tick would have it.
static int g_eventFires=0;
static bool g_eventSawTick=false;
static void* g_eventSawWeapon=nullptr;
static unsigned g_eventSawHand=9;
static void __fastcall FakeEventFire(void*) {
    ++g_eventFires;g_eventSawTick=g_dualTick.active;g_eventSawWeapon=g_dualTick.weapon;g_eventSawHand=g_dualTick.command.handIndex;
}
static void CheckShieldEventFire(const RangerDualState& state) {
    alignas(16) static unsigned char shield[0x1000]{},gun[0x1000]{};
    const bool active=g_fencerActive.load();void* const was0=g_fencerWeapons[0].load();void* const was1=g_fencerWeapons[1].load();
    WeaponHoldCommand savedLeft{},savedRight{};
    AcquireSRWLockShared(&g_fencerHandLock);savedLeft=g_fencerLeft;savedRight=g_fencerRight;ReleaseSRWLockShared(&g_fencerHandLock);
    const auto tickWas=g_dualTick;const auto originalWas=g_shieldEventFireOriginal;
    DualAt<void*>(shield,0)=g_image.base+0x17E51A0;            // Weapon_Shield
    DualAt<void*>(gun,0)=g_image.base+0x17E3F18;               // Weapon_HeavyShoot
    WeaponHoldCommand command=state.hands[0];
    command.weapon=shield;command.tracked=true;command.fencer=true;command.refreshed=GetTickCount64();command.handIndex=0;
    CHECK(ValidateHoldCommand(command,command.model));
    auto setLeft=[](const WeaponHoldCommand& c){AcquireSRWLockExclusive(&g_fencerHandLock);g_fencerLeft=c;ReleaseSRWLockExclusive(&g_fencerHandLock);};
    g_fencerActive=true;g_fencerWeapons[0].store(shield);g_fencerWeapons[1].store(gun);setLeft(command);
    g_shieldEventFireOriginal=FakeEventFire;g_dualTick={};
    const auto bashes=g_fencerShieldEventBashes[0].load();
    // The left shield's bash: fired inside its hand's tick, and the tick put back after.
    g_eventFires=0;HookShieldEventFire(shield);
    CHECK(g_eventFires==1 && g_eventSawTick && g_eventSawWeapon==shield && g_eventSawHand==0);
    CHECK(!g_dualTick.active && g_dualTick.weapon==nullptr && g_fencerShieldEventBashes[0].load()==bashes+1);
    // Not a shield (an event-fired cannon in the other hand): as the game has it.
    HookShieldEventFire(gun);CHECK(g_eventFires==2 && !g_eventSawTick);
    // Already in its own tick: that tick as it was.
    WeaponHoldCommand inTick=command;inTick.handIndex=5;g_dualTick={inTick,shield,true};
    HookShieldEventFire(shield);CHECK(g_eventFires==3 && g_eventSawHand==5 && g_dualTick.command.handIndex==5);
    g_dualTick={};
    // A stale hand: as the game has it.
    WeaponHoldCommand stale=command;stale.refreshed=0;setLeft(stale);
    HookShieldEventFire(shield);CHECK(g_eventFires==4 && !g_eventSawTick);
    setLeft(command);
    // Not a VR Fencer: as the game has it.
    g_fencerActive=false;HookShieldEventFire(shield);CHECK(g_eventFires==5 && !g_eventSawTick);
    CHECK(g_fencerShieldEventBashes[0].load()==bashes+1);
    // The left weapon's tick: its aim comes back as the tick left it, unless it
    // came back far off (someone else wrote the soldier's aim meanwhile).
    {
        FencerShadow savedShadow{};AcquireSRWLockShared(&g_fencerShadowLock);savedShadow=g_fencerShadow;ReleaseSRWLockShared(&g_fencerShadowLock);
        auto* tickBody=static_cast<unsigned char*>(command.soldier);
        float bodyAim[8]{};std::memcpy(bodyAim,tickBody+0x1230,32);
        const float right[8]={-0.1f,2.0f,0,0,-0.1f,2.0f,0,0};std::memcpy(tickBody+0x1230,right,32);
        auto setShadow=[](float yaw){AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadow={};g_fencerShadow.valid=true;
            g_fencerShadow.target[1]=yaw;g_fencerShadow.smooth[1]=yaw;ReleaseSRWLockExclusive(&g_fencerShadowLock);};
        auto shadowYaw=[]{AcquireSRWLockShared(&g_fencerShadowLock);const float y=g_fencerShadow.smooth[1];ReleaseSRWLockShared(&g_fencerShadowLock);return y;};
        static float g_tickTurn=0;
        static unsigned char* g_tickBody=nullptr;
        g_tickBody=tickBody;
        const DualTick turnBy=[](void*,void*){*reinterpret_cast<float*>(g_tickBody+0x1244)+=g_tickTurn;*reinterpret_cast<float*>(g_tickBody+0x1234)+=g_tickTurn;};
        g_fencerActive=true;g_fencerWeapons[0].store(shield);setLeft(command);
        const auto leaks=g_fencerTickLeaks.load();
        setShadow(0.5f);g_tickTurn=0.05f;FencerWeaponTick(shield,nullptr,turnBy);
        CHECK(std::fabs(shadowYaw()-0.55f)<1e-5f && g_fencerTickLeaks.load()==leaks);
        CHECK(DualAt<float>(tickBody,0x1244)==2.0f);                    // the soldier's own aim back
        setShadow(0.5f);g_tickTurn=1.5f;FencerWeaponTick(shield,nullptr,turnBy);
        CHECK(shadowYaw()==0.5f && g_fencerTickLeaks.load()==leaks+1 && DualAt<float>(tickBody,0x1244)==2.0f);
        // Dropped for a moment: the left aim is kept, with whose it was.
        AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadowSoldier=tickBody;ReleaseSRWLockExclusive(&g_fencerShadowLock);
        const auto drops=g_fencerResets[3].load();
        ResetFencerDual(3);
        CHECK(g_fencerResets[3].load()==drops+1 && !g_fencerActive.load());
        AcquireSRWLockShared(&g_fencerShadowLock);
        CHECK(!g_fencerShadow.valid && g_fencerShadowKept.shadow.valid && g_fencerShadowKept.soldier==tickBody && g_fencerShadowKept.shadow.smooth[1]==0.5f);
        ReleaseSRWLockShared(&g_fencerShadowLock);
        std::memcpy(tickBody+0x1230,bodyAim,32);
        AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadow=savedShadow;g_fencerShadowKept={};g_fencerShadowSoldier=nullptr;ReleaseSRWLockExclusive(&g_fencerShadowLock);
        g_fencerActive=true;g_fencerWeapons[0].store(shield);g_fencerWeapons[1].store(gun);setLeft(command);
    }
    // A moment's miss in the camera update holds the hands; a long one drops them.
    {
        const auto held=g_fencerHandsHeld.load(),aiming=g_fencerHandsOffWhy[3].load();
        g_fencerHandsOffSince=0;
        CHECK(FencerHandsOff(false,false,false,true) && g_fencerHandsHeld.load()==held+1 && g_fencerHandsOffWhy[3].load()==aiming+1);
        CHECK(FencerHandsOff(false,false,false,true));                     // still inside the grace
        g_fencerHandsOffSince=GetTickCount64()-kFencerHandsOffGraceMs-50;
        CHECK(!FencerHandsOff(true,false,false,false) && g_fencerHandsHeld.load()==held+2);
        g_fencerHandsOffSince=0;
    }
    // On the real image: the tail jump at 6AAD10.
    g_shieldEventFireOriginal=originalWas;
    CHECK(g_image.base[0x6AAD10]==0xE9 && g_image.base+0x6AAD15+DualAt<std::int32_t>(g_image.base,0x6AAD11)==g_image.base+0x690BB0);
    CHECK(InstallShieldEventFire() && g_shieldEventFireOriginal==reinterpret_cast<ShieldEventFire>(g_image.base+0x690BB0));
    CHECK(!InstallShieldEventFire());                          // the jump no longer reaches 690BB0
    // Put back.
    g_dualTick=tickWas;g_fencerActive=active;g_fencerWeapons[0].store(was0);g_fencerWeapons[1].store(was1);
    AcquireSRWLockExclusive(&g_fencerHandLock);g_fencerLeft=savedLeft;g_fencerRight=savedRight;ReleaseSRWLockExclusive(&g_fencerHandLock);
}
// A Goliath ZD's recoil and reload arm motions never reach the others: the
// request is dropped where the idle arm state would act on it (5A289B), for
// this player's own laser-guided Weapon_BasicShoot and those three clips only.
static int motionEnters=0;
static void* __fastcall FakeMotionEnter(void* machine,void*,int flags) {++motionEnters;CHECK(flags==0);return machine;}
static void CheckGuidedArmHold() {
    bool changed=false;
    CHECK(InstallGuidedArmHold(changed) && changed);
    CHECK(!InstallGuidedArmHold(changed) && !changed);
    auto* base=g_image.base;
    const auto site=base+0x5A289B;
    CHECK(site[0]==0xE9);
    auto enter=reinterpret_cast<WeaponMotionEnter>(site+5+*reinterpret_cast<const std::int32_t*>(site+1));
    CHECK(reinterpret_cast<unsigned char*>(enter)!=base+0x5A0A60);
    const auto originalWas=g_weaponMotionEnter;
    CHECK(originalWas==reinterpret_cast<WeaponMotionEnter>(base+0x5A0A60));
    g_weaponMotionEnter=FakeMotionEnter;
    void* const soldierWas=g_vrSoldier;const bool vrWas=g_vrEnabled,faultWas=g_faulted,holdWas=g_guidedArmHold;
    alignas(16) static unsigned char slot[0x150]{},weapon[0x1700]{},sight[0x100]{};
    static void* wrapper[1]{};
    DualAt<void*>(sight,0)=base+0x17E2458;          // WeaponAttachment_LaserSight
    DualAt<void*>(weapon,0)=base+0x17E36E0;         // Weapon_BasicShoot
    DualAt<void*>(weapon,0x120)=soldier;DualAt<void*>(weapon,0x1650)=sight;
    DualAt<int>(weapon,0x1630)=41;DualAt<int>(weapon,0xEB8)=52;DualAt<int>(weapon,0xEBC)=53;
    wrapper[0]=weapon;DualAt<void*>(slot,0)=soldier;DualAt<void*>(slot,0x40)=wrapper;
    void* const machine=slot+0x110;
    g_vrSoldier=soldier;g_vrEnabled=true;g_faulted=false;g_guidedArmHold=true;
    const auto heldWas=g_guidedArmHeld.load();
    auto ask=[&](int clip)->bool {   // true: held (the request dropped, nothing entered)
        DualAt<std::uint16_t>(weapon,0xEC4)=0x101;DualAt<int>(weapon,0xED4)=clip;
        const int before=motionEnters;
        void* const result=enter(machine,base+0x5A2310,0);
        const bool held=motionEnters==before;
        CHECK(held?(result==nullptr && DualAt<std::uint16_t>(weapon,0xEC4)==0)
                  :(result==machine && DualAt<std::uint16_t>(weapon,0xEC4)==0x101));
        return held;
    };
    CHECK(ask(41) && ask(52) && ask(53));          // recoil, reload start, reload end
    CHECK(g_guidedArmHeld.load()==heldWas+3 && g_guidedArmLastClip.load()==53);
    CHECK(!ask(60) && !ask(-1));                   // the change motion and anything else play
    DualAt<void*>(weapon,0x1650)=nullptr;CHECK(!ask(41));
    DualAt<void*>(weapon,0x1650)=sight;DualAt<void*>(sight,0)=base+0x17E2498;CHECK(!ask(41));   // a throw guide is no laser
    DualAt<void*>(sight,0)=base+0x17E2458;DualAt<void*>(weapon,0)=base+0x17E2458;CHECK(!ask(41)); // not a BasicShoot
    DualAt<void*>(weapon,0)=base+0x17E36E0;CHECK(ask(41));
    DualAt<void*>(slot,0)=otherSoldier;DualAt<void*>(weapon,0x120)=otherSoldier;CHECK(!ask(41));  // another player's figure
    DualAt<void*>(slot,0)=soldier;CHECK(!ask(41));                                                 // owner differs
    DualAt<void*>(weapon,0x120)=soldier;CHECK(ask(41));
    DualAt<void*>(slot,0x40)=nullptr;CHECK(!ask(41));DualAt<void*>(slot,0x40)=wrapper;
    g_vrEnabled=false;CHECK(!ask(41));g_vrEnabled=true;
    g_guidedArmHold=false;CHECK(!ask(41));g_guidedArmHold=true;
    g_faulted=true;CHECK(!ask(41));g_faulted=false;
    CHECK(ask(53));
    g_weaponMotionEnter=originalWas;
    g_vrSoldier=soldierWas;g_vrEnabled=vrWas;g_faulted=faultWas;g_guidedArmHold=holdWas;
}
// The Fencer's reticles hang along the aims the weapons are drawn and fire along
// (the smoothed ones), so a recoil the pursuit has already taken off the target
// still shows; every other class keeps its aim, and the dash heading.
static void CheckFencerReticle() {
    const bool vr=g_vrEnabled,hand=g_handAiming,dual=g_dualActive.load(),active=g_fencerActive.load(),dash=g_dashAiming.load();
    const float yawWas=g_yawOffset,dashYaw=g_dashAimYaw.load();
    FencerShadow savedShadow{};AcquireSRWLockShared(&g_fencerShadowLock);savedShadow=g_fencerShadow;ReleaseSRWLockShared(&g_fencerShadowLock);
    alignas(16) static unsigned char fencer[0x2100]{},ranger[0x2100]{};
    DualAt<void*>(fencer,0)=g_image.base+0x17CF5B8;            // HeavyArmor
    DualAt<void*>(ranger,0)=g_image.base+0x17CDF28;            // AssultSoldier
    // Just after a shot with no skeleton: the target is back on the hand, the gun 8 degrees up.
    const float target[4]={0,0.5f,0,0},smooth[4]={-0.14f,0.45f,0,0};
    for(unsigned char* one:{fencer,ranger}) { std::memcpy(one+0x1230,target,16); std::memcpy(one+0x1240,smooth,16); }
    edf6vr::SoldierAim aim{}; float pitch=9,yaw=9;
    g_dashAiming=false;
    CHECK(edf6vr::ReadSoldierAim(fencer,aim) && aim.pitch==0 && aim.yaw==0.5f);
    ReticleAim(fencer,aim,pitch,yaw); CHECK(pitch==-0.14f && yaw==0.45f);
    // The very direction the right hand's shells are turned onto.
    float shell[3]{},shown[3]{};
    CHECK(FencerHandAimForward(1,fencer,shell)); FencerAimForward(pitch,yaw,shown);
    CHECK(!std::memcmp(shell,shown,sizeof(shell)));
    // A skeleton that carries the weight: the two aims are one, nothing changes.
    std::memcpy(fencer+0x1240,target,16);
    ReticleAim(fencer,aim,pitch,yaw); CHECK(pitch==0 && yaw==0.5f);
    // An unreadable smoothed aim: the target, as before.
    DualAt<float>(fencer,0x1240)=NAN;
    ReticleAim(fencer,aim,pitch,yaw); CHECK(pitch==0 && yaw==0.5f);
    // Any other class: its aim, and in a dash the heading the hand asked for.
    CHECK(edf6vr::ReadSoldierAim(ranger,aim));
    ReticleAim(ranger,aim,pitch,yaw); CHECK(pitch==0 && yaw==0.5f);
    g_dashAimYaw=1.25f; g_dashAiming=true;
    ReticleAim(ranger,aim,pitch,yaw); CHECK(pitch==0 && yaw==1.25f);
    // The left's reticle: the shadow's smoothed aim.
    g_vrEnabled=true;g_handAiming=true;g_dualActive=false;g_fencerActive=true;g_yawOffset=0.4f;
    FencerShadow left{}; left.valid=true; std::memcpy(left.target,target,16); std::memcpy(left.smooth,smooth,16);
    AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadow=left;ReleaseSRWLockExclusive(&g_fencerShadowLock);
    PublishSecondAim();
    const auto want=edf6vr::AimToReference(0.45f,static_cast<float>(g_pitchSign)*-0.14f,g_yawOffset);
    float got[3]{};
    CHECK(edf6vr::g_openxr.AimDirection2(got) && std::fabs(got[0]-want.x)<1e-5f && std::fabs(got[1]-want.y)<1e-5f && std::fabs(got[2]-want.z)<1e-5f);
    edf6vr::g_openxr.SetAimDirection2(nullptr);
    AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadow=savedShadow;ReleaseSRWLockExclusive(&g_fencerShadowLock);
    g_vrEnabled=vr;g_handAiming=hand;g_dualActive=dual;g_fencerActive=active;g_dashAiming=dash;g_dashAimYaw=dashYaw;g_yawOffset=yawWas;
}
static void CheckShoulderStraight() {
    auto angle=[](const float* a,const float* b){float c=a[0]*b[0]+a[1]*b[1]+a[2]*b[2];return std::acos(std::clamp(c,-1.0f,1.0f));};
    alignas(16) static unsigned char weapon[0x1000]{},entries[0x100]{};
    const bool shoulder0=g_fencerShoulder[0],shoulder1=g_fencerShoulder[1],active=g_fencerActive.load();
    void* const was0=g_fencerWeapons[0].load();void* const was1=g_fencerWeapons[1].load();
    FencerShadow savedShadow{};AcquireSRWLockShared(&g_fencerShadowLock);savedShadow=g_fencerShadow;ReleaseSRWLockShared(&g_fencerShadowLock);
    DualAt<void*>(weapon,0)=g_image.base+0x17E3F18;            // Weapon_HeavyShoot
    const float straight[4]={0,0,1,1},javelin[4]={0,1,1,1};
    std::memcpy(weapon+0x350,straight,16);
    g_fencerShoulder[0]=true;g_fencerShoulder[1]=false;
    CHECK(FencerStraightShoulder(0,weapon));
    CHECK(!FencerStraightShoulder(1,weapon));                  // held in a hand, not on a shoulder
    std::memcpy(weapon+0x350,javelin,16);
    CHECK(!FencerStraightShoulder(0,weapon));                  // the javelins' designed lob stays
    std::memcpy(weapon+0x350,straight,16);
    DualAt<void*>(weapon,0)=g_image.base+0x17E40A0;            // Weapon_HomingShoot
    CHECK(!FencerStraightShoulder(0,weapon));
    DualAt<void*>(weapon,0)=g_image.base+0x17E3F18;
    // The left hand's aim: the shadow's smoothed aim, level and straight ahead.
    AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadow={};g_fencerShadow.valid=true;ReleaseSRWLockExclusive(&g_fencerShadowLock);
    float aim[3]{};
    CHECK(FencerHandAimForward(0,nullptr,aim) && std::fabs(aim[2]-1)<1e-6f);
    // The shell: the game's aim before its cone is 12 degrees under the hand's aim;
    // the shell left 0.006 rad to the side of that. Turned from the noted input it
    // is 0.006 rad off the aim; the old turn (by the aims' own arc) kept the 12.
    const float dip=12*0.01745329f;
    const float dipped[3]={0,-std::sin(dip),std::cos(dip)};
    NoteSpreadInput(dipped,0.01f);
    float rows[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};
    const float side[3]={std::sin(0.006f),0,std::cos(0.006f)},ahead[3]={0,0,1};
    CHECK(FencerTurnRows(rows,ahead,side) && FencerTurnRows(rows,ahead,dipped));
    const float built[3]={rows[2][0],rows[2][1],rows[2][2]};
    const float* input=SpreadInputFor(built,GetTickCount64());
    CHECK(input && angle(input,dipped)<1e-5f);
    if(input) {
        CHECK(FencerTurnRows(rows,input,aim));
        const float shot[3]={rows[2][0],rows[2][1],rows[2][2]};
        CHECK(std::fabs(angle(shot,aim)-0.006f)<1e-3f);
    }
    CHECK(angle(built,aim)>11*0.01745329f);
    // A forearm launcher's missile (the Arm Hound): built 33 degrees off the hand's
    // aim by the discharge's carry through the forearm bone. Turned from where it
    // was built it leaves along the aim; turned from the game's aim (as a gun's
    // bullet is without a cone note) it kept the 33. With its cone's input noted,
    // the cone comes through.
    {
        const float off=33*0.01745329f;
        const float missile[3]={std::sin(off)*0.6f,std::sin(off)*0.8f,std::cos(off)};
        float rows2[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};
        CHECK(FencerTurnRows(rows2,ahead,missile));
        const float builtAt[3]={rows2[2][0],rows2[2][1],rows2[2][2]};
        CHECK(std::fabs(angle(builtAt,aim)-off)<1e-4f);
        CHECK(FencerShotTurnFrom(nullptr,true,builtAt,ahead)==builtAt && FencerShotTurnFrom(nullptr,false,builtAt,ahead)==ahead);
        CHECK(FencerShotTurnFrom(dipped,true,builtAt,ahead)==dipped && FencerShotTurnFrom(dipped,false,builtAt,ahead)==dipped);
        float turned[3][4]; std::memcpy(turned,rows2,sizeof(turned));
        CHECK(FencerTurnRows(turned,FencerShotTurnFrom(nullptr,true,builtAt,ahead),aim));
        const float leaves[3]={turned[2][0],turned[2][1],turned[2][2]};
        CHECK(angle(leaves,aim)<1e-4f);
        float kept[3][4]; std::memcpy(kept,rows2,sizeof(kept));
        CHECK(FencerTurnRows(kept,FencerShotTurnFrom(nullptr,false,builtAt,ahead),aim));    // from the aim onto the aim: no turn
        const float stays[3]={kept[2][0],kept[2][1],kept[2][2]};
        CHECK(std::fabs(angle(stays,aim)-off)<1e-4f);
    }
    // The guide: the matrices give the dipped direction (row 2 of the entry rows
    // times the +Z launch vector), the throw is 2 units a step.
    DualAt<unsigned char*>(weapon,0x1D0)=entries;
    const float r0[4]={1,0,0,0},r1[4]={0,std::cos(dip),std::sin(dip),0},r2[4]={0,-std::sin(dip),std::cos(dip),0},at[4]={5,1,-3,1};
    std::memcpy(entries+0x50,r0,16);std::memcpy(entries+0x60,r1,16);std::memcpy(entries+0x70,r2,16);std::memcpy(entries+0x80,at,16);
    DualAt<float>(weapon,0x894)=2.0f;
    g_fencerActive=true;g_fencerWeapons[0].store(weapon);g_fencerWeapons[1].store(nullptr);
    GuideDeltas d{};
    CHECK(GuideComputeDeltas(weapon,d) && d.valid && d.shiftOnly && d.ownStart && d.hand==0);
    for(int j=0;j<3;++j) CHECK(std::fabs(d.shift[j]-2*(aim[j]-dipped[j]))<1e-5f && d.delta[j]==0 && d.start[j]==at[j]);
    // The drawn arc: the game's step (throw plus 0.3 of owner motion) comes out
    // as the throw along the aim plus the same owner motion; the start is not moved.
    auto arcOriginal=g_guideArcOriginal;auto rayOriginal=g_guideRayOriginal;
    g_guideArcOriginal=FakeGuideArc;g_guideRayOriginal=FakeGuideRay;
    float start[3]={5,1,-3},velocity[3]={0.3f+2*dipped[0],2*dipped[1],2*dipped[2]},gravity[3]{0,-0.01f,0};
    g_guideLine=d;HookGuideArc(nullptr,start,velocity,gravity);g_guideLine={};
    CHECK(start[0]==5 && start[1]==1 && start[2]==-3);
    CHECK(std::fabs(g_seenVelocityCopy[0]-0.3f)<1e-5f && std::fabs(g_seenVelocityCopy[1])<1e-5f && std::fabs(g_seenVelocityCopy[2]-2)<1e-5f);
    // The first landing ray spans one step from the start: its end moves by the shift.
    alignas(16) unsigned char item[0xD0]{};
    const float first[4]={5,1,-3,1},second[4]={5+0.3f+2*dipped[0],1+2*dipped[1],-3+2*dipped[2],1};
    std::memcpy(item,first,16);std::memcpy(item+0x10,second,16);
    g_guideRay=d;g_guideRayIndex=0;g_guideRayHaveLast=false;
    HookGuideRay(nullptr,nullptr,item,1,0);
    CHECK(g_seenRay[0][0]==5 && g_seenRay[0][1]==1 && g_seenRay[0][2]==-3);
    CHECK(std::fabs(g_seenRay[1][0]-5.3f)<1e-5f && std::fabs(g_seenRay[1][1]-1)<1e-5f && std::fabs(g_seenRay[1][2]+1)<1e-5f);
    GuideRayEnd();
    // A javelin: nothing.
    std::memcpy(weapon+0x350,javelin,16);
    CHECK(!GuideComputeDeltas(weapon,d) && !d.valid);
    std::memcpy(weapon+0x350,straight,16);
    // A heavy mortar's dip, 45 degrees (2026-10-12): turned onto the aim all the same.
    const float heavy=45*0.01745329f;
    const float h1[4]={0,std::cos(heavy),std::sin(heavy),0},h2[4]={0,-std::sin(heavy),std::cos(heavy),0};
    std::memcpy(entries+0x60,h1,16);std::memcpy(entries+0x70,h2,16);
    CHECK(GuideComputeDeltas(weapon,d) && d.valid && d.shiftOnly);
    {
        const float low[3]={0,-std::sin(heavy),std::cos(heavy)};
        for(int j=0;j<3;++j) CHECK(std::fabs(d.shift[j]-2*(aim[j]-low[j]))<1e-5f);
    }
    // Matrices past a right angle from the aim are not a firing pose: nothing.
    const float wide=91*0.01745329f;
    const float f1[4]={0,std::cos(wide),std::sin(wide),0},f2[4]={0,-std::sin(wide),std::cos(wide),0};
    std::memcpy(entries+0x60,f1,16);std::memcpy(entries+0x70,f2,16);
    CHECK(!GuideComputeDeltas(weapon,d));
    g_guideArcOriginal=arcOriginal;g_guideRayOriginal=rayOriginal;
    g_fencerShoulder[0]=shoulder0;g_fencerShoulder[1]=shoulder1;g_fencerActive=active;
    g_fencerWeapons[0].store(was0);g_fencerWeapons[1].store(was1);
    AcquireSRWLockExclusive(&g_fencerShadowLock);g_fencerShadow=savedShadow;ReleaseSRWLockExclusive(&g_fencerShadowLock);
}
// lock_sight.h. The game's own test of a target against a weapon's lock-on
// frame (22DF30): rows at +0x00, the place at +0x30, the half angles at +0x40
// and +0x44, the range at +0x50.
static bool InLockCone(const unsigned char* frame,const float point[3]) {
    const auto* f=reinterpret_cast<const float*>(frame);
    const float d[3]={point[0]-f[12],point[1]-f[13],point[2]-f[14]};
    float local[3]{};
    for(int i=0;i<3;++i) local[i]=d[0]*f[i*4]+d[1]*f[i*4+1]+d[2]*f[i*4+2];
    if(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]>f[20]*f[20] || local[2]<0) return false;
    return std::fabs(std::atan2(local[0],local[2]))<=f[16] && std::fabs(std::atan2(local[1],local[2]))<=f[17];
}
static int sightBinds=0;
static void CheckLockSight(RangerDualState state) {
    const bool activeWas=g_dualActive.load(); const auto inputWas=g_dualInputAt.load(); const auto stateWas=g_dualState;
    static unsigned char gunsWere[2][sizeof(weapons[0])];
    std::memcpy(gunsWere,weapons,sizeof(gunsWere));
    // The code the two hooks stand on, as it is in the real image.
    auto* base=g_image.base;
    CHECK(base[0x694139]==0xE8 && base+0x69413E+*reinterpret_cast<const std::int32_t*>(base+0x69413A)==base+0x696710);
    CHECK(base[0x696457]==0xE8 && base+0x69645C+*reinterpret_cast<const std::int32_t*>(base+0x696458)==base+0x696710);
    static const unsigned char search[]={0x48,0x8D,0x93,0x00,0x0C,0x00,0x00};   // 696626 lea rdx,[rbx+0xC00]: the search's frame
    static const unsigned char keep[]={0x4C,0x8D,0x83,0x00,0x0C,0x00,0x00};     // 6964B3 lea r8,[rbx+0xC00]: the kept target's test
    static const unsigned char ahead[]={0x0F,0x10,0x43,0x20};                   // 22E02B movups xmm0,[rbx+0x20]: row 2 is forward
    static const unsigned char across[]={0x44,0x0F,0x2F,0x43,0x40};             // 22E122 comiss xmm8,[rbx+0x40]
    static const unsigned char upward[]={0x0F,0x2F,0x73,0x44};                  // 22E155 comiss xmm6,[rbx+0x44]
    static const unsigned char shown[]={0x80,0xBA,0xF0,0x0B,0x00,0x00,0x00};    // FC957 cmp byte [rdx+0xBF0],0: the slot's weapon
    static const unsigned char count[]={0x3B,0xB8,0x80,0x19,0x00,0x00};         // FB9C3 cmp edi,[rax+0x1980]: one sight slot per weapon slot
    CHECK(!std::memcmp(base+0x696626,search,sizeof(search)) && !std::memcmp(base+0x6964B3,keep,sizeof(keep)));
    CHECK(!std::memcmp(base+0x22E02B,ahead,sizeof(ahead)) && !std::memcmp(base+0x22E122,across,sizeof(across)) && !std::memcmp(base+0x22E155,upward,sizeof(upward)));
    CHECK(!std::memcmp(base+0xFC957,shown,sizeof(shown)) && !std::memcmp(base+0xFB9C3,count,sizeof(count)));
    // The real installation on the mapped copy; nothing of the game is run.
    CHECK(InstallLockSight()==3);
    CHECK(g_lockFrameOriginal==reinterpret_cast<LockFrame>(base+0x696710) && g_sightBind==reinterpret_cast<SightBind>(base+0xFAE90));
    CHECK(base[0x694139]==0xE8 && base+0x69413E+*reinterpret_cast<const std::int32_t*>(base+0x69413A)!=base+0x696710);
    CHECK(base[0x696457]==0xE8 && base+0x69645C+*reinterpret_cast<const std::int32_t*>(base+0x696458)!=base+0x696710);
    // The cone. 696710 as the game has it: the fire transform's rows and the weapon's place.
    g_lockFrameOriginal=[](void* w) {
        auto* b=static_cast<unsigned char*>(w);
        std::memcpy(b+0xC00,b+0x150,48); std::memcpy(b+0xC30,b+0x90,16);
    };
    auto* const leftGun=weapons[0]; auto* const rightGun=weapons[1];
    const edf6vr::Matrix backMount={{{1,0,0,0},{0,0,-1,0},{0,1,0,0},{0,1,0,1}}};    // on his back: forward is straight up
    const float place[4]={0,1,0,1};
    for(auto* gun:{leftGun,rightGun}) {
        DualAt<edf6vr::Matrix>(gun,0x150)=backMount; std::memcpy(gun+0x90,place,16);
        DualAt<float>(gun,0xC40)=0.30f; DualAt<float>(gun,0xC44)=0.20f; DualAt<float>(gun,0xC50)=500;
    }
    // The hands sixty degrees either side of straight ahead.
    const float yawLeft=1.0471976f,yawRight=-1.0471976f;
    const float aimLeft[3]={std::sin(yawLeft),0,std::cos(yawLeft)},aimRight[3]={std::sin(yawRight),0,std::cos(yawRight)};
    const float atLeft[3]={aimLeft[0]*100,1,aimLeft[2]*100},atRight[3]={aimRight[0]*100,1,aimRight[2]*100},above[3]={0,101,0};
    auto left=Command(0),right=Command(1);
    FencerAimFrameYaw(aimLeft,yawLeft,left.lockRows); left.lockFrame=true;
    FencerAimFrameYaw(aimRight,yawRight,right.lockRows); right.lockFrame=true;
    const auto laid=g_lockFramesLaid[0].load();
    // Not in a hand's tick: the game's own frame, the back mount's.
    g_dualTick={};
    HookLockFrame(leftGun);
    CHECK(InLockCone(leftGun+0xC00,above) && !InLockCone(leftGun+0xC00,atLeft));
    // In the left hand's tick: along the left hand, and only there.
    g_dualTick={left,leftGun,true};
    HookLockFrame(leftGun);
    CHECK(InLockCone(leftGun+0xC00,atLeft) && !InLockCone(leftGun+0xC00,atRight) && !InLockCone(leftGun+0xC00,above));
    CHECK(!std::memcmp(leftGun+0xC30,place,16) && g_lockFramesLaid[0].load()==laid+1);
    for(int i=0;i<3;++i) for(int j=0;j<3;++j) CHECK(DualAt<float>(leftGun,0xC00+i*16+j*4)==left.lockRows[i][j]);
    CHECK(DualAt<float>(leftGun,0xC0C)==0 && DualAt<float>(leftGun,0xC1C)==0 && DualAt<float>(leftGun,0xC2C)==0);
    // The right hand's weapon locks along the right hand at the same moment.
    g_dualTick={right,rightGun,true};
    HookLockFrame(rightGun);
    CHECK(InLockCone(rightGun+0xC00,atRight) && !InLockCone(rightGun+0xC00,atLeft));
    CHECK(InLockCone(leftGun+0xC00,atLeft));
    // Another weapon's tick, a tick without a pose, a command without a frame, a broken frame: the game's.
    g_dualTick={left,rightGun,true}; HookLockFrame(leftGun); CHECK(InLockCone(leftGun+0xC00,above));
    g_dualTick={left,leftGun,false}; HookLockFrame(leftGun); CHECK(InLockCone(leftGun+0xC00,above));
    left.lockFrame=false; g_dualTick={left,leftGun,true}; HookLockFrame(leftGun); CHECK(InLockCone(leftGun+0xC00,above));
    left.lockFrame=true; left.lockRows[2][0]=std::numeric_limits<float>::quiet_NaN();
    g_dualTick={left,leftGun,true}; HookLockFrame(leftGun); CHECK(InLockCone(leftGun+0xC00,above));
    // Pointing almost straight up, the frame is still square: the yaw holds it.
    {
        const float pitch=1.5620f,steep[3]={std::sin(0.4f)*std::cos(pitch),std::sin(pitch),std::cos(0.4f)*std::cos(pitch)};
        float rows[3][3]{};
        FencerAimFrameYaw(steep,0.4f,rows);
        for(int i=0;i<3;++i) for(int k=0;k<3;++k) {
            const float dot=rows[i][0]*rows[k][0]+rows[i][1]*rows[k][1]+rows[i][2]*rows[k][2];
            CHECK(std::fabs(dot-(i==k?1.0f:0.0f))<1e-4f);
        }
        CHECK(std::fabs(rows[2][1]-steep[1])<1e-6f && std::fabs(rows[0][1])<1e-4f);
    }
    g_dualTick={};
    // The left gun's sight in the camera's second slot. FAE90 as the game has it.
    alignas(16) static unsigned char camera[0xC00]{},alive[0x10]{},stranger[0x10]{};
    g_sightBind=[](void* slot,void* weapon) {
        ++sightBinds;
        if(DualAt<void*>(slot,0x90)==weapon) return;
        DualAt<unsigned char>(slot,0x110)=0; DualAt<unsigned char>(slot,0xA0)=0; DualAt<void*>(slot,0x90)=weapon;
    };
    auto* const second=camera+0x720+0x1F0;
    DualAt<void*>(camera,0x360)=soldier; DualAt<void*>(camera,0x358)=alive; DualAt<int>(alive,8)=1;
    g_dualState=state; g_dualActive=true; g_dualInputAt=GetTickCount64();
    g_leftSightCamera=nullptr; g_leftSightWeapon=nullptr; g_leftSightBound=false; sightBinds=0;
    CHECK(CurrentRangerPair(state,soldier));
    BindLeftSight(camera);
    CHECK(DualAt<void*>(second,0x90)==state.weapons[0] && !DualAt<void*>(camera+0x720,0x90) && g_leftSightBound.load() && sightBinds==1);
    BindLeftSight(camera); CHECK(sightBinds==1);                                    // once, not every update
    // His input no longer read (he is gone, or the game is not running him): out.
    g_dualInputAt=GetTickCount64()-1000; BindLeftSight(camera);
    CHECK(!DualAt<void*>(second,0x90) && !g_leftSightBound.load() && sightBinds==2);
    g_dualInputAt=GetTickCount64(); BindLeftSight(camera); CHECK(DualAt<void*>(second,0x90)==state.weapons[0]);
    // The camera's own reference to him dead: out.
    DualAt<int>(alive,8)=0; BindLeftSight(camera); CHECK(!DualAt<void*>(second,0x90));
    DualAt<int>(alive,8)=1; BindLeftSight(camera); CHECK(DualAt<void*>(second,0x90)==state.weapons[0]);
    // The camera on somebody else: out.
    DualAt<void*>(camera,0x360)=otherSoldier; BindLeftSight(camera); CHECK(!DualAt<void*>(second,0x90));
    DualAt<void*>(camera,0x360)=soldier; BindLeftSight(camera); CHECK(DualAt<void*>(second,0x90)==state.weapons[0]);
    // The pair put away: out.
    g_dualActive=false; BindLeftSight(camera); CHECK(!DualAt<void*>(second,0x90) && !g_leftSightBound.load());
    // A slot that holds something we did not put there is left alone, pair out or not.
    DualAt<void*>(second,0x90)=stranger; const int before=sightBinds;
    BindLeftSight(camera); CHECK(DualAt<void*>(second,0x90)==stranger);
    g_dualActive=true; g_dualInputAt=GetTickCount64(); BindLeftSight(camera);
    CHECK(DualAt<void*>(second,0x90)==stranger && !g_leftSightBound.load() && sightBinds==before);
    DualAt<void*>(second,0x90)=nullptr;
    g_leftSightCamera=nullptr; g_leftSightWeapon=nullptr; g_leftSightBound=false;
    std::memcpy(weapons,gunsWere,sizeof(gunsWere));
    g_dualState=stateWas; g_dualActive=activeWas; g_dualInputAt=inputWas;
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2)return 2;
    const auto module=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
    char reason[200]{};if(!module || !edf6vr::CheckImage(module,g_image,reason,sizeof reason))return 2;
    CHECK(CheckRangerDualProfile());
    // Steady cadence is measured per hand immediately BEFORE the next shot,
    // as HookDualFire does. Every cadence uses the full spread scale; slower
    // fire remains milder only because its actual shot history accumulates less.
    for(int rate=2;rate<=60;++rate) {
        edf6vr::RangerRecoil history{};
        for(int shot=0;shot<rate*2;++shot)history.Shot(double(shot)/rate);
        const float level=history.Level(2);
        const float oldSpread=12*level,newSpread=edf6vr::RangerRecoilSpreadDegrees(level);
        CHECK(newSpread>oldSpread);
        CHECK(std::fabs(newSpread-(rate-1)/3.0f)<.0001f);
        if(rate==60)CHECK(newSpread>19.5f && newSpread<=20);
        // Recovery remains continuous across the former protection threshold.
        float last=newSpread;
        for(int ms=1;ms<=1000;++ms) {
            const float spread=edf6vr::RangerRecoilSpreadDegrees(history.Level(2+ms/1000.0));
            CHECK(spread<=last && last-spread<.10f);last=spread;
        }
        CHECK(last==0);
    }
    float priorSpread=0;
    for(int step=0;step<=10000;++step) {
        const float spread=edf6vr::RangerRecoilSpreadDegrees(step/10000.0f);
        CHECK(spread>=priorSpread && spread-priorSpread<.004f);priorSpread=spread;
    }
    CHECK(edf6vr::RangerRecoilSpreadDegrees(1)==20);
    edf6vr::RangerRecoil fast{},slow{},idle{};
    for(int i=0;i<60;++i)fast.Shot(i/60.0);
    for(int i=0;i<10;++i)slow.Shot(i/10.0);
    CHECK(fast.Level(59/60.0)>.99f && fast.Level(1)>.98f);
    CHECK(slow.Level(1)>0 && slow.Level(1)<fast.Level(1)*.25f);
    CHECK(fast.Level(1.5)<fast.Level(1) && fast.Level(2)==0 && slow.Level(2)==0 && idle.Level(1)==0);
    // Accumulation and decay run simultaneously, with no expiry-time jump.
    CHECK(fast.Level(1.5)>.2f && fast.Level(1.5)<.3f);
    float previousLevel=fast.Level(1);
    for(int ms=1;ms<=1000;++ms) {
        const float level=fast.Level(1+ms/1000.0);
        CHECK(level<=previousLevel && previousLevel-level<.0021f);
        previousLevel=level;
    }
    edf6vr::RangerRecoil overlap{};overlap.Shot(0);
    CHECK(overlap.Level(.5)>0 && overlap.Level(.5)<overlap.Level(0));
    const auto remaining=overlap.Level(.5);overlap.Shot(.5);
    CHECK(std::fabs(overlap.Level(.5)-(remaining+1.0f/30))<.00001f);
    for(int i=0;i<1000;++i)idle.Shot(3);
    CHECK(idle.Level(3)==1 && idle.Level(4)==0); // cap and full recovery under a burst
    // Strict left shoulder, yaw-relative, with boundary hysteresis and NaN guard.
    const float head[3]={10,2,20},left[3]={10.18f,2,20},right[3]={9.82f,2,20};
    CHECK(edf6vr::InLeftShoulder(head,left,0,false));CHECK(!edf6vr::InLeftShoulder(head,right,0,false));
    const float turned[3]={10,2,19.82f};CHECK(edf6vr::InLeftShoulder(head,turned,1.57079633f,false));
    const float oldBorder[3]={10.38f,2,20};CHECK(edf6vr::InLeftShoulder(head,oldBorder,0,false));
    CHECK(!edf6vr::NearTemple(head,oldBorder,0,.18f,0,0,.15f,.05f));
    const float border[3]={10.43f,2,20};CHECK(!edf6vr::InLeftShoulder(head,border,0,false));CHECK(edf6vr::InLeftShoulder(head,border,0,true));
    const float lowShoulder[3]={10.22f,1.78f,19.96f};CHECK(edf6vr::InLeftShoulder(head,lowShoulder,0,false));
    const float frontInside[3]={10.18f,2,20.12f},frontOutside[3]={10.18f,2,20.14f};
    CHECK(edf6vr::InLeftShoulder(head,frontInside,0,false));CHECK(!edf6vr::InLeftShoulder(head,frontOutside,0,false));
    CHECK(edf6vr::InLeftShoulder(head,frontOutside,0,true));
    CHECK(edf6vr::NearTemple(head,left,0,.18f,0,0,.15f,.05f));
    CHECK(!edf6vr::InLeftShoulder(nullptr,left,0,false));CHECK(!edf6vr::InLeftShoulder(head,left,std::numeric_limits<float>::quiet_NaN(),false));
    {
        // yaw 0: side=-dx, ahead=dz. The old hTemple sphere still counts, and so
        // does anywhere behind the hHead down to the shoulder blades.
        const float hHead[3]={0,1.6f,0};
        const float hTemple[3]={.18f,1.6f,0},hOver[3]={.15f,1.4f,-.25f},hMidBack[3]={-.05f,1.25f,-.35f};
        const float hFront[3]={.15f,1.4f,.2f},hFarRight[3]={-.4f,1.4f,-.25f},hWaist[3]={.1f,.9f,-.25f},hFarBack[3]={.1f,1.4f,-.7f};
        const float hFarLeft[3]={.35f,1.4f,-.25f};   // swung out wide behind the left shoulder: not the holster
        CHECK(!edf6vr::InLeftShoulder(hHead,hFarLeft,0,false));
        CHECK(edf6vr::InLeftShoulder(hHead,hTemple,0,false));
        CHECK(edf6vr::InLeftShoulder(hHead,hOver,0,false));
        CHECK(edf6vr::InLeftShoulder(hHead,hMidBack,0,false));
        CHECK(!edf6vr::InLeftShoulder(hHead,hFront,0,false));
        CHECK(!edf6vr::InLeftShoulder(hHead,hFarRight,0,false));
        CHECK(!edf6vr::InLeftShoulder(hHead,hWaist,0,false));
        CHECK(!edf6vr::InLeftShoulder(hHead,hFarBack,0,false));
        // Facing the other way (yaw pi) the same reach, hTurned with the body, still counts.
        const float hTurned[3]={-.15f,1.4f,.25f};
        CHECK(edf6vr::InLeftShoulder(hHead,hTurned,3.14159265f,false));
        CHECK(!edf6vr::InLeftShoulder(hHead,hOver,3.14159265f,false));
        // Hysteresis: just outside on entry, still inside on the way out.
        const float hEdge[3]={.1f,1.4f,-.57f};
        CHECK(!edf6vr::InLeftShoulder(hHead,hEdge,0,false) && edf6vr::InLeftShoulder(hHead,hEdge,0,true));
    }
    edf6vr::RangerHolster holster{};
    auto step=holster.Step(true,true,false);CHECK(step.entered && !step.toggle && step.consume);
    for(int i=0;i<20;++i){step=holster.Step(true,true,false);CHECK(!step.entered && !step.toggle);}
    step=holster.Step(true,true,true);CHECK(step.toggle && !step.entered);
    step=holster.Step(true,true,true);CHECK(!step.toggle);
    step=holster.Step(true,false,true);CHECK(step.consume && !step.toggle);
    step=holster.Step(true,false,false);CHECK(!step.consume);
    step=holster.Step(true,false,true);CHECK(!step.toggle);
    step=holster.Step(true,true,true);CHECK(step.entered && !step.toggle && step.consume);
    step=holster.Step(false,false,true);CHECK(step.consume && !step.toggle);
    holster.Step(false,false,false);step=holster.Step(true,true,false);CHECK(step.entered);
    DualAt<void*>(soldier,0)=g_image.base+0x17CDF28;DualAt<unsigned>(soldier,0x314)=17;
    DualAt<void*>(soldier,0x1970)=slots;DualAt<unsigned>(soldier,0x1980)=1;
    DualAt<void*>(soldier,0x1950)=owned;DualAt<unsigned>(soldier,0x1960)=3;
    DualAt<void*>(soldier,0x910)=body;DualAt<std::uint64_t>(soldier,0x920)=2;
    DualAt<unsigned short>(slots,0x18)=1;DualAt<int>(slots,0x38)=1;DualAt<void*>(slots,0x40)=owned+1;
    edf6vr::Matrix identity={{{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}}};
    for(unsigned h=0;h<3;++h) {
        owned[h]=weapons[h];DualAt<void*>(weapons[h],0)=g_image.base+0x17E36E0;
        DualAt<void*>(weapons[h],0x120)=soldier;DualAt<int>(weapons[h],0xBE8)=5;DualAt<int>(weapons[h],0xE68)=120;DualAt<int>(weapons[h],0xE18)=20;
        if(h==2)continue;
        DualAt<void*>(weapons[h],0x1D0)=attachments[h];DualAt<std::uint64_t>(weapons[h],0x1E0)=1;
        DualAt<float>(weapons[h],0x358)=1;
        DualAt<edf6vr::Matrix>(attachments[h],0x50)=identity;DualAt<edf6vr::Matrix>(bones[h],0xB0)=identity;
        auto model=weapons[h]+edf6vr::kWeaponModelOffset;
        DualAt<void*>(model,0)=g_image.base+edf6vr::kModelVtableRva;
        DualAt<void*>(model,0xB0)=bones[h];DualAt<std::uint64_t>(model,0xC0)=2;
    }
    g_dualIndex=FakeIndex;g_dualZoom=FakeZoom;g_dualPose=FakePose;g_dualHolster=FakeHolster;
    for(auto& f:g_dualOriginals)f=FakeTick;
    RangerDualState state{};CHECK(SelectRangerPair(soldier,state));CHECK(state.weapons[0]==weapons[0] && state.weapons[1]==weapons[1]);
    CHECK(state.weapons[0]!=weapons[2]); // backpack must never become left gun
    state.hands[0]=Command(0);state.hands[1]=Command(1);
    CHECK(ValidateHoldCommand(state.hands[0],state.hands[0].model));
    g_dualState=state;g_dualActive=true;g_dualInputAt=GetTickCount64();g_dualLeftFire=true;
    for(unsigned h=0;h<2;++h)g_dualWeapons[h]=state.weapons[h];
    DualAt<unsigned char>(weapons[1],0x13E)=1;
    expectDual=true;
    for(int i=0;i<6;++i) {
        DualAt<unsigned char>(weapons[1],0x139)=1;
        HookDualWeaponTick(weapons[0],soldier);HookDualWeaponTick(weapons[1],soldier);
    }
    CHECK(ticks==12 && poses==12);CHECK(DualAt<int>(weapons[0],0xBE8)==0 && DualAt<int>(weapons[1],0xBE8)==0);
    CHECK(DualAt<int>(weapons[0],0xE68)==120 && DualAt<int>(weapons[1],0xE68)==120);
    CHECK(DualAt<int>(weapons[0],0xE18)==14 && DualAt<int>(weapons[1],0xE18)==14);
    CHECK(DualAt<unsigned char>(weapons[0],0x13E)==0 && DualAt<unsigned char>(weapons[1],0x13E)==1);
    float muzzle[3]{};CHECK(!ResolveTrackedMuzzle(weapons[0],muzzle,GetTickCount64()));
    CHECK(!ResolveTrackedMuzzle(weapons[1],muzzle,GetTickCount64())); // only discharges publish tracked muzzle
    g_holdCommand=state.hands[1];g_leftHoldCommand=state.hands[0];g_modelOriginal=FakeDraw;
    for(unsigned h=0;h<2;++h) {
        auto model=weapons[h]+edf6vr::kWeaponModelOffset;
        DualAt<void*>(model,0x1B8)=model+0xA0;DualAt<void*>(model,0xD0)=palette[h];
        palette[h][0]=palette[h][1]=identity;
        CHECK(DrawHeldWeapon(model,nullptr,2,nullptr));
        CHECK(!std::memcmp(palette[h],&identity,64));
    }
    CHECK(draws==2 && !g_insideHoldBorrow);
    CheckTickException();
    g_vrSoldier=soldier;g_vrEnabled=g_fpsEnabled=g_dualReady=true;g_dualEligible=true;g_dualEligibleAt=GetTickCount64();g_adjust=Adjusting::Off;
    DualAt<unsigned char>(soldier,0xD72)=1;DualAt<unsigned char>(soldier,0xD73)=1;
    DualAt<unsigned char>(weapons[1],0x780)=1;g_dualCancel=false;
    CHECK(!UpdateRangerDual(soldier));CHECK(zoomCalls==0);HookDualWeaponTick(weapons[1],soldier);CHECK(zoomCalls==1);
    CHECK(!DualAt<unsigned char>(soldier,0xD72) && !DualAt<unsigned char>(soldier,0xD73) && g_dualActive.load());
    DualAt<unsigned>(soldier,0x5D0)=4;CHECK(!RangerMayFire(soldier));DualAt<unsigned>(soldier,0x5D0)=0;
    DualAt<int>(soldier,0x198C)=1;CHECK(!RangerMayFire(soldier));DualAt<int>(soldier,0x198C)=0;CHECK(RangerMayFire(soldier));
    edf6vr::ControllerState controls{};controls.present[0]=controls.present[1]=true;
    g_padMode=1;g_rangerHolster={};g_gripHeld[0]=false;
    controls.trigger[0]=1;controls.squeeze[0]=1;g_padSeenButtons=0;g_padSeenLeft=0;
    const unsigned serial=g_dualToggleSerial.load();
    g_adjust=Adjusting::Off;g_adjustRequest=0;
    controls.stick[0][1]=-1;g_dualCancel=false;
    BuildPad(controls,true,head,right,left,0,true);
    CHECK(g_dualToggleSerial.load()==serial+1);CHECK(!(g_padSeenButtons&kPadLeftShoulder) && g_padSeenLeft==0);
    CHECK(edf6vr::capturedTestPad.leftY<-30000 && g_adjust==Adjusting::Off && !g_dualCancel.load());
    controls.stick[0][1]=1;
    BuildPad(controls,true,head,right,left,0,true);CHECK(g_dualToggleSerial.load()==serial+1);
    CHECK(edf6vr::capturedTestPad.leftY>30000 && !g_heightHold.active && !g_dualCancel.load());
    BuildPad(controls,true,head,right,right,0,true);CHECK(!(g_padSeenButtons&kPadLeftShoulder));
    // Do not consume the test's queued toggle until the normal exit test below.
    g_dualToggleSerial.store(serial);g_dualCancel=false;
    edf6vr::HeadBasis aim{};g_twoHandOn=g_twoHandDirValid=true;TwoHanded(aim,nullptr,nullptr);CHECK(!g_twoHandOn && !g_twoHandDirValid);
    // Original right HUD direction remains a single source; no OpenXR layer was added.
    g_dualToggleSerial.fetch_add(1);CHECK(UpdateRangerDual(soldier));CHECK(!g_dualActive.load());
    CHECK(!UpdateRangerDual(soldier)); // held input cannot repeat the sound
    expectDual=false;HookDualWeaponTick(weapons[1],soldier);HookDualWeaponTick(weapons[0],soldier);
    CHECK(holsterCalls==1);HookDualWeaponTick(weapons[0],soldier);CHECK(holsterCalls==1);
    CHECK(DualAt<int>(weapons[1],0xE68)==119 && DualAt<int>(weapons[0],0xE68)==120);
    CHECK(!ResolveTrackedMuzzle(weapons[0],muzzle,GetTickCount64()));
    g_dualInputAt=GetTickCount64();g_dualEligibleAt=GetTickCount64();
    g_dualToggleSerial.fetch_add(1);CHECK(UpdateRangerDual(soldier));CHECK(g_dualActive.load());
    CHECK(!UpdateRangerDual(soldier));
    // The reload button in dual wield (D75; the user, 2026-11-07): single wield again with the
    // toggle's sound and holster, and the press left for the game's own reload of the right gun.
    DualAt<unsigned char>(soldier,0xD72)=1;DualAt<unsigned char>(soldier,0xD75)=1;
    CHECK(UpdateRangerDual(soldier));CHECK(!g_dualActive.load());
    CHECK(DualAt<unsigned char>(soldier,0xD75)==1 && DualAt<unsigned char>(soldier,0xD72)==1);
    CHECK(g_dualCleanupWeapon.load()==weapons[0]);
    CHECK(!UpdateRangerDual(soldier));CHECK(!g_dualActive.load()); // still set next update: no second sound
    // Pressed in the update that draws the pair: drawn, and the press cleared as before.
    g_dualToggleSerial.fetch_add(1);CHECK(UpdateRangerDual(soldier));CHECK(g_dualActive.load());
    CHECK(!DualAt<unsigned char>(soldier,0xD75) && !DualAt<unsigned char>(soldier,0xD72));
    CHECK(!UpdateRangerDual(soldier));
    CheckSwitchSound();
    g_dualCancel=true;CHECK(!UpdateRangerDual(soldier));CHECK(!g_dualActive.load());
    CheckFireBoundary(state);
    // One press schedules three shots independently in BOTH hands. Release
    // after the first; scheduled shots must finish while reload stays frozen.
    burstMode=true;expectDual=true;g_dualState=state;g_dualActive=true;g_dualInputAt=GetTickCount64();
    g_dualVisibility=FakeVisibility;
    DualAt<unsigned char>(weapons[0],0x78C)=0;DualAt<unsigned char>(weapons[0],0xF30+0x480)=0;
    for(unsigned h=0;h<2;++h) {
        g_dualWeapons[h]=state.weapons[h];
        DualAt<int>(weapons[h],0xBE8)=9;DualAt<int>(weapons[h],0xE18)=0;DualAt<int>(weapons[h],0xE68)=120;
        DualAt<unsigned char>(weapons[h],0x13A)=0;
    }
    for(unsigned i=0;i<5;++i) {
        g_dualLeftFire=i==0;DualAt<unsigned char>(weapons[1],0x139)=i==0?1:0;
        HookDualWeaponTick(weapons[0],soldier);HookDualWeaponTick(weapons[1],soldier);
    }
    for(unsigned h=0;h<2;++h) {
        CHECK(burstShots[h]==3 && DualAt<int>(weapons[h],0xBE8)==6);
        CHECK(DualAt<int>(weapons[h],0xE18)==0 && DualAt<int>(weapons[h],0xE68)==120);
    }
    CHECK(visibleChanges==1 && DualAt<unsigned char>(weapons[0],0x78C)==1 && DualAt<unsigned char>(weapons[0],0xF30+0x480)==1);
    // Invoke actual EDF native holstering on an unfinished left burst. It
    // owns the burst reset, trigger latches, cooldown and ammo-on-abort policy.
    bool cleanupPatched=false;
    CHECK(edf6vr::RedirectCall(g_image.base+0x6900BF,g_image.base+0x68FF60,
        reinterpret_cast<void*>(&FakeEffectCleanup),cleanupPatched));
    nativeTestHolster=reinterpret_cast<DualZoom>(g_image.base+0x690230);
    g_dualLeftFire=true;HookDualWeaponTick(weapons[0],soldier);
    CHECK(DualAt<int>(weapons[0],0xE18)==2 && burstShots[0]==4);
    DualAt<int>(weapons[0],0x36C)=17;
    ResetRangerDual();expectDual=false;HookDualWeaponTick(weapons[0],soldier);
    CHECK(visibleChanges==2 && DualAt<unsigned char>(weapons[0],0x78C)==state.leftVisible);
    CHECK(DualAt<int>(weapons[0],0xE18)==0 && burstShots[0]==4);
    CHECK(DualAt<int>(weapons[0],0xBE8)==5 && DualAt<float>(weapons[0],0xE0C)==17);
    CHECK(!DualAt<unsigned char>(weapons[0],0x13A) && !DualAt<unsigned char>(weapons[0],0x13D));
    HookDualWeaponTick(weapons[0],soldier);CHECK(burstShots[0]==4);
    // EDF's consume-rest-on-interruption flag must remain native as well.
    DualAt<unsigned char>(weapons[0],0x13E)=1;DualAt<unsigned char>(weapons[0],0xE1C)=1;
    DualAt<int>(weapons[0],0xE18)=2;nativeTestHolster(weapons[0]);
    CHECK(DualAt<int>(weapons[0],0xBE8)==0 && DualAt<int>(weapons[0],0xE18)==0);
    DualAt<unsigned char>(weapons[0],0xE1C)=0;burstMode=false;
    CheckLockSight(state);
    // Recycled owners, changed weapon slot, and non-Ranger must all refuse.
    DualAt<unsigned>(soldier,0x314)=18;CHECK(!CurrentRangerPair(state,soldier));DualAt<unsigned>(soldier,0x314)=17;
    DualAt<void*>(slots,0x40)=owned;CHECK(!CurrentRangerPair(state,soldier));DualAt<void*>(slots,0x40)=owned+1;
    DualAt<void*>(soldier,0)=g_image.base+0x17CF5B8;CHECK(!SelectRangerPair(soldier,state));
    // Apply the real installation to the mapped copy; no native game routine is
    // executed. This verifies all 27 primary vtables and the pose call's ABI path.
    CHECK(InstallRangerDual());
    for(const auto& p:kDualWeapons)CHECK(DualAt<void*>(g_image.base+p.table,0x28)==reinterpret_cast<void*>(&HookDualWeaponTick));
    for(auto& f:g_dualOriginals)f=FakeTick;
    const int before=ticks;
    reinterpret_cast<DualTick>(DualAt<void*>(g_image.base+0x17E36E0,0x28))(weapons[2],soldier);
    CHECK(ticks==before+1);
    CheckNativeAccuracyAndVisibility();
    CheckActionVisibilityAndAudioHealth();
    CheckTrackedBoundsAndOutput();
    CheckHandAimSync();
    CheckMenuBoard();
    CheckBarrelFromCone();
    CheckRangerSecondAim();
    CheckVehicleHandAimDefaults();
    CheckVehicleRecoilStaleState();
    CheckFencerReticle();CheckShoulderStraight();
    CheckShoulderAndShieldSends();
    CheckNixArmSend();
    CheckGuidedArmHold();
    CheckFencerSecondary();
    CheckShieldEventFire(state);
    CheckFencerGuardFans();
    CheckShieldUpOnTrailingAim();
    printf("Ranger dual production checks: %d failures\n",failures);return failures?1:0;
}
