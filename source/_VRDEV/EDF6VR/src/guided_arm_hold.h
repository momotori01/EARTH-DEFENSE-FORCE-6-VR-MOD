// Included by plugin.cpp inside its private namespace, after action_weapon_visibility.h.
//
// Online friendly fire with the laser-guided rockets (the user, 2026-12-05:
// "ゴリアスZD、誤爆が頻発する。他のプレイヤーから見ると天井に向かって飛んでいるらしい" ...
// "洞窟内とかだとほぼ真上に発射されているらしい"; fix A chosen: "Aで修正して").
//
// How the others' copy of the rocket is steered, read out of the shipped code:
//  - a weapon with custom_parameter[4][0] == 1 (Weapon_BasicShoot only: the
//    six Leopard and the Ibis guided rockets and the Goliath ZD) builds a
//    WeaponAttachment_LaserSight at weapon+0x1650; its OnUpdate (6890A0) casts
//    a ray from muzzle entry 0, which follows the weapon model's nodes, which
//    68FD00 copies every frame from the soldier's animated arms_r bone;
//  - only a ray that hits something marks the target (+0xB8, point +0xC0 ->
//    target +0x29/+0x10), and MissileBullet01 steers (26A380) only at a marked
//    target. Sky leaves the rocket alone; a cave ceiling pulls it straight up;
//  - every player fires their own copy of a remote shot and steers it at the
//    laser of THEIR copy of the shooter, and the soldier sync carries the arm
//    motions (59FDB0 sends a weapon slot's motion state, its change counter and
//    weapon+0xEC8..0xED4; 592180 sets the copy to it), so that copy plays the
//    shot's recoil and the reload;
//  - those clips on P605_RANGER (research/scope/goliath_recoil_swing.py):
//    recoil_shoulder2 lifts the launcher 68 degrees within 0.1 s (the whole-body
//    variant up to 85 degrees until 2 s), the Leopards' and the Ibis' recoil_shoulder3 about
//    one degree, and the reload (shoulder_reload1, all eight weapons) holds it
//    57 degrees down at the feet for the whole reload, while the rocket lives
//    5 s with a 37.5 m blast.
// This player never saw it: laser_sight.cpp keeps their own laser on the hand.
//
// What this does: the request for those three motions (the recoil at 6956C0,
// the reload start at 693D7B and its end at 693C90 all set weapon+0xEC4 and the
// clip at +0xED4) is only acted on when the slot's idle arm state sees it and
// moves into the weapon motion state (5A2877 -> the tail jump to 5A0A60 at
// 5A289B). For this player's own laser-guided weapon and one of those three
// clips, the request is dropped there instead. The slot stays in its aim state,
// so the sync tells every other player -- modded or not -- that the figure is
// still aiming, and their copy of the laser stays on the aim this mod writes
// from the controller. The reload itself runs on the weapon's own timers
// (weapon+0xBD4, +0x22C, +0xE68) and is untouched; the weapon change motion and
// every other weapon play as before. In VR the body's arm motion is never seen.
// [VR] GuidedArmHold=0 plays them again.
using WeaponMotionEnter=void*(__fastcall*)(void* machine,void* handler,int flags);
WeaponMotionEnter g_weaponMotionEnter=nullptr;
bool g_guidedArmHold=true;   // [VR] GuidedArmHold
std::atomic<unsigned long long> g_guidedArmHeld{0},g_guidedArmPassed{0};
std::atomic<int> g_guidedArmLastClip{-1};

// The weapon whose motion the slot at `machine` (slot+0x110) is about to play,
// when it is this player's laser-guided weapon asking for its recoil or reload.
unsigned char* GuidedArmWeapon(void* machine) noexcept {
    __try {
        auto slot=static_cast<unsigned char*>(machine)-0x110;
        if(!machine || !edf6vr::Readable(slot,0x48)) return nullptr;
        void* soldier=*reinterpret_cast<void**>(slot);
        auto wrapper=*reinterpret_cast<unsigned char***>(slot+0x40);
        if(!soldier || soldier!=g_vrSoldier || !edf6vr::Readable(wrapper,8)) return nullptr;
        auto weapon=*wrapper;
        if(!weapon || !edf6vr::Readable(weapon,0x1658,true)
           || *reinterpret_cast<void**>(weapon+0x120)!=soldier
           || !edf6vr::HasType(g_image,weapon,".?AVWeapon_BasicShoot@@")) return nullptr;
        void* sight=*reinterpret_cast<void**>(weapon+0x1650);
        if(!sight || !edf6vr::HasType(g_image,sight,".?AVWeaponAttachment_LaserSight@@")) return nullptr;
        const int clip=*reinterpret_cast<const int*>(weapon+0xED4);
        if(clip<0 || (clip!=*reinterpret_cast<const int*>(weapon+0x1630)
           && clip!=*reinterpret_cast<const int*>(weapon+0xEB8)
           && clip!=*reinterpret_cast<const int*>(weapon+0xEBC))) return nullptr;
        return weapon;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
void* __fastcall HookWeaponMotionEnter(void* machine,void* handler,int flags) {
    if(g_guidedArmHold && g_vrEnabled && !g_faulted) {
        if(auto weapon=GuidedArmWeapon(machine)) {
            // As if the request had been served and run out (5A24AA): the idle
            // state keeps the slot, and the weapon asks again only for its next
            // shot or reload step.
            *reinterpret_cast<std::uint16_t*>(weapon+0xEC4)=0;
            g_guidedArmLastClip.store(*reinterpret_cast<const int*>(weapon+0xED4),std::memory_order_relaxed);
            g_guidedArmHeld.fetch_add(1,std::memory_order_relaxed);
            return nullptr;
        }
    }
    g_guidedArmPassed.fetch_add(1,std::memory_order_relaxed);
    return g_weaponMotionEnter(machine,handler,flags);
}
bool InstallGuidedArmHold(bool& changed) noexcept {
    changed=false;
    __try {
        auto* base=g_image.base;
        // 5A2870 as read: weapon = **(slot+0x40); cmp byte [weapon+0xEC4],0; je;
        // lea rcx,[slot+0x110]; xor r8d,r8d; lea rdx,[5A2310]; ...; jmp 5A0A60.
        static const unsigned char site[]={0x48,0x8B,0x47,0x40,0x48,0x8B,0x08,0x80,0xB9,0xC4,0x0E,0x00,0x00,0x00,
            0x74,0xA1,0x48,0x8D,0x8F,0x10,0x01,0x00,0x00,0x45,0x33,0xC0,0x48,0x8D,0x15,0x7F,0xFA,0xFF,0xFF,
            0x48,0x8B,0x5C,0x24,0x50,0x48,0x83,0xC4,0x30,0x5F};
        if(!base || !edf6vr::Readable(base+0x5A2870,sizeof(site)+5) || std::memcmp(base+0x5A2870,site,sizeof(site))) return false;
        g_weaponMotionEnter=reinterpret_cast<WeaponMotionEnter>(base+0x5A0A60);
        return edf6vr::RedirectJump(base+0x5A289B,base+0x5A0A60,reinterpret_cast<void*>(&HookWeaponMotionEnter),changed);
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void ReportGuidedArmHold() noexcept {
    Log("GUIDEDARM on=%d held=%llu passed=%llu lastClip=%d (recoil/reload arm motions of own laser-guided weapons kept off the sync)",
        g_guidedArmHold?1:0,g_guidedArmHeld.load(),g_guidedArmPassed.load(),g_guidedArmLastClip.load());
}
