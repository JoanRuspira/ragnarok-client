#include "GameModePacket.h"

#include "network/GronPacket.h"
#include "network/MapSendProfile.h"
#include "network/Packet.h"
#include "GameMode.h"
#include "PacketPadding.h"
#include "core/Globals.h"
#include "Types.h"
#include "core/File.h"
#include "pathfinder/PathFinder.h"
#include "session/Session.h"
#include "session/SkillActionInfo.h"
#include "session/SkillActionInfo2.h"
#include "skill/Skill.h"
#include "skill/SkillPresentation.h"
#include "item/Item.h"
#include "Mode.h"
#include "DebugLog.h"
#include "audio/Audio.h"
#include "audio/CombatHitAudio.h"
#include "lua/LuaBridge.h"
#include "ui/UIBasicInfoWnd.h"
#include "ui/UIJoinPartyAcceptWnd.h"
#include "ui/UISayDialogWnd.h"
#include "ui/UINpcMenuWnd.h"
#include "ui/UINpcInputWnd.h"

#include <cmath>
#include "ui/UIChooseSellBuyWnd.h"
#include "ui/UIEquipWnd.h"
#include "ui/UIItemCompositionWnd.h"
#include "ui/UIItemIdentifyWnd.h"
#include "ui/UIItemInfoWnd.h"
#include "ui/UIItemWnd.h"
#include "ui/UIItemPurchaseWnd.h"
#include "ui/UIItemSellWnd.h"
#include "ui/UIItemShopWnd.h"
#include "ui/UIShortCutWnd.h"
#include "ui/UIStatusWnd.h"
#include "ui/UIWindowMgr.h"
#include "world/GameActor.h"
#include "world/MsgEffect.h"
#include "world/RagEffect.h"
#include "world/World.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <functional>
#include <string>
#include <utility>
#include <vector>

class CConnection {
public:
    bool Connect(const char* ip, int port);
    void Disconnect();
};

class CRagConnection : public CConnection {
public:
    static CRagConnection* instance();
    bool SendPacket(const char* data, int len);
};

namespace {

constexpr u32 kSystemNoticeColor = 0x0080C0FFu;
constexpr u32 kActorChatBubbleBaseLifetimeMs = 3200;
constexpr u32 kActorChatBubblePerCharLifetimeMs = 90;
constexpr u32 kActorChatBubbleMinLifetimeMs = 4500;
constexpr u32 kActorChatBubbleMaxLifetimeMs = 8000;
constexpr u32 kActorNameRequestCooldownMs = 1000;
constexpr u16 kSkillIdSpellFist = 2445;
constexpr u16 kSkillIdElementalAction2 = 829;
constexpr u16 kSkillIdElementalJupitelThunder = 84;
constexpr u16 kSkillIdElementalControl = 905;
constexpr u16 kSkillIdElementalIcicle = 906;
constexpr u16 kSkillIdElementalFireball = 907;
constexpr u16 kSkillIdElementalInferno = 914;
constexpr u16 kSkillIdElementalRockTomb = 915;
constexpr u16 kSkillIdElementalHydroPump = 916;
constexpr u16 kSkillIdElementalWindSlash = 8434;
constexpr u16 kSkillIdElementalEarthSpike = 8439;
constexpr u16 kSkillIdWargTraining = 918;
constexpr u16 kSkillIdFalconry = 919;
constexpr u16 kSkillIdBookRead = 5078;
constexpr u16 kSkillIdMarionetteControl = 396;
constexpr u16 kSkillIdWindmillPoem = 2381;
constexpr int kStatusTypeMarionetteCaster = 121; // EFST_MARIONETTE_MASTER
constexpr int kStatusTypeMarionetteTarget = 122; // EFST_MARIONETTE
constexpr int kStatusTypeRollingCutter = 339; // EFST_ROLLINGCUTTER
constexpr u16 kMarionetteLinkRangeCells = 11;

PendingDisconnectAction g_pendingDisconnectAction = PendingDisconnectAction::None;
u32 g_lastLocalLevelUpEffectId = 0;
u32 g_lastLocalLevelUpEffectTick = 0;
u32 g_lastSelfLevelUpStatusTick = 0;
u32 g_lastSelfLevelUpStatusType = 0;
bool g_loggedPacketVer22NameRequestDefer = false;
bool g_localCartInfoKnown = false;
int g_localCartEffectStateMask = 0;

void RegisterHandlerIfValid(CGameModePacketRouter& router, u16 packetId, CGameModePacketRouter::Handler handler)
{
    if (packetId != 0) {
        router.Register(packetId, std::move(handler));
    }
}

void SendActorNameRequestIfNeeded(CGameMode& mode, u32 gid)
{
    if (gid == 0 || gid == g_session.m_gid) {
        return;
    }

    const ro::net::MapGameplaySendProfile& profile = ro::net::GetActiveMapGameplaySendProfile();
    if (!ro::net::IsLegacyMapGameplaySendProfile() && ro::net::GetActiveMapReceiveProfile().deferProactiveNameRequests) {
        if (!g_loggedPacketVer22NameRequestDefer) {
            DbgLog("[GameMode] deferring proactive actor name requests for packetver22 profile\n");
            g_loggedPacketVer22NameRequestDefer = true;
        }
        return;
    }

    const u32 now = GetTickCount();
    const auto timerIt = mode.m_actorNameByGIDReqTimer.find(gid);
    if (timerIt != mode.m_actorNameByGIDReqTimer.end()
        && now - timerIt->second < kActorNameRequestCooldownMs) {
        return;
    }

    bool sent = false;
    if (ro::net::IsLegacyMapGameplaySendProfile()) {
        PACKET_CZ_REQNAME_LEGACY packet{};
        packet.PacketType = profile.getCharNameRequest;
        packet.GID = gid;
        sent = CRagConnection::instance()->SendPacket(reinterpret_cast<const char*>(&packet), static_cast<int>(sizeof(packet)));
    } else {
        PACKET_CZ_REQNAME2 packet{};
        packet.PacketType = profile.getCharNameRequest;
        FillPacketPadding(packet.padding, static_cast<int>(sizeof(packet.padding)));
        packet.GID = gid;
        sent = CRagConnection::instance()->SendPacket(reinterpret_cast<const char*>(&packet), static_cast<int>(sizeof(packet)));
    }
    DbgLog("[GameMode] actor name request opcode=0x%04X gid=%u sent=%d\n",
        profile.getCharNameRequest,
        gid,
        sent ? 1 : 0);
    if (sent) {
        mode.m_actorNameByGIDReqTimer[gid] = now;
    }
}

void StartLocalPickupAnimation(CGameMode& mode, u32 objectAid);

constexpr u32 kStatusSpeed = 0;
constexpr u32 kStatusBaseExp = 1;
constexpr u32 kStatusJobExp = 2;
constexpr u32 kStatusHp = 5;
constexpr u32 kStatusMaxHp = 6;
constexpr u32 kStatusSp = 7;
constexpr u32 kStatusMaxSp = 8;
constexpr u32 kStatusStatusPoint = 9;
constexpr u32 kStatusBaseLevel = 11;
constexpr u32 kStatusSkillPoint = 12;
constexpr u32 kStatusZeny = 20;
constexpr u32 kStatusNextBaseExp = 22;
constexpr u32 kStatusNextJobExp = 23;
constexpr u32 kStatusWeight = 24;
constexpr u32 kStatusMaxWeight = 25;
constexpr u32 kStatusCartInfo = 99;
constexpr u32 kStatusStr = 13;
constexpr u32 kStatusAgi = 14;
constexpr u32 kStatusVit = 15;
constexpr u32 kStatusInt = 16;
constexpr u32 kStatusDex = 17;
constexpr u32 kStatusLuk = 18;
constexpr u32 kStatusNeedStr = 32;
constexpr u32 kStatusNeedAgi = 33;
constexpr u32 kStatusNeedVit = 34;
constexpr u32 kStatusNeedInt = 35;
constexpr u32 kStatusNeedDex = 36;
constexpr u32 kStatusNeedLuk = 37;
constexpr u32 kStatusAtk = 41;
constexpr u32 kStatusRefineAtk = 42;
constexpr u32 kStatusMatkMax = 43;
constexpr u32 kStatusMatkMin = 44;
constexpr u32 kStatusDef = 45;
constexpr u32 kStatusDefBonus = 46;
constexpr u32 kStatusMdef = 47;
constexpr u32 kStatusMdefBonus = 48;
constexpr u32 kStatusHit = 49;
constexpr u32 kStatusFlee = 50;
constexpr u32 kStatusFleeBonus = 51;
constexpr u32 kStatusCritical = 52;
constexpr u32 kStatusAspd = 53;
constexpr u32 kStatusPlusAspd = 54;
constexpr u32 kStatusJobLevel = 55;
constexpr u32 kNotifyEffectBaseLevelUp = 0;
constexpr u16 kSkillMerchantIdentify = 40;
constexpr int kEffectStateSightMask = 0x0001;
constexpr int kEffectStateRuwachMask = 0x2000;
constexpr int kEffectStatePushCartMask = 0x0008 | 0x0080 | 0x0100 | 0x0200 | 0x0400;
constexpr int kSightStateEffectId = 601;
constexpr int kHideStartEffectId = 159;
constexpr u32 kHideFadeDurationMs = 180;
constexpr u32 kPendingLocalHideSkillWindowMs = 1200;

struct PendingLocalHideSkillRequest {
    int mask = 0;
    bool expectedActive = false;
    u32 requestTick = 0;
};

PendingLocalHideSkillRequest g_pendingLocalHideSkillRequest;

int ResolveHideSkillEffectStateMask(u16 skillId)
{
    switch (skillId) {
    case kSkillIdHiding:
        return kEffectStateHidingMask;
    case kSkillIdCloaking:
        return kEffectStateCloakingMask;
    default:
        return 0;
    }
}

bool IsLocalActorId(u32 actorId)
{
    if (actorId == 0) {
        return false;
    }
    if (actorId == g_session.m_gid || actorId == g_session.m_aid) {
        return true;
    }

    CGameMode* gameMode = g_modeMgr.GetCurrentGameMode();
    return gameMode && gameMode->m_world && gameMode->m_world->m_player && gameMode->m_world->m_player->m_gid == actorId;
}

bool IsPendingLocalHideSkillRequestActive(u32 now)
{
    return g_pendingLocalHideSkillRequest.mask != 0
        && g_pendingLocalHideSkillRequest.requestTick != 0
        && now - g_pendingLocalHideSkillRequest.requestTick <= kPendingLocalHideSkillWindowMs;
}

void RefreshActorEffectStatePresentation(CGameActor* actor, int oldEffectState);

void InvalidateCartUi()
{
    if (g_windowMgr.m_equipWnd) {
        g_windowMgr.m_equipWnd->Invalidate();
    }
}

void UpdateKnownLocalCartState(bool active, int effectState = 0)
{
    g_localCartInfoKnown = true;
    if (!active) {
        g_localCartEffectStateMask = 0;
        return;
    }

    const int resolvedMask = effectState & kEffectStatePushCartMask;
    if (resolvedMask != 0) {
        g_localCartEffectStateMask = resolvedMask;
    } else if (g_localCartEffectStateMask == 0) {
        g_localCartEffectStateMask = 0x0008;
    }
}

void ApplyLocalCartStateToActor(CGameActor* actor)
{
    if (!actor || !g_localCartInfoKnown) {
        return;
    }

    const int oldEffectState = actor->m_effectState;
    int newEffectState = oldEffectState;
    const bool localCartActive = (g_localCartEffectStateMask & kEffectStatePushCartMask) != 0;
    bool needsPresentationRefresh = false;
    if (localCartActive) {
        newEffectState &= ~kEffectStatePushCartMask;
        newEffectState |= g_localCartEffectStateMask;
        needsPresentationRefresh = actor->m_cartEffect == nullptr;
    } else {
        newEffectState &= ~kEffectStatePushCartMask;
        needsPresentationRefresh = actor->m_cartEffect != nullptr;
    }

    if (newEffectState == oldEffectState && !needsPresentationRefresh) {
        return;
    }

    actor->m_effectState = newEffectState;
    const int presentationOldEffectState = (newEffectState != oldEffectState || !needsPresentationRefresh)
        ? oldEffectState
        : (localCartActive
            ? (oldEffectState & ~kEffectStatePushCartMask)
            : (oldEffectState | kEffectStatePushCartMask));
    RefreshActorEffectStatePresentation(actor, presentationOldEffectState);
    InvalidateCartUi();
    DbgLog("[GameMode] local cart fallback active=%d mask=0x%X old=0x%X new=0x%X\n",
        localCartActive ? 1 : 0,
        g_localCartEffectStateMask,
        oldEffectState,
        newEffectState);
}

void ClearPendingLocalHideSkillRequest()
{
    g_pendingLocalHideSkillRequest = {};
}

void ApplyPendingLocalHideSkillFallback(CGameActor* actor, u16 skillId)
{
    if (!actor) {
        return;
    }

    const u32 now = timeGetTime();
    if (!IsPendingLocalHideSkillRequestActive(now)) {
        ClearPendingLocalHideSkillRequest();
        return;
    }

    const int mask = ResolveHideSkillEffectStateMask(skillId);
    if (mask == 0 || g_pendingLocalHideSkillRequest.mask != mask) {
        return;
    }

    const bool isActive = (actor->m_effectState & mask) != 0;
    if (isActive == g_pendingLocalHideSkillRequest.expectedActive) {
        ClearPendingLocalHideSkillRequest();
        return;
    }

    const int oldEffectState = actor->m_effectState;
    if (g_pendingLocalHideSkillRequest.expectedActive) {
        actor->m_effectState |= mask;
        if (mask == kEffectStateHidingMask) {
            actor->m_effectState &= ~kEffectStateCloakingMask;
        } else if (mask == kEffectStateCloakingMask) {
            actor->m_effectState &= ~kEffectStateHidingMask;
        }
    } else {
        actor->m_effectState &= ~mask;
    }

    RefreshActorEffectStatePresentation(actor, oldEffectState);
    DbgLog("[GameMode] synthesized local hide state skill=%u old=%d new=%d mask=0x%X\n",
        static_cast<unsigned int>(skillId),
        oldEffectState,
        actor->m_effectState,
        static_cast<unsigned int>(mask));
    ClearPendingLocalHideSkillRequest();
}

bool HasEffectStateFlag(int effectState, int mask)
{
    return (effectState & mask) != 0;
}

int ResolveSnapshotEffectState(u32 option, u32 opt3)
{
    // opt3 is a separate namespace. Buffs such as Overthrust reuse visibility bits.
    return static_cast<int>(option != 0 ? option : (opt3 & ~static_cast<u32>(kEffectStateHiddenMask)));
}

bool IsEffectStatePushCart(int effectState)
{
    return (effectState & kEffectStatePushCartMask) != 0;
}

bool IsEffectStatePushCartChanged(int effectState, int oldEffectState)
{
    return ((effectState ^ oldEffectState) & kEffectStatePushCartMask) != 0;
}

bool IsBabyCartJob(int job)
{
    return job == 4028 || job == 4033 || job == 4041;
}

int ResolvePushCartEffectType(const CGameActor& actor)
{
    const int effectState = actor.m_effectState;
    if ((effectState & 0x0008) != 0) {
        if (actor.m_job == 23) {
            return 0x15;
        }
        if (actor.m_job == 4045) {
            return 0x1E;
        }
        return IsBabyCartJob(actor.m_job) ? 0x19 : 1;
    }
    if ((effectState & 0x0080) != 0) {
        return IsBabyCartJob(actor.m_job) ? 0x1A : 0x10;
    }
    if ((effectState & 0x0100) != 0) {
        return IsBabyCartJob(actor.m_job) ? 0x1B : 0x11;
    }
    if ((effectState & 0x0200) != 0) {
        return IsBabyCartJob(actor.m_job) ? 0x1C : 0x12;
    }
    if ((effectState & 0x0400) != 0) {
        return IsBabyCartJob(actor.m_job) ? 0x1D : 0x13;
    }
    return 0;
}

void RecordLocalHideSkillRequest(u16 skillId, u32 targetGid)
{
    const int mask = ResolveHideSkillEffectStateMask(skillId);
    if (mask == 0 || !IsLocalActorId(targetGid)) {
        return;
    }

    CGameMode* gameMode = g_modeMgr.GetCurrentGameMode();
    CGameActor* actor = gameMode && gameMode->m_world ? gameMode->m_world->m_player : nullptr;
    const bool currentlyActive = actor && (actor->m_effectState & mask) != 0;

    g_pendingLocalHideSkillRequest.mask = mask;
    g_pendingLocalHideSkillRequest.expectedActive = !currentlyActive;
    g_pendingLocalHideSkillRequest.requestTick = timeGetTime();
}

bool ActorHasAttachedEffect(const CGameActor* actor, int effectId)
{
    if (!actor) {
        return false;
    }

    for (const CRagEffect* effect : actor->m_effectList) {
        if (effect && effect->GetEffectType() == effectId) {
            return true;
        }
    }
    return false;
}

void RefreshActorEffectStatePresentation(CGameActor* actor, int oldEffectState)
{
    if (!actor) {
        return;
    }

    const int effectState = actor->m_effectState;
    const bool hidingOrCloaked = actor->IsHidingOrCloaked();
    const bool hidden = HasEffectStateFlag(effectState, kEffectStateHiddenMask);
    const bool pushCartChanged = IsEffectStatePushCartChanged(effectState, oldEffectState);
    const bool hasPushCart = IsEffectStatePushCart(effectState);
    const bool enteredInvisibility = HasEffectStateFlag(effectState & ~oldEffectState, kEffectStateInvisibleMask);
    const bool exitedHidden = HasEffectStateFlag(oldEffectState & ~effectState, kEffectStateHiddenMask);

    if (!hidingOrCloaked && enteredInvisibility) {
        actor->SendMsg(actor, 109, kHideStartEffectId, 0, 0);
        actor->LaunchEffect(kHideStartEffectId, vector3d{}, 0.0f);
        actor->StartHideFade(kHideFadeDurationMs);
    } else if (hidingOrCloaked || exitedHidden) {
        actor->CancelHideFade();
        actor->SendMsg(actor, 109, kHideStartEffectId, 0, 0);
    }

    if (!actor->IsHideFadeActive(timeGetTime())) {
        actor->m_isVisibleBody = !hidden;
        actor->m_isVisible = !hidden;
        actor->m_shadowOn = !hidden;
    }

    if (HasEffectStateFlag(effectState, kEffectStateSightMask) && !ActorHasAttachedEffect(actor, kSightStateEffectId)) {
        actor->LaunchEffect(kSightStateEffectId, vector3d{}, 0.0f);
    }

    if ((pushCartChanged || hidden || !hasPushCart) && actor->m_cartEffect) {
        actor->SendMsg(actor, 52, 0, 0, 0);
    }

    if (hasPushCart && !hidden && !actor->m_cartEffect) {
        const int cartEffectType = ResolvePushCartEffectType(*actor);
        if (cartEffectType != 0) {
            actor->SendMsg(actor, 51, cartEffectType, 0, 0);
        }
    }

    const bool hadRuwach = HasEffectStateFlag(oldEffectState, kEffectStateRuwachMask);
    const bool hasRuwach = HasEffectStateFlag(effectState, kEffectStateRuwachMask);
    if (!hadRuwach && hasRuwach) {
        // Ref only plays the gain sound here. The orbit itself is the periodic effect-state relaunch of effect 33.
    }

    if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
        pcActor->InvalidateBillboard();
    }
}
constexpr u32 kNotifyEffectJobLevelUp = 1;
constexpr u32 kNotifyEffectBaseLevelUpSuperNovice = 7;
constexpr u32 kNotifyEffectJobLevelUpSuperNovice = 8;
constexpr u32 kNotifyEffectBaseLevelUpTaekwon = 9;
constexpr u16 kSkillIdHeal = 28;
constexpr u16 kSkillIdSpearCannon = 59;
constexpr u16 kSkillIdSonicBlow = 136;
constexpr u16 kSkillIdRollingCutter = 2036;
constexpr u16 kSkillIdHundredSpear = 2312;
constexpr u16 kSkillIdGrimtooth = 137;
constexpr u16 kSkillIdVenomSplasher = 141;
constexpr u16 kSkillIdEnchantDeadlyPoison = 378;
constexpr u16 kVenomSplasherSecondaryTargetLevel = 0xFFFF; // The server sends -1 for splash targets.
constexpr u16 kSkillIdShieldBoomerang = 251;
constexpr u16 kSkillIdMagicTomahawk = 337;
constexpr u16 kSkillIdShieldChain = 860;
constexpr u16 kSkillIdCrossImpact = 869;
constexpr u16 kSkillIdShieldChainAttack = 946;
constexpr u16 kSkillIdShieldSlam = 947;
constexpr u16 kSkillIdRapidSmiting = 480;
constexpr u16 kSkillIdAutoGuard = 249;
constexpr u16 kSkillIdMoonlightSonata = 312;
constexpr u16 kSkillIdPaganParty = 313;
constexpr u16 kSkillIdDeepSleepLullaby = 2422;
constexpr int kPaganPartyPerformanceDurationMs = 8'000;
constexpr int kDeepSleepLullabyPerformanceDurationMs = 2'000;
constexpr u16 kSkillIdParry = 356;
constexpr u16 kSkillIdSoulBurn = 375;
constexpr u16 kSkillIdWargSlash = 2243;
constexpr u16 kSkillIdWargCrunch = 922;
constexpr u16 kSkillIdLeaderOfThePack = 923;
constexpr u16 kSkillIdFalconBlitzBeat = 129;
constexpr u16 kSkillIdFalconAssaultAttack = 381;
constexpr u16 kSkillIdWindRacer = 383;
constexpr u16 kSkillIdStasis = 894;
constexpr u16 kSkillIdTetraVortexFire = 895;
constexpr u16 kSkillIdTetraVortexEarth = 927;
constexpr u16 kSkillIdTetraVortexWind = 928;
constexpr u16 kSkillIdTetraVortexWater = 929;
constexpr u16 kSkillIdTetraVortexMixed = 930;
constexpr int kSkillAnimationOnlyDamage = -30000;
constexpr u32 kEffectIdRecoveryHp = 331;
constexpr u32 kEffectIdRecoverySp = 332;
constexpr u32 kEffectIdTetraVortexWaterExplosion = 50088;
constexpr u32 kEffectIdTetraVortexWaterColdForce = 50089;
constexpr u32 kEffectIdTetraVortexWaterIceBottom = 50090;
constexpr u32 kEffectIdTetraVortexWindExplosion = 50091;
constexpr u32 kEffectIdTetraVortexWindHurricane = 50092;
constexpr u32 kEffectIdTetraVortexWindHurricaneBottom = 50093;
constexpr u32 kEffectIdTetraVortexFireExplosion = 50094;
constexpr u32 kEffectIdTetraVortexFireArdor = 50095;
constexpr u32 kEffectIdTetraVortexFireArdorBottom = 50096;
constexpr u32 kEffectIdTetraVortexEarthExplosion = 50097;
constexpr u32 kEffectIdTetraVortexEarthBuster = 50098;
constexpr u32 kEffectIdTetraVortexEarthEffligoBottom = 50099;
constexpr u32 kEffectIdTetraVortexMixedExplosion = 50100;
constexpr u32 kEffectIdTetraVortexMixedChainLightning = 50101;
constexpr u32 kEffectIdTetraVortexMixedConflagration = 50102;
constexpr u32 kEffectIdTetraVortexMixedPsychicWave = 50103;
constexpr u32 kEffectIdHealSmall = 7;
constexpr u32 kEffectIdHealMedium = 312;
constexpr u32 kEffectIdHealLarge = 313;
constexpr u32 kEffectIdHealHuge = 325;
constexpr u32 kEffectIdGrimtooth = 123;
constexpr u32 kEffectIdGrimtoothImpact = 132;
constexpr int kEffectIdSonicBlowImpact = 1354;
constexpr int kEffectIdSonicBlowCast = 50325;
constexpr int kEffectIdElementalBusterPoison = 2145;
constexpr int kRecoveryNumberKind = 114;
constexpr u32 kRecoveryHpNumberColor = 0xFF00FF00u;
constexpr u32 kRecoverySpNumberColor = 0xFF0000FFu;
constexpr u32 kEffectIdElementalTransfusion = 864;
constexpr u32 kElementalTransfusionSpRecoveryDelayMs = 250;
constexpr u32 kEffectIdBaseLevelUp = 371;
constexpr u32 kEffectIdBaseLevelUpSuperNovice = 338;
constexpr u32 kEffectIdBaseLevelUpTaekwon = 582;
constexpr u32 kLocalLevelUpNotifySuppressMs = 1200;
constexpr u32 kDeathFadeDurationMs = 510;
constexpr u32 kDeathCorpseHoldMs = 1290;
constexpr u32 kElementalRemovalGraceMs = 200;
constexpr u32 kElementalCorpseHoldMs = 0;

struct RemoteMoveApplyTrace {
    u32 lastClientTick = 0;
    u32 lastServerTick = 0;
};

std::map<u32, RemoteMoveApplyTrace> g_remoteMoveApplyTraceByGid;
std::map<u32, u32> g_lastGrimtoothSourcePresentationTickByGid;

u16 ReadLE16(const u8* data);
u32 ReadLE32(const u8* data);
float TileToWorldCoordX(const CWorld* world, int tileX);
float TileToWorldCoordZ(const CWorld* world, int tileY);
float ResolveActorHeight(const CWorld* world, float worldX, float worldZ);
float PacketDirToRotationDegrees(int dir);
bool ApplySelfStatusUpdate(CGameMode& mode, u32 statusType, u32 value);
void ClearAttachedSkillEffects(CGameActor* actor, int preserveBeginEffectId = -1);
CRagEffect* SpawnWorldSkillEffect(CGameMode& mode, int effectId, const vector3d& position);
void StartSkillSourceAnimation(CGameActor* actor, const vector3d* targetPos, int attackMotionMs,
    u16 skillId = 0, CGameActor* targetActor = nullptr, u16 hitCount = 1, u16 skillLevel = 0,
    const SkillAttackMotionTiming& repeatTiming = SkillAttackMotionTiming{});

int ResolveHealVisualEffectId(u32 amount)
{
    if (amount < 200) {
        return static_cast<int>(kEffectIdHealSmall);
    }
    if (amount < 2000) {
        return static_cast<int>(kEffectIdHealMedium);
    }
    if (amount < 4000) {
        return static_cast<int>(kEffectIdHealLarge);
    }
    return static_cast<int>(kEffectIdHealHuge);
}

int ResolveRecoveryEffectId(u32 statusType)
{
    switch (statusType) {
    case kStatusHp:
        return static_cast<int>(kEffectIdRecoveryHp);
    case kStatusSp:
        return static_cast<int>(kEffectIdRecoverySp);
    default:
        return -1;
    }
}

u32 ResolveRecoveryNumberColor(u32 statusType)
{
    return statusType == kStatusSp ? kRecoverySpNumberColor : kRecoveryHpNumberColor;
}

void EmitRecoveryNumber(CGameActor* sourceActor, CGameActor* targetActor, u32 amount, u32 color,
    u32 delayMs = 0)
{
    if (!targetActor || amount == 0) {
        return;
    }

    targetActor->QueueDamageNumber(sourceActor ? sourceActor : targetActor,
        static_cast<int>(amount),
        color,
        kRecoveryNumberKind,
        delayMs);
}

std::string ToLowerAsciiStatus(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

const char* ResolveLevelUpWavePath()
{
    static bool s_initialized = false;
    static std::string s_path;
    if (s_initialized) {
        return s_path.empty() ? nullptr : s_path.c_str();
    }
    s_initialized = true;

    const char* directCandidates[] = {
        "wav\\levelup.wav",
        "data\\wav\\levelup.wav",
        "wav\\LEVELUP.WAV",
        "data\\wav\\LEVELUP.WAV",
        nullptr
    };
    for (int index = 0; directCandidates[index]; ++index) {
        if (g_fileMgr.IsDataExist(directCandidates[index])) {
            s_path = directCandidates[index];
            return s_path.c_str();
        }
    }

    std::vector<std::string> wavNames;
    g_fileMgr.CollectDataNamesByExtension("wav", wavNames);
    for (const std::string& candidate : wavNames) {
        if (ToLowerAsciiStatus(candidate).find("levelup") != std::string::npos) {
            s_path = candidate;
            break;
        }
    }

    return s_path.empty() ? nullptr : s_path.c_str();
}

void PlayBaseLevelUpPresentation(CGameMode& mode)
{
    if (const char* wavePath = ResolveLevelUpWavePath()) {
        if (CAudio* audio = CAudio::GetInstance()) {
            audio->PlaySound(wavePath);
        }
    }

    g_windowMgr.MakeWindow(UIWindowMgr::WID_NOTIFYLEVELUPWND);
}

void PlayJobLevelUpPresentation(CGameMode& mode)
{
    g_windowMgr.MakeWindow(UIWindowMgr::WID_NOTIFYJOBLEVELUPWND);
}

void RecordLocalLevelUpEffect(u32 effectId)
{
    g_lastLocalLevelUpEffectId = effectId;
    g_lastLocalLevelUpEffectTick = GetTickCount();
}

// Deduplicate base/job level-up VFX+SFX when both ZC_NOTIFY_EFFECT and self status update spawn the same effect
// (e.g. notify effect=371 then local base level-up effect=371 — second spawn replays angel.str startup audio).
static bool ShouldSuppressDuplicateLevelUpEffect(u32 effectId)
{
    const u32 elapsed = GetTickCount() - g_lastLocalLevelUpEffectTick;
    return g_lastLocalLevelUpEffectId == effectId && elapsed <= kLocalLevelUpNotifySuppressMs;
}

bool ShouldSuppressSelfNotifyEffect(u32 actorId, u32 effectId)
{
    if (actorId != g_session.m_aid && actorId != g_session.m_gid) {
        return false;
    }

    return ShouldSuppressDuplicateLevelUpEffect(effectId);
}

u32 ResolveLocalBaseLevelUpEffectId(const CGameMode& mode)
{
    const CPlayer* player = mode.m_world ? mode.m_world->m_player : nullptr;
    const int job = player ? player->m_job : g_session.m_playerJob;
    if (job == 23 || job == 4046) {
        return kEffectIdBaseLevelUpSuperNovice;
    }
    if (job == 4047 || job == 4048 || job == 4049 || job == 4050 || job == 4051) {
        return kEffectIdBaseLevelUpTaekwon;
    }
    return kEffectIdBaseLevelUp;
}

CGameActor* ResolveNotifyEffectActor(CGameMode& mode, u32 actorId)
{
    if (mode.m_world && mode.m_world->m_player) {
        CPlayer* player = mode.m_world->m_player;
        if (actorId == g_session.m_aid || actorId == g_session.m_gid || actorId == player->m_gid) {
            return player;
        }
    }

    const auto it = mode.m_runtimeActors.find(actorId);
    if (it != mode.m_runtimeActors.end()) {
        return it->second;
    }

    return nullptr;
}

void HandleActorEmotion(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength != 7) {
        return;
    }

    const u32 gid = ReadLE32(packet.data + 2);
    if (gid == 0) {
        return;
    }
    if (CGameActor* actor = ResolveNotifyEffectActor(mode, gid)) {
        actor->PlayEmotion(packet.data[6]);
    }
}

void HandleNotifyEffect(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 10) {
        return;
    }

    if (packet.packetId != ro::net::GetActiveMapReceiveProfile().notifyEffectBasic) {
        return;
    }

    const u32 actorId = ReadLE32(packet.data + 2);
    const u32 effectType = ReadLE32(packet.data + 6);
    CGameActor* actor = ResolveNotifyEffectActor(mode, actorId);
    if (!actor) {
        DbgLog("[GameMode] notify effect unresolved actor=%u type=%u\n",
            static_cast<unsigned int>(actorId),
            static_cast<unsigned int>(effectType));
        return;
    }

    u32 effectId = 0;
    switch (effectType) {
    case kNotifyEffectBaseLevelUp:
        effectId = kEffectIdBaseLevelUp;
        break;
    case kNotifyEffectBaseLevelUpSuperNovice:
        effectId = kEffectIdBaseLevelUpSuperNovice;
        break;
    case kNotifyEffectBaseLevelUpTaekwon:
        effectId = kEffectIdBaseLevelUpTaekwon;
        break;
    case kNotifyEffectJobLevelUp:
    case kNotifyEffectJobLevelUpSuperNovice:
        effectId = kRagEffectJobLevelUp;
        break;
    default:
        DbgLog("[GameMode] unhandled notify effect type=%u actor=%u\n",
            static_cast<unsigned int>(effectType),
            static_cast<unsigned int>(actorId));
        return;
    }

    if (ShouldSuppressSelfNotifyEffect(actorId, effectId)) {
        DbgLog("[GameMode] notify effect suppressed actor=%u type=%u effect=%u\n",
            static_cast<unsigned int>(actorId),
            static_cast<unsigned int>(effectType),
            static_cast<unsigned int>(effectId));
        return;
    }

    DbgLog("[GameMode] notify effect actor=%u type=%u effect=%u self=%d\n",
        static_cast<unsigned int>(actorId),
        static_cast<unsigned int>(effectType),
        static_cast<unsigned int>(effectId),
        actor == (mode.m_world ? static_cast<CGameActor*>(mode.m_world->m_player) : nullptr));
    if (!actor->LaunchEffect(static_cast<int>(effectId), vector3d{ 0.0f, 0.0f, 0.0f }, 0.0f)) {
        LaunchLevelUpEffect(actor, effectId);
    }
    if (actorId == g_session.m_aid || actorId == g_session.m_gid) {
        RecordLocalLevelUpEffect(effectId);
    }
}

struct SpellFistEffectPair {
    u16 castSkillId;
    u32 serverEffectId;
    int mainEffectId;
    int bottomEffectId;
    int element;
};

const SpellFistEffectPair* FindSpellFistEffectPair(u16 castSkillId)
{
    static constexpr SpellFistEffectPair effects[] = {
        { 19, 1270, 50131, 50132, 3 }, // Fire Bolt.
        { 14, 1271, 50133, 50134, 1 }, // Cold Bolt.
        { 20, 1272, 50135, 50136, 4 }, // Lightning Bolt.
        { 839, 1273, 50137, 50138, 2 }, // Earth Bolt.
        { 13, 992, 50139, 50140, 8 }, // Null Strike.
        { 340, 995, 50141, 50142, 7 }, // Dark Strike.
    };
    for (const SpellFistEffectPair& effect : effects) {
        if (effect.castSkillId == castSkillId) return &effect;
    }
    return nullptr;
}

void HandleNotifyEffect2(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 10) {
        return;
    }

    if (packet.packetId != ro::net::GetActiveMapReceiveProfile().notifyEffectDirect) {
        return;
    }

    const u32 actorId = ReadLE32(packet.data + 2);
    const u32 effectId = ReadLE32(packet.data + 6);
    CGameActor* actor = ResolveNotifyEffectActor(mode, actorId);
    if (!actor) {
        DbgLog("[GameMode] notify effect2 unresolved actor=%u effect=%u\n",
            static_cast<unsigned int>(actorId),
            static_cast<unsigned int>(effectId));
        return;
    }

    DbgLog("[GameMode] notify effect2 actor=%u effect=%u self=%d\n",
        static_cast<unsigned int>(actorId),
        static_cast<unsigned int>(effectId),
        actor == (mode.m_world ? static_cast<CGameActor*>(mode.m_world->m_player) : nullptr));

    // Spell Fist already rendered its conversion from the interrupted cast.
    // Suppress an optional legacy copy without affecting other uses of these IDs.
    if (const auto* spellFist = FindSpellFistEffectPair(actor->m_spellFistCastSkillId);
        spellFist && effectId == spellFist->serverEffectId && actor->m_spellFistEffectUntilTick != 0
        && static_cast<s32>(actor->m_spellFistEffectUntilTick - timeGetTime()) > 0) {
        actor->m_spellFistCastSkillId = 0;
        actor->m_spellFistEffectUntilTick = 0;
        return;
    }

    // Vigor sends these before its skill-use response. EF_GREENBODY also serves
    // Acid Terror, so suppress it only while this actor is completing Vigor.
    if ((effectId == 538 || effectId == 841) && actor->m_vigorEffectSuppressUntilTick != 0
        && static_cast<s32>(actor->m_vigorEffectSuppressUntilTick - timeGetTime()) > 0) {
        return;
    }

    // Transfusion sends this effect before its separate HP and SP recovery packets.
    if (effectId == kEffectIdElementalTransfusion && actor->m_objectType == 10) {
        actor->m_pendingElementalTransfusionSpRecovery = true;
    }

    if (!actor->LaunchEffect(static_cast<int>(effectId), vector3d{ 0.0f, 0.0f, 0.0f }, 0.0f)) {
        DbgLog("[GameMode] notify effect2 launch failed actor=%u effect=%u\n",
            static_cast<unsigned int>(actorId),
            static_cast<unsigned int>(effectId));
    }
}

void HandleSkillCastCancel(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 actorId = ReadLE32(packet.data + 2);
    CGameActor* actor = ResolveNotifyEffectActor(mode, actorId);
    DbgLog("[GameMode] skill cast cancel actor=%u resolved=%d recentLevelStatus=%u recentType=%u\n",
        static_cast<unsigned int>(actorId),
        actor ? 1 : 0,
        static_cast<unsigned int>(GetTickCount() - g_lastSelfLevelUpStatusTick),
        static_cast<unsigned int>(g_lastSelfLevelUpStatusType));

    if (!actor) {
        return;
    }

    ClearAttachedSkillEffects(actor);
    actor->CancelRollingCutterCast();
    actor->m_hundredSpearCast.targetGid = 0;
    actor->m_sonicBlowCast.targetGid = 0;
    actor->m_crossImpactCast.targetGid = 0;
    actor->m_localCastCompletionSkillId = 0;
    actor->m_spellFistCastSkillId = 0;
    actor->m_spellFistEffectUntilTick = 0;
    actor->m_vigorEffectSuppressUntilTick = 0;
    actor->m_parryCastAckUntilTick = 0;
    actor->m_autoGuardCastAckUntilTick = 0;
    actor->m_isMotionFreezed = 0;
    actor->m_freezeEndTick = 0;
    actor->m_attackMotion = -1.0f;
    if (actor->m_stateId == kGameActorAttackStateId
        || actor->m_stateId == kGameActorCastingStateId
        || actor->m_stateId == kGameActorCastingLoopStateId) {
        actor->SetState(0);
    }
    actor->SendMsg(actor, 84, 0, 0, 0);
    actor->SendMsg(actor, 87, 0, 0, 0);
    actor->SendMsg(actor, 83, 0, 0, 0);
}

void HandleIgnorePacket(CGameMode&, const PacketView&)
{
}

CGameActor* EnsureRuntimeActor(CGameMode& mode, u32 gid, bool preferPc);

void CancelMarionetteLinks(CGameMode& mode, u32 actorId, bool caster)
{
    if (!mode.m_world || actorId == 0) return;

    const CGameActor* actor = ResolveNotifyEffectActor(mode, actorId);
    const u32 gid = actor ? actor->m_gid : actorId;
    for (CGameObject* object : mode.m_world->m_gameObjectList) {
        auto* effect = dynamic_cast<CRagEffect*>(object);
        if (effect && effect->IsMarionetteLinkEndpoint(gid, caster)) effect->Cancel();
    }
}

void ApplyStatusChangePacket(CGameMode& mode, int statusType, u32 actorId, bool active, u32 remainingMs, int value1 = 0)
{
    // Marionette's timed status reports the interval between server range checks.
    if (!active && (statusType == kStatusTypeMarionetteCaster || statusType == kStatusTypeMarionetteTarget)) {
        CancelMarionetteLinks(mode, actorId, statusType == kStatusTypeMarionetteCaster);
    }

    const bool sphereStatus = statusType >= kStatusTypeSphere1 && statusType <= kStatusTypeSphere4;
    const int songStatusIndex = CGameActor::FindSongStatusIndex(statusType);
    const int loopingStatusIndex = CGameActor::FindLoopingStatusEffectIndex(statusType);
    const int sphereCastLevel = sphereStatus && active && IsLocalActorId(actorId)
        ? g_session.ConfirmElementalSphereSkillLevel() : 0;
    // Status visuals belong to the affected actor; only the local player's
    // status icons belong in the UI.
    if ((statusType == kStatusTypeFrenzy || statusType == kStatusTypeBloodsport
            || statusType == kStatusTypeMilleniumShields || statusType == kStatusTypeEnergyCoat
            || statusType == kStatusTypeCamouflage || statusType == kStatusTypeRollingCutter
            || statusType == kStatusTypeHallucinationWalk
            || loopingStatusIndex >= 0
            || sphereStatus || songStatusIndex >= 0) && actorId != 0) {
        CGameActor* actor = ResolveNotifyEffectActor(mode, actorId);
        // The local bootstrap creates a CPlayer; do not replace it with a generic
        // placeholder if the status arrives first. Its icon retains the status.
        if (!actor && active && !IsLocalActorId(actorId)) actor = EnsureRuntimeActor(mode, actorId, false);
        if (actor) {
            if (statusType == kStatusTypeFrenzy) actor->SetFrenzyStatus(active, remainingMs);
            else if (statusType == kStatusTypeBloodsport) actor->SetBloodsportStatus(active, remainingMs);
            else if (statusType == kStatusTypeEnergyCoat) actor->SetEnergyCoatStatus(active, remainingMs);
            else if (statusType == kStatusTypeHallucinationWalk) actor->SetHallucinationWalkStatus(active, remainingMs);
            else if (statusType == kStatusTypeMilleniumShields) actor->SetMilleniumShieldsStatus(active, remainingMs);
            else if (loopingStatusIndex >= 0) actor->SetLoopingStatusEffect(loopingStatusIndex, active, remainingMs);
            else if (statusType == kStatusTypeRollingCutter) actor->SetRollingCutterStatus(active, value1);
            else if (statusType == kStatusTypeCamouflage) {
                // Camouflage's status snapshot can report the next upkeep tick.
                actor->m_camouflageStatusActive = active;
            } else if (songStatusIndex >= 0) {
                actor->SetSongStatus(songStatusIndex, active, remainingMs,
                    mode.m_mapLoadingStage == CGameMode::MapLoading_None);
            } else {
                if (sphereCastLevel != 0) actor->SetElementalSphereCastLevel(sphereCastLevel);
                actor->SetSphereStatus(statusType - kStatusTypeSphere1, active, value1);
            }
            DbgLog("[GameMode] actor status type=%d actor=%u active=%d remainingMs=%u\n",
                statusType, actorId, active ? 1 : 0, remainingMs);
        }
    }
    const bool matchesLocalPlayer = actorId != 0
        && (actorId == g_session.m_gid || actorId == g_session.m_aid);
    if (!matchesLocalPlayer) {
        return;
    }

    g_session.SetActiveStatusIcon(statusType, active, remainingMs, value1);
    DbgLog("[GameMode] self status icon type=%d actor=%u active=%d remainingMs=%u\n",
        statusType,
        actorId,
        active ? 1 : 0,
        remainingMs);
}

void HandlePacket0196(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 9) {
        return;
    }

    const int statusType = static_cast<int>(ReadLE16(packet.data + 2));
    const u32 actorId = ReadLE32(packet.data + 4);
    const bool active = packet.data[8] != 0;
    ApplyStatusChangePacket(mode, statusType, actorId, active, 0);
}

void HandlePacket043F(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 25) {
        return;
    }

    const int statusType = static_cast<int>(ReadLE16(packet.data + 2));
    const u32 actorId = ReadLE32(packet.data + 4);
    const bool active = packet.data[8] != 0;
    const u32 remainingMs = ReadLE32(packet.data + 9);
    const int value1 = static_cast<int>(ReadLE32(packet.data + 13));
    ApplyStatusChangePacket(mode, statusType, actorId, active, remainingMs, value1);
}

int ResolvePotionEffectId(unsigned int itemId)
{
    switch (itemId) {
    case 501:
    case 507:
    case 545:
    case 569:
    case 578:
    case 598:
        return 204;
    case 502:
    case 579:
    case 599:
        return 205;
    case 503:
    case 508:
    case 546:
    case 11500:
        return 206;
    case 504:
    case 509:
    case 547:
    case 555:
    case 556:
    case 557:
    case 11501:
    case 11503:
        return 207;
    case 505:
    case 510:
    case 11504:
        return 208;
    case 506:
    case 511:
        return 209;
    case 512:
    case 513:
    case 515:
    case 516:
    case 531:
    case 532:
    case 534:
    case 535:
    case 548:
    case 549:
    case 550:
    case 574:
    case 582:
    case 682:
        return 210;
    case 514:
    case 533:
    case 568:
    case 680:
    case 683:
        return 211;
    case 517:
    case 518:
    case 519:
    case 520:
    case 521:
    case 526:
    case 528:
    case 529:
    case 530:
    case 536:
    case 537:
    case 538:
    case 539:
    case 540:
    case 541:
    case 542:
    case 543:
    case 544:
    case 551:
    case 552:
    case 553:
    case 562:
    case 563:
    case 564:
    case 565:
    case 566:
    case 567:
    case 570:
    case 571:
    case 572:
    case 575:
    case 576:
    case 577:
    case 580:
    case 581:
    case 583:
    case 584:
    case 585:
    case 586:
        return 7;
    default:
        return -1;
    }
}

void MakePotionEffect(CGameMode& mode, unsigned int itemId, u32 actorId)
{
    CGameActor* actor = ResolveNotifyEffectActor(mode, actorId);
    if (!actor) {
        return;
    }

    const int effectId = ResolvePotionEffectId(itemId);
    if (effectId <= 0) {
        return;
    }

    if (!actor->LaunchEffect(effectId, vector3d{ 0.0f, 0.0f, 0.0f }, 0.0f)) {
        DbgLog("[GameMode] potion effect launch failed itemId=%u actor=%u effect=%d\n",
            static_cast<unsigned int>(itemId),
            static_cast<unsigned int>(actorId),
            effectId);
        return;
    }

    DbgLog("[GameMode] potion effect itemId=%u actor=%u effect=%d\n",
        static_cast<unsigned int>(itemId),
        static_cast<unsigned int>(actorId),
        effectId);
}

void HandleElementalInfo(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 22) return;
    const u32 gid = ReadLE32(packet.data + 2);
    if (const CGameActor* actor = ResolveNotifyEffectActor(mode, gid); actor && actor->m_isElementalDeathCorpse) return;
    if (mode.m_ownedElementalGid != 0 && mode.m_ownedElementalGid != gid) {
        mode.m_companionVitals.erase(mode.m_ownedElementalGid);
    }
    mode.m_ownedElementalGid = gid;
    if (gid == 0) return;
    mode.m_companionVitals[gid] = { g_session.m_aid != 0 ? g_session.m_aid : g_session.m_gid,
        ReadLE32(packet.data + 6), ReadLE32(packet.data + 10),
        ReadLE32(packet.data + 14), ReadLE32(packet.data + 18) };
    DbgLog("[GameMode] elemental info gid=%u hp=%u/%u sp=%u/%u\n", gid,
        ReadLE32(packet.data + 6), ReadLE32(packet.data + 10),
        ReadLE32(packet.data + 14), ReadLE32(packet.data + 18));
}

void HandleElementalStatus(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 8) return;
    const auto it = mode.m_companionVitals.find(mode.m_ownedElementalGid);
    if (it == mode.m_companionVitals.end()) return;
    const u32 value = ReadLE32(packet.data + 4);
    switch (ReadLE16(packet.data + 2)) {
    case 5: it->second.hp = value; break;
    case 6: it->second.maxHp = value; break;
    case 7: it->second.sp = value; break;
    case 8: it->second.maxSp = value; break;
    }
}

void HandleFriendlyActorVitals(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 26) return;
    const u32 gid = ReadLE32(packet.data + 2);
    const u32 ownerAid = ReadLE32(packet.data + 6);
    if (gid == 0 || ownerAid == 0) return;
    if (const CGameActor* actor = ResolveNotifyEffectActor(mode, gid); actor && actor->m_isElementalDeathCorpse) return;
    mode.m_companionVitals[gid] = { ownerAid,
        ReadLE32(packet.data + 10), ReadLE32(packet.data + 14),
        ReadLE32(packet.data + 18), ReadLE32(packet.data + 22) };
}

bool IsElementalPresent(const CGameActor& elemental)
{
    return !elemental.m_isElementalDeathCorpse && elemental.m_elementalRemoveAfterTick == 0
        && elemental.m_stateId != kGameActorDeathStateId;
}

bool HasActiveLocalElemental(CGameMode& mode)
{
    if (mode.m_ownedElementalGid != 0) {
        // The owner packet can arrive before the summon actor is resolved.
        const CGameActor* elemental = ResolveNotifyEffectActor(mode, mode.m_ownedElementalGid);
        if (!elemental || IsElementalPresent(*elemental)) return true;
    }

    for (const auto& [gid, vitals] : mode.m_companionVitals) {
        if (!IsLocalActorId(vitals.ownerAid)) continue;
        const CGameActor* elemental = ResolveNotifyEffectActor(mode, gid);
        if (elemental && elemental->m_objectType == 10 && IsElementalPresent(*elemental)) return true;
    }
    return false;
}

u16 ResolveActiveElementalTintLevel(const CGameMode& mode, const CGameActor& caster)
{
    for (const auto& [gid, vitals] : mode.m_companionVitals) {
        if (vitals.ownerAid != caster.m_gid
            && !(IsLocalActorId(caster.m_gid) && IsLocalActorId(vitals.ownerAid))) {
            continue;
        }
        const auto it = mode.m_runtimeActors.find(gid);
        if (it == mode.m_runtimeActors.end()) continue;
        const CGameActor* elemental = it->second;
        if (!elemental || elemental->m_objectType != 10 || !IsElementalPresent(*elemental)) continue;
        switch (elemental->m_job) {
        case 2116: return 4; // Agni
        case 2119: return 3; // Aqua
        case 2122: return 2; // Ventus
        case 2125: return 1; // Tera
        default: break;
        }
    }
    return 0;
}

void HandleUseItemAck2(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 13) {
        return;
    }

    if (!ro::net::IsActiveExtendedUseItemAckPacket(packet.packetId)) {
        return;
    }

    const unsigned int itemIndex = static_cast<unsigned int>(ReadLE16(packet.data + 2));
    const unsigned int itemId = static_cast<unsigned int>(ReadLE16(packet.data + 4));
    const unsigned int actorId = ReadLE32(packet.data + 6);
    const int remainingAmount = static_cast<int>(ReadLE16(packet.data + 10));
    const bool ok = packet.data[12] != 0;

    if (ok) {
        if (CGameActor* actor = ResolveNotifyEffectActor(mode, actorId)) {
            if (actor->m_stateId == kGameActorInstrumentPerformanceStateId) actor->SetState(0);
            // These scrolls select the summon level before the level-less casting notification.
            if (itemId >= 39 && itemId <= 42) {
                actor->NoteElementalSummonRequest(static_cast<int>(itemId - 38));
            }
        }
    }

    if (IsLocalActorId(actorId)) {
        if (CGameMode* gameMode = g_modeMgr.GetCurrentGameMode()) {
            gameMode->m_waitingUseItemAck = 0;
            gameMode->m_lastCardItemIndex = ok && g_ttemmgr.IsCardItem(itemId) ? static_cast<int>(itemIndex) : 0;
        }

        if (ok) {
            if (const ITEM_INFO* existing = g_session.GetInventoryItemByIndex(itemIndex)) {
                const int currentAmount = (std::max)(0, existing->m_num);
                const int consumedAmount = currentAmount - (std::max)(0, remainingAmount);
                if (consumedAmount > 0) {
                    g_session.RemoveInventoryItem(itemIndex, consumedAmount);
                }
            }
        }
    }

    if (ok) {
        if (CGameMode* gameMode = g_modeMgr.GetCurrentGameMode()) {
            MakePotionEffect(*gameMode, itemId, actorId);
        }
    }

    DbgLog("[GameMode] use item ack2 index=%u itemId=%u actor=%u amount=%d ok=%d self=%d\n",
        itemIndex,
        itemId,
        actorId,
        remainingAmount,
        ok ? 1 : 0,
        IsLocalActorId(actorId) ? 1 : 0);
}

void HandleUseItemAck(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 7) {
        return;
    }

    if (packet.packetId != ro::net::GetActiveMapReceiveProfile().useItemAckBasic) {
        return;
    }

    const unsigned int itemIndex = static_cast<unsigned int>(ReadLE16(packet.data + 2));
    const int remainingAmount = static_cast<int>(ReadLE16(packet.data + 4));
    const bool ok = packet.data[6] != 0;
    const ITEM_INFO* item = g_session.GetInventoryItemByIndex(itemIndex);

    mode.m_waitingUseItemAck = 0;
    mode.m_lastCardItemIndex = ok && item && g_ttemmgr.IsCardItem(item->GetItemId()) ? static_cast<int>(itemIndex) : 0;

    if (ok) {
        if (CGameActor* player = mode.m_world ? mode.m_world->m_player : nullptr;
            player && player->m_stateId == kGameActorInstrumentPerformanceStateId) {
            player->SetState(0);
        }
        if (const ITEM_INFO* existing = item) {
            const int currentAmount = (std::max)(0, existing->m_num);
            const int consumedAmount = currentAmount - (std::max)(0, remainingAmount);
            if (consumedAmount > 0) {
                g_session.RemoveInventoryItem(itemIndex, consumedAmount);
            }
        }
    }

    DbgLog("[GameMode] use item ack index=%u amount=%d ok=%d\n",
        itemIndex,
        remainingAmount,
        ok ? 1 : 0);
}

void RefreshInventoryDependentWindows()
{
    if (g_windowMgr.m_itemInfoWnd) {
        g_windowMgr.m_itemInfoWnd->Invalidate();
    }
    if (g_windowMgr.m_itemWnd) {
        g_windowMgr.m_itemWnd->Invalidate();
    }
    if (g_windowMgr.m_equipWnd) {
        g_windowMgr.m_equipWnd->Invalidate();
    }
    if (g_windowMgr.m_shortCutWnd) {
        g_windowMgr.m_shortCutWnd->Invalidate();
    }
}

void ShowItemCompositionWindow(const std::vector<unsigned int>& itemIndices)
{
    UIItemCompositionWnd* const window = dynamic_cast<UIItemCompositionWnd*>(g_windowMgr.MakeWindow(UIWindowMgr::WID_ITEMCOMPOSITIONWND));
    if (!window) {
        return;
    }

    unsigned int cardItemIndex = 0;
    if (const CGameMode* gameMode = g_modeMgr.GetCurrentGameMode()) {
        cardItemIndex = static_cast<unsigned int>((std::max)(0, gameMode->m_lastCardItemIndex));
    }
    window->SetCardItemIndex(cardItemIndex);
    window->SetEquipmentItemIndices(itemIndices);
}

void ShowIdentifyWindow(const std::vector<unsigned int>& itemIndices)
{
    UIItemIdentifyWnd* const window = dynamic_cast<UIItemIdentifyWnd*>(g_windowMgr.MakeWindow(UIWindowMgr::WID_ITEMIDENTIFYWND));
    if (!window) {
        return;
    }
    window->SetIdentifyItemIndices(itemIndices);
}

bool SendAutoRunSelfSkillUseRequest(u16 skillId, u16 skillLevel)
{
    const u32 targetGid = g_session.m_gid != 0 ? g_session.m_gid : g_session.m_aid;
    if (targetGid == 0) {
        return false;
    }

    const ro::net::MapGameplaySendProfile& profile = ro::net::GetActiveMapGameplaySendProfile();
    bool sent = false;
    if (profile.id == ro::net::MapGameplaySendProfileId::PacketVer22) {
        PACKET_CZ_USESKILLTOID_PACKETVER22 packet{};
        packet.PacketType = profile.useSkillToId;
        packet.SkillLevel = skillLevel;
        packet.SkillId = skillId;
        packet.TargetGID = targetGid;
        sent = CRagConnection::instance()->SendPacket(
            reinterpret_cast<const char*>(&packet),
            static_cast<int>(sizeof(packet)));
    } else {
        PACKET_CZ_USESKILLTOID2 packet{};
        packet.PacketType = profile.useSkillToId;
        packet.SkillLevel = skillLevel;
        packet.SkillId = skillId;
        packet.TargetGID = targetGid;
        sent = CRagConnection::instance()->SendPacket(
            reinterpret_cast<const char*>(&packet),
            static_cast<int>(sizeof(packet)));
    }
    DbgLog("[GameMode] autorun self skill request skill=%u level=%u target=%u sent=%d\n",
        static_cast<unsigned int>(skillId),
        static_cast<unsigned int>(skillLevel),
        static_cast<unsigned int>(targetGid),
        sent ? 1 : 0);
    return sent;
}

void HandleAutoRunSkill(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 39) {
        return;
    }

    const u16 skillId = ReadLE16(packet.data + 2);
    const u32 skillType = ReadLE32(packet.data + 4);
    const u16 skillLevel = ReadLE16(packet.data + 8);
    if (skillId == 0 || skillLevel == 0) {
        return;
    }

    constexpr u32 kSelfTargetSkill = 0x04;
    if (skillId != kSkillMerchantIdentify && (skillType & kSelfTargetSkill) == 0) {
        DbgLog("[GameMode] autorun skill unsupported target type skill=%u level=%u type=0x%08X\n",
            static_cast<unsigned int>(skillId), static_cast<unsigned int>(skillLevel), skillType);
        return;
    }

    if (SendAutoRunSelfSkillUseRequest(skillId, skillLevel) && skillId == kSkillIdSummonElemental) {
        if (CGameActor* actor = ResolveNotifyEffectActor(mode, g_session.m_aid)) {
            actor->NoteElementalSummonRequest(skillLevel);
        }
    }
}

void HandleItemIdentifyList(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4 || ((packet.packetLength - 4) % 2) != 0) {
        return;
    }

    std::vector<unsigned int> itemIndices;
    const int count = (packet.packetLength - 4) / 2;
    itemIndices.reserve(static_cast<size_t>(count));
    for (int index = 0; index < count; ++index) {
        const unsigned int itemIndex = static_cast<unsigned int>(ReadLE16(packet.data + 4 + index * 2));
        if (itemIndex == 0) {
            continue;
        }
        itemIndices.push_back(itemIndex);
    }

    ShowIdentifyWindow(itemIndices);
    DbgLog("[GameMode] item identify list count=%d\n", static_cast<int>(itemIndices.size()));
}

void HandleItemIdentifyAck(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 5) {
        return;
    }

    const unsigned int itemIndex = static_cast<unsigned int>(ReadLE16(packet.data + 2));
    const unsigned int result = static_cast<unsigned int>(packet.data[4]);
    if (result == 0) {
        if (const ITEM_INFO* existing = g_session.GetInventoryItemByIndex(itemIndex)) {
            ITEM_INFO updated = *existing;
            updated.m_isIdentified = 1;
            g_session.SetInventoryItem(updated);
        }
        RefreshInventoryDependentWindows();
        g_windowMgr.PushChatEvent("Item has been identified.", kSystemNoticeColor, 6);
    } else {
        g_windowMgr.PushChatEvent("Item identification failed.", 0x00FF4040u, 6);
    }

    DbgLog("[GameMode] item identify ack index=%u result=%u\n", itemIndex, result);
}

void HandleItemCompositionList(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4 || ((packet.packetLength - 4) % 2) != 0) {
        return;
    }

    std::vector<unsigned int> itemIndices;
    const int count = (packet.packetLength - 4) / 2;
    itemIndices.reserve(static_cast<size_t>(count));
    for (int index = 0; index < count; ++index) {
        const unsigned int itemIndex = static_cast<unsigned int>(ReadLE16(packet.data + 4 + index * 2));
        if (itemIndex == 0) {
            continue;
        }
        itemIndices.push_back(itemIndex);
    }

    ShowItemCompositionWindow(itemIndices);
    DbgLog("[GameMode] item composition list count=%d cardIndex=%d\n",
        static_cast<int>(itemIndices.size()),
        g_modeMgr.GetCurrentGameMode() ? g_modeMgr.GetCurrentGameMode()->m_lastCardItemIndex : 0);
}

void HandleItemCompositionAck(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 7) {
        return;
    }

    const unsigned int equipItemIndex = static_cast<unsigned int>(ReadLE16(packet.data + 2));
    const unsigned int cardItemIndex = static_cast<unsigned int>(ReadLE16(packet.data + 4));
    const unsigned int result = static_cast<unsigned int>(packet.data[6]);

    if (CGameMode* gameMode = g_modeMgr.GetCurrentGameMode()) {
        gameMode->m_lastCardItemIndex = 0;
    }

    if (result == 0) {
        const ITEM_INFO* cardItem = g_session.GetInventoryItemByIndex(cardItemIndex);
        const ITEM_INFO* equipItem = g_session.GetInventoryItemByIndex(equipItemIndex);
        if (cardItem && equipItem && cardItem->m_itemIndex != 0 && equipItem->m_itemIndex != 0) {
            ITEM_INFO updatedEquipItem = *equipItem;
            for (int slotIndex = 0; slotIndex < 4; ++slotIndex) {
                if (updatedEquipItem.m_slot[slotIndex] == 0) {
                    updatedEquipItem.m_slot[slotIndex] = static_cast<int>(cardItem->GetItemId());
                    break;
                }
            }
            g_session.RemoveInventoryItem(cardItemIndex, 1);
            g_session.SetInventoryItem(updatedEquipItem);
        }
        RefreshInventoryDependentWindows();
        g_windowMgr.PushChatEvent("Item compounding succeeded.", kSystemNoticeColor, 6);
    } else if (result == 1) {
        g_windowMgr.PushChatEvent("Item compounding failed.", 0x00FF4040u, 6);
    }

    DbgLog("[GameMode] item composition ack equipIndex=%u cardIndex=%u result=%u\n",
        equipItemIndex,
        cardItemIndex,
        result);
}

void HandleRecovery(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 statusType = ReadLE16(packet.data + 2);
    const u32 amount = ReadLE16(packet.data + 4);
    if (amount == 0) {
        return;
    }

    u32 currentValue = 0;
    u32 maxValue = 0;
    if (mode.m_world && mode.m_world->m_player) {
        const CPlayer* player = mode.m_world->m_player;
        if (statusType == kStatusHp) {
            currentValue = player->m_Hp;
            maxValue = player->m_MaxHp;
        } else if (statusType == kStatusSp) {
            currentValue = player->m_Sp;
            maxValue = player->m_MaxSp;
        }
    } else if (const CHARACTER_INFO* info = g_session.GetSelectedCharacterInfo()) {
        if (statusType == kStatusHp) {
            currentValue = static_cast<u32>((std::max)(0, static_cast<int>(info->hp)));
            maxValue = static_cast<u32>((std::max)(0, static_cast<int>(info->maxhp)));
        } else if (statusType == kStatusSp) {
            currentValue = static_cast<u32>((std::max)(0, static_cast<int>(info->sp)));
            maxValue = static_cast<u32>((std::max)(0, static_cast<int>(info->maxsp)));
        }
    }

    if (statusType == kStatusHp || statusType == kStatusSp) {
        const u32 healedValue = maxValue > 0 ? (std::min)(maxValue, currentValue + amount) : (currentValue + amount);
        ApplySelfStatusUpdate(mode, statusType, healedValue);
    }

    if (mode.m_world && mode.m_world->m_player) {
        CGameActor* actor = mode.m_world->m_player;
        EmitRecoveryNumber(actor, actor, amount, ResolveRecoveryNumberColor(statusType));

        const int effectId = ResolveRecoveryEffectId(statusType);
        if (effectId >= 0 && !actor->LaunchEffect(effectId, vector3d{ 0.0f, 0.0f, 0.0f }, 0.0f)) {
            DbgLog("[GameMode] recovery effect launch failed status=%u amount=%u\n",
                static_cast<unsigned int>(statusType),
                static_cast<unsigned int>(amount));
        }
    }

    DbgLog("[GameMode] recovery status=%u amount=%u\n",
        static_cast<unsigned int>(statusType),
        static_cast<unsigned int>(amount));
}

void HandleAttackRange(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    mode.m_attackChaseRange = (std::max)(1, static_cast<int>(ReadLE16(packet.data + 2)));
}

void HandleAttackFailureForDistance(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 16) {
        return;
    }

    const u32 targetGid = ReadLE32(packet.data + 2);
    const int targetX = static_cast<int>(static_cast<s16>(ReadLE16(packet.data + 6)));
    const int targetY = static_cast<int>(static_cast<s16>(ReadLE16(packet.data + 8)));
    const int sourceX = static_cast<int>(static_cast<s16>(ReadLE16(packet.data + 10)));
    const int sourceY = static_cast<int>(static_cast<s16>(ReadLE16(packet.data + 12)));
    const int attackRange = (std::max)(1, static_cast<int>(ReadLE16(packet.data + 14)));

    mode.m_lastAttackChaseHintTick = GetTickCount();
    mode.m_attackChaseTargetGid = targetGid;
    mode.m_attackChaseTargetCellX = targetX;
    mode.m_attackChaseTargetCellY = targetY;
    mode.m_attackChaseSourceCellX = sourceX;
    mode.m_attackChaseSourceCellY = sourceY;
    mode.m_attackChaseRange = attackRange;
    mode.m_hasAttackChaseHint = 1;
}

u16 ClampToU16(u32 value)
{
    return static_cast<u16>((std::min)(value, static_cast<u32>(0xFFFFu)));
}

int ConvertRawAspdToDisplay(int rawMotion)
{
    const int clampedMotion = (std::max)(0, (std::min)(rawMotion, 2000));
    return (std::max)(0, (2000 - clampedMotion) / 10);
}

void SyncLocalPlayerPrimaryStatsFromSession(CGameMode& mode)
{
    CPlayer* player = mode.m_world ? mode.m_world->m_player : nullptr;
    if (!player) {
        return;
    }

    const CHARACTER_INFO* info = g_session.GetSelectedCharacterInfo();
    if (!info) {
        return;
    }

    player->m_Str = ClampToU16(static_cast<u32>(info->Str) + static_cast<u32>((std::max)(0, g_session.m_plusStr)));
    player->m_Agi = ClampToU16(static_cast<u32>(info->Agi) + static_cast<u32>((std::max)(0, g_session.m_plusAgi)));
    player->m_Vit = ClampToU16(static_cast<u32>(info->Vit) + static_cast<u32>((std::max)(0, g_session.m_plusVit)));
    player->m_Int = ClampToU16(static_cast<u32>(info->Int) + static_cast<u32>((std::max)(0, g_session.m_plusInt)));
    player->m_Dex = ClampToU16(static_cast<u32>(info->Dex) + static_cast<u32>((std::max)(0, g_session.m_plusDex)));
    player->m_Luk = ClampToU16(static_cast<u32>(info->Luk) + static_cast<u32>((std::max)(0, g_session.m_plusLuk)));
}

bool ApplyCombatStatusParamToSession(u32 statusType, int value, bool aspdIsRawMotion)
{
    switch (statusType) {
    case kStatusAtk:
        g_session.m_attPower = value;
        return true;
    case kStatusRefineAtk:
        g_session.m_refiningPower = value;
        return true;
    case kStatusMatkMax:
        g_session.m_maxMatkPower = value;
        return true;
    case kStatusMatkMin:
        g_session.m_minMatkPower = value;
        return true;
    case kStatusDef:
        g_session.m_itemDefPower = value;
        return true;
    case kStatusDefBonus:
        g_session.m_plusDefPower = value;
        return true;
    case kStatusMdef:
        g_session.m_mdefPower = value;
        return true;
    case kStatusMdefBonus:
        g_session.m_plusMdefPower = value;
        return true;
    case kStatusHit:
        g_session.m_hitSuccessValue = value;
        return true;
    case kStatusFlee:
        g_session.m_avoidSuccessValue = value;
        return true;
    case kStatusFleeBonus:
        g_session.m_plusAvoidSuccessValue = value;
        return true;
    case kStatusCritical:
        g_session.m_criticalSuccessValue = value;
        return true;
    case kStatusAspd:
        g_session.m_aspd = aspdIsRawMotion ? ConvertRawAspdToDisplay(value) : value;
        return true;
    case kStatusPlusAspd:
        g_session.m_plusAspd = value;
        return true;
    default:
        return false;
    }
}

void ApplyStatusBaseAndCostSummary(CGameMode& mode,
    int statusPoint,
    const std::array<int, 6>& baseStats,
    const std::array<int, 6>& statCosts)
{
    if (CHARACTER_INFO* info = g_session.GetMutableSelectedCharacterInfo()) {
        if (statusPoint >= 0) {
            info->sppoint = static_cast<s16>(ClampToU16(static_cast<u32>(statusPoint)));
        }
        info->Str = static_cast<u8>((std::min)(baseStats[0], 0xFF));
        info->Agi = static_cast<u8>((std::min)(baseStats[1], 0xFF));
        info->Vit = static_cast<u8>((std::min)(baseStats[2], 0xFF));
        info->Int = static_cast<u8>((std::min)(baseStats[3], 0xFF));
        info->Dex = static_cast<u8>((std::min)(baseStats[4], 0xFF));
        info->Luk = static_cast<u8>((std::min)(baseStats[5], 0xFF));
    }

    g_session.m_standardStr = (std::max)(0, statCosts[0]);
    g_session.m_standardAgi = (std::max)(0, statCosts[1]);
    g_session.m_standardVit = (std::max)(0, statCosts[2]);
    g_session.m_standardInt = (std::max)(0, statCosts[3]);
    g_session.m_standardDex = (std::max)(0, statCosts[4]);
    g_session.m_standardLuk = (std::max)(0, statCosts[5]);
    SyncLocalPlayerPrimaryStatsFromSession(mode);
}

void ApplyCombatStatusSummary(CGameMode& mode,
    int attack,
    int refineAttack,
    int matkMax,
    int matkMin,
    int itemDef,
    int plusDef,
    int mdef,
    int plusMdef,
    int hit,
    int flee,
    int plusFlee,
    int critical,
    int aspdDisplay,
    int plusAspd)
{
    g_session.m_attPower = (std::max)(0, attack);
    g_session.m_refiningPower = (std::max)(0, refineAttack);
    g_session.m_maxMatkPower = (std::max)(0, matkMax);
    g_session.m_minMatkPower = (std::max)(0, matkMin);
    g_session.m_itemDefPower = (std::max)(0, itemDef);
    g_session.m_plusDefPower = (std::max)(0, plusDef);
    g_session.m_mdefPower = (std::max)(0, mdef);
    g_session.m_plusMdefPower = (std::max)(0, plusMdef);
    g_session.m_hitSuccessValue = (std::max)(0, hit);
    g_session.m_avoidSuccessValue = (std::max)(0, flee);
    g_session.m_plusAvoidSuccessValue = (std::max)(0, plusFlee);
    g_session.m_criticalSuccessValue = (std::max)(0, critical);
    g_session.m_aspd = (std::max)(0, aspdDisplay);
    g_session.m_plusAspd = (std::max)(0, plusAspd);
    SyncLocalPlayerPrimaryStatsFromSession(mode);
}

bool ApplySelfStatusUpdateToSession(u32 statusType, u32 value)
{
    if (ApplyCombatStatusParamToSession(statusType, static_cast<int>(value), true)) {
        return true;
    }

    CHARACTER_INFO* info = g_session.GetMutableSelectedCharacterInfo();
    switch (statusType) {
    case kStatusBaseExp:
        g_session.SetBaseExpValue(static_cast<int>(value));
        return true;
    case kStatusJobExp:
        g_session.SetJobExpValue(static_cast<int>(value));
        return true;
    case kStatusNextBaseExp:
        g_session.SetNextBaseExpValue(static_cast<int>(value));
        return true;
    case kStatusNextJobExp:
        g_session.SetNextJobExpValue(static_cast<int>(value));
        return true;
    case kStatusWeight:
        g_session.m_weight = value;
        return true;
    case kStatusMaxWeight:
        g_session.m_maxWeight = value;
        return true;
    default:
        break;
    }

    if (!info) {
        return false;
    }

    switch (statusType) {
    case kStatusHp:
        info->hp = static_cast<s16>(ClampToU16(value));
        if (info->maxhp < info->hp) {
            info->maxhp = info->hp;
        }
        return true;
    case kStatusMaxHp:
        info->maxhp = static_cast<s16>(ClampToU16(value));
        if (info->hp > info->maxhp) {
            info->hp = info->maxhp;
        }
        return true;
    case kStatusSp:
        info->sp = static_cast<s16>(ClampToU16(value));
        if (info->maxsp < info->sp) {
            info->maxsp = info->sp;
        }
        return true;
    case kStatusMaxSp:
        info->maxsp = static_cast<s16>(ClampToU16(value));
        if (info->sp > info->maxsp) {
            info->sp = info->maxsp;
        }
        return true;
    case kStatusBaseLevel:
        info->level = static_cast<s16>(ClampToU16(value));
        return true;
    case kStatusJobLevel:
        info->joblevel = static_cast<int>(value);
        return true;
    case kStatusZeny:
        info->money = static_cast<int>(value);
        return true;
    case kStatusStatusPoint:
        info->sppoint = static_cast<s16>(ClampToU16(value));
        return true;
    case kStatusSkillPoint:
        info->jobpoint = static_cast<s16>(ClampToU16(value));
        return true;
    default:
        return false;
    }
}

bool BuildNormalInventoryItem(const PacketView& packet, const u8* entry, ITEM_INFO& outItem)
{
    if (!entry) {
        return false;
    }

    outItem = ITEM_INFO{};
    outItem.m_itemIndex = ReadLE16(entry + 0);
    outItem.SetItemId(ReadLE16(entry + 2));
    outItem.m_itemType = entry[4];
    outItem.m_isIdentified = entry[5];
    outItem.m_num = ReadLE16(entry + 6);
    // Stackable lists send the available equip location, not the worn state.
    // Equipped ammunition is reported separately by ZC_EQUIP_ARROW (0x013C).
    outItem.m_location = ReadLE16(entry + 8);
    if (outItem.IsAmmunition()) {
        outItem.m_location = ITEM_INFO::kAmmoWearLocation;
    }

    const int entrySizeValue = ro::net::GetActiveStackableItemListEntrySize(packet.packetId);
    if (entrySizeValue <= 0) {
        return false;
    }
    const size_t entrySize = static_cast<size_t>(entrySizeValue);

    if (entrySize >= 18) {
        outItem.m_slot[0] = ReadLE16(entry + 10);
        outItem.m_slot[1] = ReadLE16(entry + 12);
        outItem.m_slot[2] = ReadLE16(entry + 14);
        outItem.m_slot[3] = ReadLE16(entry + 16);
    }
    if (entrySize >= 22) {
        outItem.m_deleteTime = static_cast<int>(ReadLE32(entry + 18));
    }

    return outItem.m_itemIndex != 0;
}

bool BuildEquipInventoryItem(const PacketView& packet, const u8* entry, ITEM_INFO& outItem)
{
    if (!entry) {
        return false;
    }

    outItem = ITEM_INFO{};
    outItem.m_itemIndex = ReadLE16(entry + 0);
    outItem.SetItemId(ReadLE16(entry + 2));
    outItem.m_itemType = entry[4];
    outItem.m_isIdentified = entry[5];
    outItem.m_location = ReadLE16(entry + 6);
    outItem.m_wearLocation = ReadLE16(entry + 8);
    outItem.m_isDamaged = entry[10];
    outItem.m_refiningLevel = entry[11];
    outItem.m_slot[0] = ReadLE16(entry + 12);
    outItem.m_slot[1] = ReadLE16(entry + 14);
    outItem.m_slot[2] = ReadLE16(entry + 16);
    outItem.m_slot[3] = ReadLE16(entry + 18);
    outItem.m_num = 1;

    const int entrySizeValue = ro::net::GetActiveEquipmentItemListEntrySize(packet.packetId);
    if (entrySizeValue <= 0) {
        return false;
    }
    const size_t entrySize = static_cast<size_t>(entrySizeValue);

    if (entrySize >= 24) {
        outItem.m_deleteTime = static_cast<int>(ReadLE32(entry + 20));
    }
    if (entrySize >= 26) {
        outItem.m_isYours = ReadLE16(entry + 24);
    }

    if (outItem.m_wearLocation != 0) {
        DbgLog("[GameMode] equip inventory entry pkt=0x%04X index=%u item=%u location=0x%04X wear=0x%04X damaged=%u refine=%u yours=%u\n",
            static_cast<unsigned int>(packet.packetId),
            outItem.m_itemIndex,
            outItem.GetItemId(),
            static_cast<unsigned int>(outItem.m_location),
            static_cast<unsigned int>(outItem.m_wearLocation),
            static_cast<unsigned int>(outItem.m_isDamaged),
            static_cast<unsigned int>(outItem.m_refiningLevel),
            static_cast<unsigned int>(outItem.m_isYours));
    }

    return outItem.m_itemIndex != 0;
}

void ApplySkillMetadata(PLAYER_SKILL_INFO& skillInfo)
{
    g_skillMgr.EnsureLoaded();
    const SkillMetadata* metadata = g_skillMgr.GetSkillMetadata(skillInfo.SKID);
    if (!metadata) {
        if (skillInfo.skillName.empty()) {
            skillInfo.skillName = skillInfo.skillIdName.empty()
                ? "Skill " + std::to_string(skillInfo.SKID) : skillInfo.skillIdName;
        }
        return;
    }

    if (skillInfo.skillIdName.empty()) {
        skillInfo.skillIdName = metadata->skillIdName;
    }
    if (skillInfo.skillName.empty()) {
        skillInfo.skillName = metadata->displayName.empty() ? metadata->skillIdName : metadata->displayName;
    }
    if (skillInfo.descriptionLines.empty()) {
        skillInfo.descriptionLines = metadata->descriptionLines;
    }
    if (skillInfo.skillMaxLv <= 0) {
        skillInfo.skillMaxLv = metadata->maxLevel > 0
            ? metadata->maxLevel : static_cast<int>(metadata->levelSpCosts.size());
    }
}

bool BuildPlayerSkillListEntry(const u8* entry, PLAYER_SKILL_INFO& outSkill)
{
    if (!entry) {
        return false;
    }

    outSkill = {};
    outSkill.m_isValid = 1;
    outSkill.SKID = ReadLE16(entry + 0);
    outSkill.type = static_cast<int>(ReadLE32(entry + 2));
    outSkill.level = static_cast<int>(ReadLE16(entry + 6));
    outSkill.spcost = static_cast<int>(ReadLE16(entry + 8));
    outSkill.attackRange = static_cast<int>(ReadLE16(entry + 10));
    size_t nameLength = 0;
    while (nameLength < 24 && entry[12 + nameLength] != 0) {
        ++nameLength;
    }
    outSkill.skillIdName.assign(reinterpret_cast<const char*>(entry + 12), nameLength);
    outSkill.upgradable = static_cast<int>(entry[36]);
    ApplySkillMetadata(outSkill);
    return outSkill.SKID != 0;
}

static bool IsHomunSkillTreeSkid(int skid)
{
    return skid >= 0x1F40 && skid < 0x1F51;
}

static bool IsMercSkillTreeSkid(int skid)
{
    return skid >= 0x2008 && skid < 0x202E;
}

enum class SkillInfoListTarget {
    Player,
    Homun,
    Merc,
};

static void HandleSkillInfoListByTarget(CGameMode&, const PacketView& packet, SkillInfoListTarget target)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    DbgLog("[GameMode] skill list pkt=0x%04X len=%u target=%d\n",
        static_cast<unsigned int>(packet.packetId),
        static_cast<unsigned int>(packet.packetLength),
        static_cast<int>(target));

    switch (target) {
    case SkillInfoListTarget::Player:
        g_session.ClearSkillItems();
        break;
    case SkillInfoListTarget::Homun:
        g_session.ClearHomunSkillItems();
        break;
    case SkillInfoListTarget::Merc:
        g_session.ClearMercSkillItems();
        break;
    }

    for (size_t offset = 4; offset + 37 <= static_cast<size_t>(packet.packetLength); offset += 37) {
        PLAYER_SKILL_INFO skillInfo;
        if (!BuildPlayerSkillListEntry(packet.data + offset, skillInfo)) {
            continue;
        }
        const int skid = skillInfo.SKID;
        if (target == SkillInfoListTarget::Player) {
            // The server supplies this character's tree, including custom and newer IDs.
            g_session.SetSkillItem(skillInfo);
        } else if (target == SkillInfoListTarget::Homun) {
            if (!IsHomunSkillTreeSkid(skid)) {
                continue;
            }
            g_session.SetHomunSkillItem(skillInfo);
        } else {
            if (!IsMercSkillTreeSkid(skid)) {
                continue;
            }
            g_session.SetMercSkillItem(skillInfo);
        }
        DbgLog("[GameMode] skill list entry skid=%d level=%d sp=%d upgradable=%d\n",
            skillInfo.SKID,
            skillInfo.level,
            skillInfo.spcost,
            skillInfo.upgradable);
    }
}

bool TryGetExistingPlayerSkillInfo(int skillId, PLAYER_SKILL_INFO& outSkill)
{
    for (const PLAYER_SKILL_INFO& skillInfo : g_session.GetSkillItems()) {
        if (skillInfo.SKID == skillId) {
            outSkill = skillInfo;
            return true;
        }
    }
    return false;
}

static bool TryGetExistingHomunSkillInfo(int skillId, PLAYER_SKILL_INFO& outSkill)
{
    for (const PLAYER_SKILL_INFO& skillInfo : g_session.GetHomunSkillItems()) {
        if (skillInfo.SKID == skillId) {
            outSkill = skillInfo;
            return true;
        }
    }
    return false;
}

static bool TryGetExistingMercSkillInfo(int skillId, PLAYER_SKILL_INFO& outSkill)
{
    for (const PLAYER_SKILL_INFO& skillInfo : g_session.GetMercSkillItems()) {
        if (skillInfo.SKID == skillId) {
            outSkill = skillInfo;
            return true;
        }
    }
    return false;
}

void HandlePlayerSkillList(CGameMode& mode, const PacketView& packet)
{
    HandleSkillInfoListByTarget(mode, packet, SkillInfoListTarget::Player);
}

void HandleHomunSkillList(CGameMode& mode, const PacketView& packet)
{
    HandleSkillInfoListByTarget(mode, packet, SkillInfoListTarget::Homun);
}

void HandleMercSkillList(CGameMode& mode, const PacketView& packet)
{
    HandleSkillInfoListByTarget(mode, packet, SkillInfoListTarget::Merc);
}

static void ApplySkillUpdatePayload(const u8* data, PLAYER_SKILL_INFO& skillInfo, void (CSession::*setItem)(const PLAYER_SKILL_INFO&))
{
    skillInfo.level = static_cast<int>(ReadLE16(data + 4));
    skillInfo.spcost = static_cast<int>(ReadLE16(data + 6));
    skillInfo.attackRange = static_cast<int>(ReadLE16(data + 8));
    skillInfo.upgradable = static_cast<int>(data[10]);
    ApplySkillMetadata(skillInfo);
    (g_session.*setItem)(skillInfo);
}

void HandlePlayerSkillUpdate(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 11) {
        return;
    }

    if (CGameMode* gameMode = g_modeMgr.GetCurrentGameMode()) {
        gameMode->m_isReqUpgradeSkillLevel = 0;
    }

    DbgLog("[GameMode] skill update pkt=0x%04X len=%u skid=%u level=%u sp=%u range=%u upgradable=%u\n",
        static_cast<unsigned int>(packet.packetId),
        static_cast<unsigned int>(packet.packetLength),
        static_cast<unsigned int>(ReadLE16(packet.data + 2)),
        static_cast<unsigned int>(ReadLE16(packet.data + 4)),
        static_cast<unsigned int>(ReadLE16(packet.data + 6)),
        static_cast<unsigned int>(ReadLE16(packet.data + 8)),
        static_cast<unsigned int>(packet.data[10]));
    PLAYER_SKILL_INFO skillInfo;
    skillInfo.SKID = static_cast<int>(ReadLE16(packet.data + 2));
    if (!TryGetExistingPlayerSkillInfo(skillInfo.SKID, skillInfo)) {
        skillInfo = {};
        skillInfo.SKID = static_cast<int>(ReadLE16(packet.data + 2));
        skillInfo.m_isValid = 1;
    }

    ApplySkillUpdatePayload(packet.data, skillInfo, &CSession::SetSkillItem);
}

void HandleHomunSkillUpdate(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 11) {
        return;
    }

    if (CGameMode* gameMode = g_modeMgr.GetCurrentGameMode()) {
        gameMode->m_isReqUpgradeSkillLevel = 0;
    }

    DbgLog("[GameMode] homun skill update pkt=0x%04X skid=%u level=%u\n",
        static_cast<unsigned int>(packet.packetId),
        static_cast<unsigned int>(ReadLE16(packet.data + 2)),
        static_cast<unsigned int>(ReadLE16(packet.data + 4)));
    PLAYER_SKILL_INFO skillInfo;
    skillInfo.SKID = static_cast<int>(ReadLE16(packet.data + 2));
    if (!TryGetExistingHomunSkillInfo(skillInfo.SKID, skillInfo)) {
        skillInfo = {};
        skillInfo.SKID = static_cast<int>(ReadLE16(packet.data + 2));
        skillInfo.m_isValid = 1;
    }

    ApplySkillUpdatePayload(packet.data, skillInfo, &CSession::SetHomunSkillItem);
}

void HandleMercSkillUpdate(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 11) {
        return;
    }

    if (CGameMode* gameMode = g_modeMgr.GetCurrentGameMode()) {
        gameMode->m_isReqUpgradeSkillLevel = 0;
    }

    DbgLog("[GameMode] merc skill update pkt=0x%04X skid=%u level=%u\n",
        static_cast<unsigned int>(packet.packetId),
        static_cast<unsigned int>(ReadLE16(packet.data + 2)),
        static_cast<unsigned int>(ReadLE16(packet.data + 4)));
    PLAYER_SKILL_INFO skillInfo;
    skillInfo.SKID = static_cast<int>(ReadLE16(packet.data + 2));
    if (!TryGetExistingMercSkillInfo(skillInfo.SKID, skillInfo)) {
        skillInfo = {};
        skillInfo.SKID = static_cast<int>(ReadLE16(packet.data + 2));
        skillInfo.m_isValid = 1;
    }

    ApplySkillUpdatePayload(packet.data, skillInfo, &CSession::SetMercSkillItem);
}

void HandlePlayerSkillAdd(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 39) {
        return;
    }

    if (CGameMode* gameMode = g_modeMgr.GetCurrentGameMode()) {
        gameMode->m_isReqUpgradeSkillLevel = 0;
    }

    DbgLog("[GameMode] add skill pkt=0x%04X len=%u\n",
        static_cast<unsigned int>(packet.packetId),
        static_cast<unsigned int>(packet.packetLength));
    PLAYER_SKILL_INFO skillInfo;
    if (!BuildPlayerSkillListEntry(packet.data + 2, skillInfo)) {
        return;
    }
    g_session.SetSkillItem(skillInfo);
}

void HandleShortcutKeyList(CGameMode&, const PacketView& packet)
{
    constexpr size_t kShortcutEntrySize = 7;
    constexpr size_t kShortcutPayloadSize = static_cast<size_t>(kShortcutSlotCount) * kShortcutEntrySize;
    constexpr size_t kExpectedPacketSize = 2 + kShortcutPayloadSize;
    if (!packet.data || packet.packetLength < kExpectedPacketSize) {
        return;
    }

    g_session.ClearShortcutSlots();
    for (int index = 0; index < kShortcutSlotCount; ++index) {
        const size_t offset = 2 + static_cast<size_t>(index) * kShortcutEntrySize;
        const unsigned char isSkill = packet.data[offset + 0];
        const unsigned int id = ReadLE32(packet.data + offset + 1);
        const unsigned short count = ReadLE16(packet.data + offset + 5);
        g_session.SetShortcutSlotByAbsoluteIndex(index, isSkill, id, count);
    }

    DbgLog("[GameMode] shortcut key list synced slots=%d\n", kShortcutSlotCount);
}

void HandleNormalInventoryList(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    if (!ro::net::IsActiveNormalInventoryListPacket(packet.packetId)) {
        return;
    }

    const int entrySizeValue = ro::net::GetActiveStackableItemListEntrySize(packet.packetId);
    if (entrySizeValue <= 0) {
        return;
    }
    const size_t entrySize = static_cast<size_t>(entrySizeValue);

    const size_t payloadSize = static_cast<size_t>(packet.packetLength - 4);
    if (entrySize == 0 || payloadSize < entrySize) {
        return;
    }

    g_session.ClearInventoryItems();
    for (size_t offset = 4; offset + entrySize <= static_cast<size_t>(packet.packetLength); offset += entrySize) {
        ITEM_INFO itemInfo;
        if (BuildNormalInventoryItem(packet, packet.data + offset, itemInfo)) {
            g_session.SetInventoryItem(itemInfo);
        }
    }
}

void HandleEquipInventoryList(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    if (!ro::net::IsActiveEquipInventoryListPacket(packet.packetId)) {
        return;
    }

    const int entrySizeValue = ro::net::GetActiveEquipmentItemListEntrySize(packet.packetId);
    if (entrySizeValue <= 0) {
        return;
    }
    const size_t entrySize = static_cast<size_t>(entrySizeValue);

    g_session.ClearEquipmentInventoryItems();
    for (size_t offset = 4; offset + entrySize <= static_cast<size_t>(packet.packetLength); offset += entrySize) {
        ITEM_INFO itemInfo;
        if (!BuildEquipInventoryItem(packet, packet.data + offset, itemInfo)) {
            continue;
        }
        g_session.AddInventoryItem(itemInfo);
    }
    // Item IDs and wear masks do not describe the server's visible appearance.
    // Keep the character-selection look until actor sprite-change packets update it.
}

bool BuildStorageItemFromAddPacket(const PacketView& packet, ITEM_INFO& outItem)
{
    if (!packet.data) {
        return false;
    }

    outItem = ITEM_INFO{};
    outItem.m_itemIndex = ReadLE16(packet.data + 2);
    outItem.m_num = static_cast<int>(ReadLE32(packet.data + 4));
    outItem.SetItemId(ReadLE16(packet.data + 8));

    if (packet.packetId == ro::net::GetActiveMapReceiveProfile().storageItemAddedBasic) {
        if (packet.packetLength < 21) {
            return false;
        }
        outItem.m_isIdentified = packet.data[10];
        outItem.m_isDamaged = packet.data[11];
        outItem.m_refiningLevel = packet.data[12];
        outItem.m_slot[0] = ReadLE16(packet.data + 13);
        outItem.m_slot[1] = ReadLE16(packet.data + 15);
        outItem.m_slot[2] = ReadLE16(packet.data + 17);
        outItem.m_slot[3] = ReadLE16(packet.data + 19);
    } else if (ro::net::IsActiveStorageItemAddedTypedPacket(packet.packetId)) {
        if (packet.packetLength < 22) {
            return false;
        }
        outItem.m_itemType = packet.data[10];
        outItem.m_isIdentified = packet.data[11];
        outItem.m_isDamaged = packet.data[12];
        outItem.m_refiningLevel = packet.data[13];
        outItem.m_slot[0] = ReadLE16(packet.data + 14);
        outItem.m_slot[1] = ReadLE16(packet.data + 16);
        outItem.m_slot[2] = ReadLE16(packet.data + 18);
        outItem.m_slot[3] = ReadLE16(packet.data + 20);
    } else {
        return false;
    }

    if (outItem.m_num <= 0) {
        outItem.m_num = 1;
    }
    return outItem.m_itemIndex != 0;
}

void HandleStorageStatus(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const int currentCount = static_cast<int>(ReadLE16(packet.data + 2));
    const int maxCount = static_cast<int>(ReadLE16(packet.data + 4));
    g_session.OpenStorage(currentCount, maxCount);
    g_windowMgr.CloseNpcDialogWindows();
    g_windowMgr.CloseNpcShopWindows();
    g_windowMgr.MakeWindow(UIWindowMgr::WID_ITEMWND);
    g_windowMgr.MakeWindow(UIWindowMgr::WID_STORAGEWND);
    DbgLog("[GameMode] storage status current=%d max=%d\n", currentCount, maxCount);
}

void HandleNormalStorageList(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    if (!ro::net::IsActiveNormalStorageListPacket(packet.packetId)) {
        return;
    }

    const int entrySizeValue = ro::net::GetActiveStackableItemListEntrySize(packet.packetId);
    if (entrySizeValue <= 0) {
        return;
    }
    const size_t entrySize = static_cast<size_t>(entrySizeValue);

    for (size_t offset = 4; offset + entrySize <= static_cast<size_t>(packet.packetLength); offset += entrySize) {
        ITEM_INFO itemInfo;
        if (BuildNormalInventoryItem(packet, packet.data + offset, itemInfo)) {
            g_session.SetStorageItem(itemInfo);
        }
    }
}

void HandleEquipStorageList(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    if (!ro::net::IsActiveEquipStorageListPacket(packet.packetId)) {
        return;
    }

    const int entrySizeValue = ro::net::GetActiveEquipmentItemListEntrySize(packet.packetId);
    if (entrySizeValue <= 0) {
        return;
    }
    const size_t entrySize = static_cast<size_t>(entrySizeValue);

    for (size_t offset = 4; offset + entrySize <= static_cast<size_t>(packet.packetLength); offset += entrySize) {
        ITEM_INFO itemInfo;
        if (BuildEquipInventoryItem(packet, packet.data + offset, itemInfo)) {
            itemInfo.m_wearLocation = 0;
            g_session.SetStorageItem(itemInfo);
        }
    }
}

void HandleStorageItemAdded(CGameMode&, const PacketView& packet)
{
    ITEM_INFO itemInfo;
    if (!BuildStorageItemFromAddPacket(packet, itemInfo)) {
        return;
    }

    g_session.AddStorageItem(itemInfo);
    DbgLog("[GameMode] storage add pkt=0x%04X index=%u amount=%d item=%u type=%u\n",
        static_cast<unsigned int>(packet.packetId),
        static_cast<unsigned int>(itemInfo.m_itemIndex),
        itemInfo.m_num,
        static_cast<unsigned int>(itemInfo.GetItemId()),
        static_cast<unsigned int>(itemInfo.m_itemType));
}

void HandleStorageItemRemoved(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 8) {
        return;
    }

    const unsigned int itemIndex = ReadLE16(packet.data + 2);
    const int amount = static_cast<int>(ReadLE32(packet.data + 4));
    g_session.RemoveStorageItem(itemIndex, amount);
    DbgLog("[GameMode] storage remove index=%u amount=%d\n",
        static_cast<unsigned int>(itemIndex),
        amount);
}

void HandleStorageClose(CGameMode&, const PacketView&)
{
    g_session.CloseStorage();
    g_windowMgr.CloseStorageWindows();
    DbgLog("[GameMode] storage close\n");
}

void HandleStoragePasswordRequest(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    const u16 info = ReadLE16(packet.data + 2);
    DbgLog("[GameMode] storage password request info=%u\n", static_cast<unsigned int>(info));
    g_windowMgr.PushChatEvent("Storage password flow is not implemented yet.", 0x000000FFu, 6);
}

void HandleStoragePasswordResult(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u16 result = ReadLE16(packet.data + 2);
    const u16 errorCount = ReadLE16(packet.data + 4);
    DbgLog("[GameMode] storage password result=%u errors=%u\n",
        static_cast<unsigned int>(result),
        static_cast<unsigned int>(errorCount));
}

void HandleItemPickupAck(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 23) {
        return;
    }

    if (!ro::net::IsActiveItemPickupAckPacket(packet.packetId)) {
        return;
    }

    const int result = packet.data[22];
    if (result != 0) {
        return;
    }

    ITEM_INFO itemInfo;
    itemInfo.m_itemIndex = ReadLE16(packet.data + 2);
    itemInfo.m_num = ReadLE16(packet.data + 4);
    itemInfo.SetItemId(ReadLE16(packet.data + 6));
    itemInfo.m_isIdentified = packet.data[8];
    itemInfo.m_isDamaged = packet.data[9];
    itemInfo.m_refiningLevel = packet.data[10];
    itemInfo.m_slot[0] = ReadLE16(packet.data + 11);
    itemInfo.m_slot[1] = ReadLE16(packet.data + 13);
    itemInfo.m_slot[2] = ReadLE16(packet.data + 15);
    itemInfo.m_slot[3] = ReadLE16(packet.data + 17);
    itemInfo.m_location = ReadLE16(packet.data + 19);
    itemInfo.m_wearLocation = 0;
    itemInfo.m_itemType = packet.data[21];
    if (itemInfo.IsAmmunition()) {
        itemInfo.m_location = ITEM_INFO::kAmmoWearLocation;
    }
    if (packet.packetLength >= 27) {
        itemInfo.m_deleteTime = static_cast<int>(ReadLE32(packet.data + 23));
    }
    if (packet.packetLength >= 29) {
        itemInfo.m_isYours = ReadLE16(packet.data + 27);
    }

    DbgLog("[GameMode] pickup ack pkt=0x%04X index=%u amount=%d item=%u type=%u location=0x%04X wear=0x%04X result=%d expire=%d yours=%u\n",
        static_cast<unsigned int>(packet.packetId),
        static_cast<unsigned int>(itemInfo.m_itemIndex),
        itemInfo.m_num,
        itemInfo.GetItemId(),
        static_cast<unsigned int>(itemInfo.m_itemType),
        static_cast<unsigned int>(itemInfo.m_location),
        static_cast<unsigned int>(itemInfo.m_wearLocation),
        result,
        itemInfo.m_deleteTime,
        static_cast<unsigned int>(itemInfo.m_isYours));

    const u32 pickedObjectAid = mode.m_pickupReqItemNaidList.empty()
        ? 0
        : mode.m_pickupReqItemNaidList.front();
    if (pickedObjectAid != 0) {
        StartLocalPickupAnimation(mode, pickedObjectAid);
    }

    g_session.AddInventoryItem(itemInfo);
    mode.m_pickupReqItemNaidList.clear();
    mode.m_lastPickupRequestTick = 0;
}

void UpsertGroundItem(CGameMode& mode,
    u32 objectId,
    u16 itemId,
    u8 identified,
    u16 tileX,
    u16 tileY,
    u16 amount,
    u8 subX,
    u8 subY,
    bool playDropAnimation)
{
    const auto existingIt = mode.m_groundItemList.find(objectId);
    const bool existed = existingIt != mode.m_groundItemList.end();
    GroundItemState& item = mode.m_groundItemList[objectId];
    item.objectId = objectId;
    item.itemId = itemId;
    item.identified = identified;
    item.tileX = tileX;
    item.tileY = tileY;
    item.amount = amount;
    item.subX = subX;
    item.subY = subY;
    item.pendingDropAnimation = playDropAnimation ? 1 : 0;
    DbgLog("[GroundItem] entry obj=%u item=%u amount=%u pos=%u,%u sub=%u,%u existed=%d dropAnim=%d\n",
        objectId,
        static_cast<unsigned int>(itemId),
        static_cast<unsigned int>(amount),
        static_cast<unsigned int>(tileX),
        static_cast<unsigned int>(tileY),
        static_cast<unsigned int>(subX),
        static_cast<unsigned int>(subY),
        existed ? 1 : 0,
        playDropAnimation ? 1 : 0);
}

void HandleGroundItemEntry(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 17) {
        return;
    }

    if (!ro::net::IsActiveGroundItemEntryPacket(packet.packetId)) {
        return;
    }

    const u32 objectId = ReadLE32(packet.data + 2);
    const u16 itemId = ReadLE16(packet.data + 6);
    const u8 identified = packet.data[8];
    const u16 tileX = ReadLE16(packet.data + 9);
    const u16 tileY = ReadLE16(packet.data + 11);

    if (!ro::net::IsActiveGroundItemDroppedPacket(packet.packetId)) {
        const u16 amount = ReadLE16(packet.data + 13);
        const u8 subX = packet.data[15];
        const u8 subY = packet.data[16];
        UpsertGroundItem(mode, objectId, itemId, identified, tileX, tileY, amount, subX, subY, false);
        return;
    }

    const u8 subX = packet.data[13];
    const u8 subY = packet.data[14];
    const u16 amount = ReadLE16(packet.data + 15);
    UpsertGroundItem(mode, objectId, itemId, identified, tileX, tileY, amount, subX, subY, true);
}

void HandleGroundItemDisappear(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 objectId = ReadLE32(packet.data + 2);
    const auto stateIt = mode.m_groundItemList.find(objectId);
    const bool hadState = stateIt != mode.m_groundItemList.end();
    const u32 itemId = hadState ? stateIt->second.itemId : 0;
    const u16 amount = hadState ? stateIt->second.amount : 0;
    bool hadWorldItem = false;
    if (mode.m_world) {
        for (CItem* item : mode.m_world->m_itemList) {
            if (item && item->m_aid == objectId) {
                hadWorldItem = true;
                break;
            }
        }
    }
    const bool matchedActor = mode.m_runtimeActors.find(objectId) != mode.m_runtimeActors.end();
    DbgLog("[GroundItem] disappear obj=%u hadState=%d item=%u amount=%u worldItem=%d actorMatch=%d\n",
        objectId,
        hadState ? 1 : 0,
        itemId,
        static_cast<unsigned int>(amount),
        hadWorldItem ? 1 : 0,
        matchedActor ? 1 : 0);
    mode.m_groundItemList.erase(objectId);
    mode.m_pickupReqItemNaidList.remove(objectId);
    if (mode.m_pickupReqItemNaidList.empty()) {
        mode.m_lastPickupRequestTick = 0;
    }
}

void HandleItemRemove(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data) {
        return;
    }

    if (!ro::net::IsActiveItemRemovePacket(packet.packetId)) {
        return;
    }

    unsigned int itemIndex = 0;
    int amount = 0;
    if (!ro::net::IsActiveExtendedItemRemovePacket(packet.packetId)) {
        if (packet.packetLength < 6) {
            return;
        }
        itemIndex = ReadLE16(packet.data + 2);
        amount = static_cast<int>(ReadLE16(packet.data + 4));
    } else {
        if (packet.packetLength < 8) {
            return;
        }
        itemIndex = ReadLE16(packet.data + 4);
        amount = static_cast<int>(ReadLE16(packet.data + 6));
    }

    if (mode.m_waitingItemThrowAck == static_cast<int>(itemIndex)) {
        mode.m_waitingItemThrowAck = 0;
    }

    g_session.RemoveInventoryItem(itemIndex, amount);
}

void HandleEquipItemAck(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 7) {
        return;
    }

    const unsigned int itemIndex = ReadLE16(packet.data + 2);
    const int wearLocation = static_cast<int>(ReadLE16(packet.data + 4));
    const int result = packet.data[6];
    if (mode.m_waitingWearEquipAck == itemIndex) {
        mode.m_waitingWearEquipAck = 0;
    }

    if (result == 0 || itemIndex == 0 || wearLocation == 0) {
        DbgLog("[GameMode] equip ack index=%u wear=0x%04X ok=%d\n",
            itemIndex,
            static_cast<unsigned int>(wearLocation),
            result);
        return;
    }

    g_session.ClearInventoryWearLocationMask(wearLocation, itemIndex);
    g_session.SetInventoryItemWearLocation(itemIndex, wearLocation);
    DbgLog("[GameMode] equip ack index=%u wear=0x%04X ok=%d\n",
        itemIndex,
        static_cast<unsigned int>(wearLocation),
        result);
}

void HandleAmmoEquip(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    const unsigned int itemIndex = ReadLE16(packet.data + 2);
    const ITEM_INFO* item = g_session.GetInventoryItemByIndex(itemIndex);
    if (!item || !item->IsAmmunition()) {
        return;
    }

    if (mode.m_waitingWearEquipAck == itemIndex) {
        mode.m_waitingWearEquipAck = 0;
    }
    g_session.ClearInventoryWearLocationMask(ITEM_INFO::kAmmoWearLocation, itemIndex);
    g_session.SetInventoryItemWearLocation(itemIndex, ITEM_INFO::kAmmoWearLocation);
    DbgLog("[GameMode] ammunition equipped index=%u\n", itemIndex);
}

void HandleUnequipItemAck(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 7) {
        return;
    }

    const unsigned int itemIndex = ReadLE16(packet.data + 2);
    const int wearLocation = static_cast<int>(ReadLE16(packet.data + 4));
    const int result = packet.data[6];
    if (mode.m_waitingTakeoffEquipAck == itemIndex) {
        mode.m_waitingTakeoffEquipAck = 0;
    }

    if (result == 0 || itemIndex == 0) {
        DbgLog("[GameMode] unequip ack index=%u wear=0x%04X ok=%d\n",
            itemIndex,
            static_cast<unsigned int>(wearLocation),
            result);
        return;
    }

    g_session.SetInventoryItemWearLocation(itemIndex, 0);
    DbgLog("[GameMode] unequip ack index=%u wear=0x%04X ok=%d\n",
        itemIndex,
        static_cast<unsigned int>(wearLocation),
        result);
}

bool ApplySelfStatusUpdate(CGameMode& mode, u32 statusType, u32 value)
{
    const bool updatedSession = ApplySelfStatusUpdateToSession(statusType, value);
    if (statusType == kStatusCartInfo) {
        UpdateKnownLocalCartState(true);
        ApplyPendingLocalCartState(mode);
        return true;
    }

    if (!mode.m_world || !mode.m_world->m_player) {
        return updatedSession;
    }

    CPlayer* player = mode.m_world->m_player;
    switch (statusType) {
    case kStatusSpeed:
        player->m_speed = value;
        return true;
    case kStatusHp:
        player->m_Hp = ClampToU16(value);
        return true;
    case kStatusMaxHp:
        player->m_MaxHp = ClampToU16(value);
        if (player->m_Hp > player->m_MaxHp) {
            player->m_Hp = player->m_MaxHp;
        }
        return true;
    case kStatusSp:
        player->m_Sp = ClampToU16(value);
        return true;
    case kStatusMaxSp:
        player->m_MaxSp = ClampToU16(value);
        if (player->m_Sp > player->m_MaxSp) {
            player->m_Sp = player->m_MaxSp;
        }
        return true;
    case kStatusBaseLevel:
        player->m_clevel = ClampToU16(value);
        return true;
    case kStatusJobLevel:
        return updatedSession;
    case kStatusBaseExp:
    case kStatusJobExp:
        player->m_Exp = static_cast<int>(value);
        return true;
    default:
        return updatedSession;
    }
}

bool ApplySelfStatUpdate(CGameMode& mode, u32 statusType, u32 baseValue, u32 plusValue)
{
    switch (statusType) {
    case kStatusStr:
        g_session.m_plusStr = static_cast<int>(plusValue);
        break;
    case kStatusAgi:
        g_session.m_plusAgi = static_cast<int>(plusValue);
        break;
    case kStatusVit:
        g_session.m_plusVit = static_cast<int>(plusValue);
        break;
    case kStatusInt:
        g_session.m_plusInt = static_cast<int>(plusValue);
        break;
    case kStatusDex:
        g_session.m_plusDex = static_cast<int>(plusValue);
        break;
    case kStatusLuk:
        g_session.m_plusLuk = static_cast<int>(plusValue);
        break;
    default:
        break;
    }

    CHARACTER_INFO* info = g_session.GetMutableSelectedCharacterInfo();
    if (info) {
        switch (statusType) {
        case kStatusStr:
            info->Str = static_cast<u8>((std::min)(baseValue, static_cast<u32>(0xFFu)));
            break;
        case kStatusAgi:
            info->Agi = static_cast<u8>((std::min)(baseValue, static_cast<u32>(0xFFu)));
            break;
        case kStatusVit:
            info->Vit = static_cast<u8>((std::min)(baseValue, static_cast<u32>(0xFFu)));
            break;
        case kStatusInt:
            info->Int = static_cast<u8>((std::min)(baseValue, static_cast<u32>(0xFFu)));
            break;
        case kStatusDex:
            info->Dex = static_cast<u8>((std::min)(baseValue, static_cast<u32>(0xFFu)));
            break;
        case kStatusLuk:
            info->Luk = static_cast<u8>((std::min)(baseValue, static_cast<u32>(0xFFu)));
            break;
        default:
            break;
        }
    }

    if (!mode.m_world || !mode.m_world->m_player) {
        return info != nullptr;
    }

    const u16 totalValue = ClampToU16(baseValue + plusValue);
    CPlayer* player = mode.m_world->m_player;
    switch (statusType) {
    case kStatusStr:
        player->m_Str = totalValue;
        return true;
    case kStatusAgi:
        player->m_Agi = totalValue;
        return true;
    case kStatusVit:
        player->m_Vit = totalValue;
        return true;
    case kStatusInt:
        player->m_Int = totalValue;
        return true;
    case kStatusDex:
        player->m_Dex = totalValue;
        return true;
    case kStatusLuk:
        player->m_Luk = totalValue;
        return true;
    default:
        return false;
    }
}

void InvalidateStatusWindows()
{
    if (g_windowMgr.m_statusWnd) {
        g_windowMgr.m_statusWnd->Invalidate();
    }
    if (g_windowMgr.m_basicInfoWnd) {
        g_windowMgr.m_basicInfoWnd->Invalidate();
    }
}

void UpdateStatusPointCost(u32 statusType, int value)
{
    const int clamped = (std::max)(0, value);
    switch (statusType) {
    case kStatusNeedStr:
        g_session.m_standardStr = clamped;
        break;
    case kStatusNeedAgi:
        g_session.m_standardAgi = clamped;
        break;
    case kStatusNeedVit:
        g_session.m_standardVit = clamped;
        break;
    case kStatusNeedInt:
        g_session.m_standardInt = clamped;
        break;
    case kStatusNeedDex:
        g_session.m_standardDex = clamped;
        break;
    case kStatusNeedLuk:
        g_session.m_standardLuk = clamped;
        break;
    default:
        break;
    }
}

void UpdateStatusSummaryFromPacket214(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 42) {
        return;
    }

    const std::array<int, 6> baseStats = {
        static_cast<int>(packet.data[2]),
        static_cast<int>(packet.data[4]),
        static_cast<int>(packet.data[6]),
        static_cast<int>(packet.data[8]),
        static_cast<int>(packet.data[10]),
        static_cast<int>(packet.data[12]),
    };
    const std::array<int, 6> statCosts = {
        static_cast<int>(packet.data[3]),
        static_cast<int>(packet.data[5]),
        static_cast<int>(packet.data[7]),
        static_cast<int>(packet.data[9]),
        static_cast<int>(packet.data[11]),
        static_cast<int>(packet.data[13]),
    };

    ApplyStatusBaseAndCostSummary(mode, -1, baseStats, statCosts);
    ApplyCombatStatusSummary(mode,
        static_cast<int>(ReadLE16(packet.data + 14)),
        static_cast<int>(ReadLE16(packet.data + 16)),
        static_cast<int>(ReadLE16(packet.data + 18)),
        static_cast<int>(ReadLE16(packet.data + 20)),
        static_cast<int>(ReadLE16(packet.data + 22)),
        static_cast<int>(ReadLE16(packet.data + 24)),
        static_cast<int>(ReadLE16(packet.data + 26)),
        static_cast<int>(ReadLE16(packet.data + 28)),
        static_cast<int>(ReadLE16(packet.data + 30)),
        static_cast<int>(ReadLE16(packet.data + 32)),
        static_cast<int>(ReadLE16(packet.data + 34)),
        static_cast<int>(ReadLE16(packet.data + 36)),
        static_cast<int>(ReadLE16(packet.data + 38)),
        static_cast<int>(ReadLE16(packet.data + 40)));

    InvalidateStatusWindows();
}

void UpdateStatusSummaryFromPacket00BD(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 44) {
        return;
    }

    const std::array<int, 6> baseStats = {
        static_cast<int>(packet.data[4]),
        static_cast<int>(packet.data[6]),
        static_cast<int>(packet.data[8]),
        static_cast<int>(packet.data[10]),
        static_cast<int>(packet.data[12]),
        static_cast<int>(packet.data[14]),
    };
    const std::array<int, 6> statCosts = {
        static_cast<int>(packet.data[5]),
        static_cast<int>(packet.data[7]),
        static_cast<int>(packet.data[9]),
        static_cast<int>(packet.data[11]),
        static_cast<int>(packet.data[13]),
        static_cast<int>(packet.data[15]),
    };

    ApplyStatusBaseAndCostSummary(mode, static_cast<int>(ReadLE16(packet.data + 2)), baseStats, statCosts);
    ApplyCombatStatusSummary(mode,
        static_cast<int>(ReadLE16(packet.data + 16)),
        static_cast<int>(ReadLE16(packet.data + 18)),
        static_cast<int>(ReadLE16(packet.data + 20)),
        static_cast<int>(ReadLE16(packet.data + 22)),
        static_cast<int>(ReadLE16(packet.data + 24)),
        static_cast<int>(ReadLE16(packet.data + 26)),
        static_cast<int>(ReadLE16(packet.data + 28)),
        static_cast<int>(ReadLE16(packet.data + 30)),
        static_cast<int>(ReadLE16(packet.data + 32)),
        static_cast<int>(ReadLE16(packet.data + 34)),
        static_cast<int>(ReadLE16(packet.data + 36)),
        static_cast<int>(ReadLE16(packet.data + 38)),
        ConvertRawAspdToDisplay(static_cast<int>(ReadLE16(packet.data + 40))),
        static_cast<int>(ReadLE16(packet.data + 42)));

    InvalidateStatusWindows();
}

void HandleSelfStatusParam(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 8) {
        return;
    }

    const u32 statusType = static_cast<u32>(packet.data[2])
        | (static_cast<u32>(packet.data[3]) << 8);
    const u32 value = static_cast<u32>(packet.data[4])
        | (static_cast<u32>(packet.data[5]) << 8)
        | (static_cast<u32>(packet.data[6]) << 16)
        | (static_cast<u32>(packet.data[7]) << 24);

    u32 previousValue = 0;
    bool hadPreviousValue = false;
    if (statusType == kStatusBaseLevel || statusType == kStatusJobLevel) {
        if (const CHARACTER_INFO* info = g_session.GetSelectedCharacterInfo()) {
            previousValue = (statusType == kStatusBaseLevel)
                ? static_cast<u32>((std::max)(0, static_cast<int>(info->level)))
                : static_cast<u32>((std::max)(0, info->joblevel));
            hadPreviousValue = previousValue > 0;
        }
    }

    if (ApplySelfStatusUpdate(mode, statusType, value)) {
        CPlayer* player = mode.m_world ? mode.m_world->m_player : nullptr;
        DbgLog("[GameMode] self status type=%u value=%u hp=%u/%u sp=%u/%u\n",
            statusType,
            value,
            static_cast<unsigned int>(player ? player->m_Hp : 0),
            static_cast<unsigned int>(player ? player->m_MaxHp : 0),
            static_cast<unsigned int>(player ? player->m_Sp : 0),
            static_cast<unsigned int>(player ? player->m_MaxSp : 0));
        InvalidateStatusWindows();

        if (hadPreviousValue && value > previousValue) {
            if (statusType == kStatusBaseLevel) {
                g_lastSelfLevelUpStatusTick = GetTickCount();
                g_lastSelfLevelUpStatusType = statusType;
                PlayBaseLevelUpPresentation(mode);
                if (mode.m_world && mode.m_world->m_player) {
                    const u32 effectId = ResolveLocalBaseLevelUpEffectId(mode);
                    DbgLog("[GameMode] local base level-up old=%u new=%u effect=%u\n",
                        static_cast<unsigned int>(previousValue),
                        static_cast<unsigned int>(value),
                        static_cast<unsigned int>(effectId));
                    if (!ShouldSuppressDuplicateLevelUpEffect(effectId)) {
                        LaunchLevelUpEffect(mode.m_world->m_player, effectId);
                        RecordLocalLevelUpEffect(effectId);
                    } else {
                        DbgLog("[GameMode] local base level-up VFX skipped (duplicate of recent notify effect=%u)\n",
                            static_cast<unsigned int>(effectId));
                    }
                }
            } else if (statusType == kStatusJobLevel) {
                g_lastSelfLevelUpStatusTick = GetTickCount();
                g_lastSelfLevelUpStatusType = statusType;
                PlayJobLevelUpPresentation(mode);
                if (mode.m_world && mode.m_world->m_player) {
                    const u32 effectId = kRagEffectJobLevelUp;
                    DbgLog("[GameMode] local job level-up old=%u new=%u effect=%u\n",
                        static_cast<unsigned int>(previousValue),
                        static_cast<unsigned int>(value),
                        static_cast<unsigned int>(effectId));
                    if (!ShouldSuppressDuplicateLevelUpEffect(effectId)) {
                        LaunchLevelUpEffect(mode.m_world->m_player, effectId);
                        RecordLocalLevelUpEffect(effectId);
                    } else {
                        DbgLog("[GameMode] local job level-up VFX skipped (duplicate of recent notify effect=%u)\n",
                            static_cast<unsigned int>(effectId));
                    }
                }
            }
        }
    }
}

void HandleSelfStatInfo(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 14) {
        return;
    }

    const u32 statusType = ReadLE32(packet.data + 2);
    const u32 baseValue = ReadLE32(packet.data + 6);
    const u32 plusValue = ReadLE32(packet.data + 10);
    if (ApplySelfStatUpdate(mode, statusType, baseValue, plusValue)) {
        CPlayer* player = mode.m_world ? mode.m_world->m_player : nullptr;
        DbgLog("[GameMode] self stat type=%u base=%u plus=%u str=%u agi=%u vit=%u int=%u dex=%u luk=%u\n",
            statusType,
            baseValue,
            plusValue,
            static_cast<unsigned int>(player ? player->m_Str : 0),
            static_cast<unsigned int>(player ? player->m_Agi : 0),
            static_cast<unsigned int>(player ? player->m_Vit : 0),
            static_cast<unsigned int>(player ? player->m_Int : 0),
            static_cast<unsigned int>(player ? player->m_Dex : 0),
            static_cast<unsigned int>(player ? player->m_Luk : 0));
        InvalidateStatusWindows();
    }
}

void HandleStatusSummary(CGameMode& mode, const PacketView& packet)
{
    UpdateStatusSummaryFromPacket214(mode, packet);
}

void HandleInitialStatusSummary(CGameMode& mode, const PacketView& packet)
{
    UpdateStatusSummaryFromPacket00BD(mode, packet);
}

void HandleStatusChangeAck(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 statusType = ReadLE16(packet.data + 2);
    const bool ok = packet.data[4] != 0;
    const u32 value = static_cast<u32>(packet.data[5]);
    if (!ok) {
        return;
    }

    if (ApplyCombatStatusParamToSession(statusType, static_cast<int>(value), true)) {
        InvalidateStatusWindows();
        return;
    }

    CHARACTER_INFO* info = g_session.GetMutableSelectedCharacterInfo();
    if (info) {
        switch (statusType) {
        case kStatusStr:
            info->Str = static_cast<u8>(value);
            break;
        case kStatusAgi:
            info->Agi = static_cast<u8>(value);
            break;
        case kStatusVit:
            info->Vit = static_cast<u8>(value);
            break;
        case kStatusInt:
            info->Int = static_cast<u8>(value);
            break;
        case kStatusDex:
            info->Dex = static_cast<u8>(value);
            break;
        case kStatusLuk:
            info->Luk = static_cast<u8>(value);
            break;
        default:
            break;
        }
    }

    SyncLocalPlayerPrimaryStatsFromSession(mode);
    InvalidateStatusWindows();
}

void HandleStatusPointCostUpdate(CGameMode& mode, const PacketView& packet)
{
    (void)mode;
    if (!packet.data || packet.packetLength < 5) {
        return;
    }

    const u32 statusType = ReadLE16(packet.data + 2);
    const int value = static_cast<int>(packet.data[4]);
    UpdateStatusPointCost(statusType, value);
    InvalidateStatusWindows();
}

void HandleNotifyTime(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 serverTick = static_cast<u32>(packet.data[2])
        | (static_cast<u32>(packet.data[3]) << 8)
        | (static_cast<u32>(packet.data[4]) << 16)
        | (static_cast<u32>(packet.data[5]) << 24);
    if (mode.m_numNotifyTime != 0) {
        g_session.UpdateServerTime(serverTick);
    } else {
        g_session.SetServerTime(serverTick);
    }
    mode.m_receiveSyneRequestTime = static_cast<int>(timeGetTime());
    ++mode.m_numNotifyTime;
    DbgLog("[GameMode] notify time tick=%u count=%u\n",
        static_cast<unsigned int>(serverTick),
        static_cast<unsigned int>(mode.m_numNotifyTime));
}

u16 ReadLE16(const u8* p)
{
    return static_cast<u16>(p[0] | (static_cast<u16>(p[1]) << 8));
}

u32 ReadLE32(const u8* p)
{
    return static_cast<u32>(p[0]) |
           (static_cast<u32>(p[1]) << 8) |
           (static_cast<u32>(p[2]) << 16) |
           (static_cast<u32>(p[3]) << 24);
}

bool EndsWithMapExtension(const std::string& value, const char* extension)
{
    if (!extension) {
        return false;
    }

    const size_t extensionLen = std::strlen(extension);
    if (value.size() < extensionLen) {
        return false;
    }

    const size_t offset = value.size() - extensionLen;
    for (size_t i = 0; i < extensionLen; ++i) {
        const char lhs = static_cast<char>(std::tolower(static_cast<unsigned char>(value[offset + i])));
        const char rhs = static_cast<char>(std::tolower(static_cast<unsigned char>(extension[i])));
        if (lhs != rhs) {
            return false;
        }
    }

    return true;
}

std::string NormalizeMapName(std::string mapName)
{
    while (!mapName.empty()) {
        if (EndsWithMapExtension(mapName, ".rsw") ||
            EndsWithMapExtension(mapName, ".gat") ||
            EndsWithMapExtension(mapName, ".gnd")) {
            mapName.resize(mapName.size() - 4);
            continue;
        }
        break;
    }

    return mapName;
}

std::string ExtractPacketString(const PacketView& packet, size_t offset)
{
    if (!packet.data || packet.packetLength <= offset) {
        return {};
    }

    const size_t maxLen = static_cast<size_t>(packet.packetLength) - offset;
    size_t len = 0;
    while (len < maxLen && packet.data[offset + len] != 0) {
        ++len;
    }

    return std::string(reinterpret_cast<const char*>(packet.data + offset), len);
}

std::string ExtractFixedPacketString(const PacketView& packet, size_t offset, size_t fieldSize)
{
    if (!packet.data || packet.packetLength <= offset || fieldSize == 0) {
        return std::string();
    }

    const size_t available = static_cast<size_t>(packet.packetLength) - offset;
    const size_t maxLen = (std::min)(fieldSize, available);
    size_t len = 0;
    while (len < maxLen && packet.data[offset + len] != 0) {
        ++len;
    }

    return std::string(reinterpret_cast<const char*>(packet.data + offset), len);
}

struct NpcMenuOption {
    std::string text;
    u8 choice = 0;
};

std::vector<NpcMenuOption> SplitNpcMenuOptions(const std::string& text)
{
    std::vector<NpcMenuOption> options;
    size_t start = 0;
    int choice = 1;
    while (start <= text.size()) {
        const size_t separator = text.find(':', start);
        const size_t end = (separator == std::string::npos) ? text.size() : separator;
        if (end > start && choice <= 0xFE) {
            options.push_back(NpcMenuOption{ text.substr(start, end - start), static_cast<u8>(choice) });
        }
        if (separator == std::string::npos) {
            break;
        }
        start = separator + 1;
        ++choice;
    }
    return options;
}

void CloseNpcShopWindows()
{
    g_windowMgr.CloseNpcShopWindows();
}

void PushShopResultMessage(const char* text, u32 color)
{
    if (!text || *text == '\0') {
        return;
    }
    g_windowMgr.PushChatEvent(text, color, 6);
}

void HandleNpcDialogText(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 8) {
        return;
    }

    const u32 npcId = ReadLE32(packet.data + 4);
    auto* sayWnd = static_cast<UISayDialogWnd*>(g_windowMgr.MakeWindow(UIWindowMgr::WID_SAYDIALOGWND));
    if (!sayWnd) {
        return;
    }
    sayWnd->AppendText(npcId, ExtractPacketString(packet, 8));
}

void HandleNpcDialogNext(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 npcId = ReadLE32(packet.data + 2);
    if (g_windowMgr.m_npcMenuWnd) {
        g_windowMgr.m_npcMenuWnd->HideMenu();
    }
    if (g_windowMgr.m_npcInputWnd) {
        g_windowMgr.m_npcInputWnd->HideInput();
    }

    auto* sayWnd = static_cast<UISayDialogWnd*>(g_windowMgr.MakeWindow(UIWindowMgr::WID_SAYDIALOGWND));
    if (sayWnd) {
        sayWnd->ShowNext(npcId);
    }
}

void HandleNpcDialogClose(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 npcId = ReadLE32(packet.data + 2);
    if (g_windowMgr.m_npcMenuWnd) {
        g_windowMgr.m_npcMenuWnd->HideMenu();
    }
    if (g_windowMgr.m_npcInputWnd) {
        g_windowMgr.m_npcInputWnd->HideInput();
    }

    if (g_windowMgr.m_sayDialogWnd && g_windowMgr.m_sayDialogWnd->m_show != 0) {
        g_windowMgr.m_sayDialogWnd->ShowClose(npcId);
        return;
    }

    g_windowMgr.CloseNpcDialogWindows();
}

void HandleNpcDialogMenu(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 8) {
        return;
    }

    const u32 npcId = ReadLE32(packet.data + 4);
    const std::string menuText = ExtractPacketString(packet, 8);
    const std::vector<NpcMenuOption> parsedOptions = SplitNpcMenuOptions(menuText);
    std::vector<std::string> options;
    std::vector<u8> optionChoices;
    options.reserve(parsedOptions.size());
    optionChoices.reserve(parsedOptions.size());
    for (const NpcMenuOption& option : parsedOptions) {
        options.push_back(option.text);
        optionChoices.push_back(option.choice);
    }
    if (g_windowMgr.m_sayDialogWnd) {
        g_windowMgr.m_sayDialogWnd->ClearAction();
    }
    if (g_windowMgr.m_npcInputWnd) {
        g_windowMgr.m_npcInputWnd->HideInput();
    }

    DbgLog("[GameMode] npc menu recv npc=%u raw='%s' visible=%u\n",
        static_cast<unsigned int>(npcId),
        menuText.c_str(),
        static_cast<unsigned int>(options.size()));

    auto* menuWnd = static_cast<UINpcMenuWnd*>(g_windowMgr.MakeWindow(UIWindowMgr::WID_NPCMENUWND));
    if (menuWnd) {
        menuWnd->SetMenu(npcId, options, optionChoices);
    }
}

void HandleNpcDialogNumberInput(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 npcId = ReadLE32(packet.data + 2);
    if (g_windowMgr.m_sayDialogWnd) {
        g_windowMgr.m_sayDialogWnd->ClearAction();
    }
    if (g_windowMgr.m_npcMenuWnd) {
        g_windowMgr.m_npcMenuWnd->HideMenu();
    }

    auto* inputWnd = static_cast<UINpcInputWnd*>(g_windowMgr.MakeWindow(UIWindowMgr::WID_NPCINPUTWND));
    if (inputWnd) {
        inputWnd->OpenNumber(npcId);
    }
}

void HandleNpcDialogStringInput(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 npcId = ReadLE32(packet.data + 2);
    if (g_windowMgr.m_sayDialogWnd) {
        g_windowMgr.m_sayDialogWnd->ClearAction();
    }
    if (g_windowMgr.m_npcMenuWnd) {
        g_windowMgr.m_npcMenuWnd->HideMenu();
    }

    auto* inputWnd = static_cast<UINpcInputWnd*>(g_windowMgr.MakeWindow(UIWindowMgr::WID_NPCINPUTWND));
    if (inputWnd) {
        inputWnd->OpenString(npcId);
    }
}

void HandleNpcShopDealType(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 npcId = ReadLE32(packet.data + 2);
    g_session.SetNpcShopChoice(npcId);
    CloseNpcShopWindows();
    g_windowMgr.MakeWindow(UIWindowMgr::WID_CHOOSESELLBUYWND);
}

void HandleNpcShopBuyList(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    std::vector<NPC_SHOP_ROW> rows;
    const size_t payloadLength = static_cast<size_t>(packet.packetLength - 4);
    rows.reserve(payloadLength / 11);
    for (size_t offset = 4; offset + 11 <= static_cast<size_t>(packet.packetLength); offset += 11) {
        NPC_SHOP_ROW row{};
        row.price = static_cast<int>(ReadLE32(packet.data + offset + 0));
        row.secondaryPrice = static_cast<int>(ReadLE32(packet.data + offset + 4));
        row.itemInfo.m_itemType = packet.data[offset + 8];
        row.itemInfo.SetItemId(ReadLE16(packet.data + offset + 9));
        row.itemInfo.m_isIdentified = 1;
        rows.push_back(std::move(row));
    }

    g_session.SetNpcShopRows(g_session.m_shopNpcId, NpcShopMode::Buy, rows);
    if (g_windowMgr.m_chooseSellBuyWnd) {
        g_windowMgr.DeleteWindow(g_windowMgr.m_chooseSellBuyWnd);
    }
    g_windowMgr.MakeWindow(UIWindowMgr::WID_ITEMSHOPWND);
    g_windowMgr.MakeWindow(UIWindowMgr::WID_ITEMPURCHASEWND);
}

void HandleNpcShopSellList(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    std::vector<NPC_SHOP_ROW> rows;
    const size_t payloadLength = static_cast<size_t>(packet.packetLength - 4);
    rows.reserve(payloadLength / 10);
    for (size_t offset = 4; offset + 10 <= static_cast<size_t>(packet.packetLength); offset += 10) {
        const unsigned int itemIndex = ReadLE16(packet.data + offset + 0);
        const ITEM_INFO* itemInfo = g_session.GetInventoryItemByIndex(itemIndex);
        if (!itemInfo || itemInfo->m_wearLocation != 0) {
            continue;
        }

        NPC_SHOP_ROW row{};
        row.itemInfo = *itemInfo;
        row.sourceItemIndex = itemIndex;
        row.price = static_cast<int>(ReadLE32(packet.data + offset + 2));
        row.secondaryPrice = static_cast<int>(ReadLE32(packet.data + offset + 6));
        row.availableCount = itemInfo->m_num;
        rows.push_back(std::move(row));
    }

    g_session.SetNpcShopRows(g_session.m_shopNpcId, NpcShopMode::Sell, rows);
    if (g_windowMgr.m_chooseSellBuyWnd) {
        g_windowMgr.DeleteWindow(g_windowMgr.m_chooseSellBuyWnd);
    }
    g_windowMgr.MakeWindow(UIWindowMgr::WID_ITEMSHOPWND);
    g_windowMgr.MakeWindow(UIWindowMgr::WID_ITEMSELLWND);
}

void HandleNpcShopBuyResult(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 3) {
        return;
    }

    switch (packet.data[2]) {
    case 0:
        PushShopResultMessage("The deal has successfully completed.", 0x00FFFF00u);
        break;
    case 1:
        PushShopResultMessage("You do not have enough zeny.", 0x000000FFu);
        break;
    case 2:
        PushShopResultMessage("You cannot carry more items because you are overweight.", 0x000000FFu);
        break;
    case 3:
        PushShopResultMessage("You cannot carry any more items.", 0x000000FFu);
        break;
    default:
        break;
    }

    CloseNpcShopWindows();
    g_session.ClearNpcShopState();
}

void HandleNpcShopSellResult(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 3) {
        return;
    }

    if (packet.data[2] == 0) {
        PushShopResultMessage("The deal has successfully completed.", 0x00FFFF00u);
    } else if (packet.data[2] == 1) {
        PushShopResultMessage("The deal has failed.", 0x000000FFu);
    }

    CloseNpcShopWindows();
    g_session.ClearNpcShopState();
}

std::string SanitizeNpcDisplayName(std::string name)
{
    const size_t hashPos = name.find('#');
    if (hashPos != std::string::npos) {
        name.resize(hashPos);
    }
    return name;
}

enum : u8 {
    kChatChannelNormal = 0,
    kChatChannelPlayer = 1,
    kChatChannelWhisper = 2,
    kChatChannelParty = 3,
    kChatChannelBroadcast = 4,
    kChatChannelBattlefield = 5,
    kChatChannelSystem = 6,
    kChatChannelGuild = 7,
};

struct ChatEntry {
    std::string text;
    u32 color;
    u8 channel;
};

struct BroadcastPayload {
    std::string text;
    u32 color;
};

struct MapChangeInfo {
    std::string mapName;
    int x = 0;
    int y = 0;
    u32 ip = 0;
    u16 port = 0;
    bool hasPosition = false;
    bool hasServerMove = false;
};

bool ParseHexColor(const std::string& src, size_t offset, u32& outColor)
{
    if (src.size() < offset + 6) {
        return false;
    }

    char hex[7] = {};
    std::memcpy(hex, src.data() + offset, 6);
    unsigned int parsed = 0;
    if (std::sscanf(hex, "%x", &parsed) != 1) {
        return false;
    }

    outColor = parsed & 0x00FFFFFFu;
    return true;
}

std::string StripInlineColorCodes(const std::string& text)
{
    if (text.empty()) {
        return text;
    }

    std::string cleaned;
    cleaned.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        u32 ignoredColor = 0;
        if (text[i] == '^' && ParseHexColor(text, i + 1, ignoredColor)) {
            i += 6;
            continue;
        }
        cleaned.push_back(text[i]);
    }
    return cleaned;
}

bool ParseMapChangePacket(const PacketView& packet, MapChangeInfo& outInfo)
{
    outInfo = {};

    if (!packet.data || packet.packetLength < 22) {
        return false;
    }

    if (!ro::net::IsActiveMapChangePacket(packet.packetId)) {
        return false;
    }

    constexpr size_t kMapNameBytes = 16;
    const char* rawMapName = reinterpret_cast<const char*>(packet.data + 2);
    size_t mapNameLen = 0;
    while (mapNameLen < kMapNameBytes && rawMapName[mapNameLen] != '\0') {
        ++mapNameLen;
    }
    outInfo.mapName = NormalizeMapName(std::string(rawMapName, mapNameLen));
    outInfo.x = static_cast<int>(ReadLE16(packet.data + 18));
    outInfo.y = static_cast<int>(ReadLE16(packet.data + 20));
    outInfo.hasPosition = true;

    if (ro::net::IsActiveServerMoveMapChangePacket(packet.packetId) && packet.packetLength >= 28) {
        outInfo.ip = ReadLE32(packet.data + 22);
        outInfo.port = ReadLE16(packet.data + 26);
        outInfo.hasServerMove = outInfo.ip != 0 && outInfo.port != 0;
    }

    return !outInfo.mapName.empty();
}

bool SendLoadEndAckPacket()
{
    const u16 opcode = ro::net::GetActiveMapGameplaySendProfile().notifyActorInit;
    u8 packet[2] = {
        static_cast<u8>(opcode & 0xFFu),
        static_cast<u8>((opcode >> 8) & 0xFFu)
    };

    const bool sent = CRagConnection::instance()->SendPacket(
        reinterpret_cast<const char*>(packet),
        static_cast<int>(sizeof(packet)));
    DbgLog("[GameMode] load end ack opcode=0x%04X sent=%d\n",
        opcode,
        sent ? 1 : 0);
    return sent;
}

bool IsSameMapAlreadyLoaded(const CGameMode& mode, const MapChangeInfo& info)
{
    if (info.mapName.empty()
        || mode.m_mapLoadingStage != CGameMode::MapLoading_None
        || !mode.m_world
        || !mode.m_world->m_player
        || !mode.m_world->m_ground
        || !mode.m_view
        || mode.m_rswName[0] == '\0') {
        return false;
    }

    const std::string currentMap = ToLowerAsciiStatus(NormalizeMapName(std::string(mode.m_rswName)));
    const std::string targetMap = ToLowerAsciiStatus(info.mapName);
    return !currentMap.empty() && currentMap == targetMap;
}

void PrepareSameMapWarpReuse(CGameMode& mode)
{
    mode.ReleaseHeldAttack();
    mode.m_companionVitals.clear();
    mode.m_ownedElementalGid = 0;
    CPlayer* const player = mode.m_world ? mode.m_world->m_player : nullptr;
    if (!player) {
        return;
    }

    for (auto it = mode.m_runtimeActors.begin(); it != mode.m_runtimeActors.end(); ) {
        CGameActor* actor = it->second;
        if (!actor || actor == player || it->first == g_session.m_gid || it->first == g_session.m_aid) {
            ++it;
            continue;
        }

        if (mode.m_world) {
            mode.m_world->NotifyActorDeleted(actor);
        }
        actor->UnRegisterPos();
        delete actor;
        it = mode.m_runtimeActors.erase(it);
    }

    mode.m_actorPosList.clear();
    mode.m_aidList.clear();
    mode.m_actorNameList.clear();
    mode.m_actorNameReqTimer.clear();
    mode.m_actorNameListByGID.clear();
    mode.m_actorNameByGIDReqTimer.clear();
    mode.m_partyPosList.clear();
    mode.m_guildPosList.clear();
    mode.m_compassPosList.clear();
    mode.m_pickupReqItemNaidList.clear();
    mode.m_groundItemList.clear();

    if (mode.m_world) {
        for (CItem* item : mode.m_world->m_itemList) {
            delete item;
        }
        mode.m_world->m_itemList.clear();
    }

    player->CancelRepeatedSkillAttackMotion();
    player->m_hallucinationWalkTrail.reset();
    player->CancelRollingCutterCast();
    player->SetRollingCutterStatus(false);
    player->RemoveEffectById(kRagEffectRollingCutterCast);
    player->m_hundredSpearCast = {};
    player->m_sonicBlowCast = {};
    player->m_crossImpactCast = {};
    player->m_targetGid = 0;
    player->m_proceedTargetGid = 0;
    player->m_zoom = 1.0f;
    player->m_shadowOn = 1;
    player->m_shadowZoom = 1.0f;
    player->m_isMoving = 0;
    player->m_isWaitingMoveAck = 0;
    player->m_path.Reset();
    player->m_moveStartTime = 0;
    player->m_moveEndTime = 0;
    player->m_moveSrcX = g_session.m_playerPosX;
    player->m_moveSrcY = g_session.m_playerPosY;
    player->m_moveDestX = g_session.m_playerPosX;
    player->m_moveDestY = g_session.m_playerPosY;
    player->m_lastTlvertX = g_session.m_playerPosX;
    player->m_lastTlvertY = g_session.m_playerPosY;
    player->m_pos.x = TileToWorldCoordX(mode.m_world, g_session.m_playerPosX);
    player->m_pos.z = TileToWorldCoordZ(mode.m_world, g_session.m_playerPosY);
    player->m_pos.y = mode.m_world && mode.m_world->m_attr
        ? mode.m_world->m_attr->GetHeight(player->m_pos.x, player->m_pos.z)
        : 0.0f;
    player->m_moveStartPos = player->m_pos;
    player->m_moveEndPos = player->m_pos;
    player->m_roty = PacketDirToRotationDegrees(g_session.m_playerDir);
    if (CPc* pc = dynamic_cast<CPc*>(player)) {
        pc->InvalidateBillboard();
    }

    mode.m_runtimeActors[g_session.m_gid] = player;
    mode.m_actorPosList[g_session.m_gid] = CellPos{ g_session.m_playerPosX, g_session.m_playerPosY };
    mode.m_aidList[g_session.m_gid] = GetTickCount();
    mode.m_lastPcGid = g_session.m_gid;
    mode.m_lastMonGid = 0;
    mode.m_lastLockOnMonGid = 0;
    mode.m_lastMoveRequestCellX = -1;
    mode.m_lastMoveRequestCellY = -1;
    mode.m_heldMoveTargetCellX = -1;
    mode.m_heldMoveTargetCellY = -1;
    mode.m_hasHeldMoveTarget = 0;
    mode.m_lastMoveRequestTick = 0;
    mode.m_lastAttackRequestTick = 0;
    mode.m_lastPickupRequestTick = 0;
    mode.m_attackChaseTargetGid = 0;
    mode.m_attackChaseTargetCellX = 0;
    mode.m_attackChaseTargetCellY = 0;
    mode.m_attackChaseSourceCellX = 0;
    mode.m_attackChaseSourceCellY = 0;
    mode.m_attackChaseRange = 0;
    mode.m_hasAttackChaseHint = 0;
    mode.m_isLeftButtonHeld = 0;
    mode.m_isAttackChaseCancelled = false;
    mode.m_sentLoadEndAck = 0;
    mode.m_mapLoadingStage = CGameMode::MapLoading_None;
    mode.m_mapLoadingStartTick = 0;
    mode.m_mapLoadingAckTick = 0;
    mode.m_lastActorBootstrapPacketTick = GetTickCount();
}

constexpr u8 kNotifyActDamage = 0;
constexpr u8 kNotifyActEndureDamage = 4;
constexpr u8 kNotifyActMultiHitDamage = 8;
constexpr u8 kNotifyActMultiHitEndure = 9;
constexpr u8 kNotifyActCriticalDamage = 10;
constexpr u8 kNotifyActLuckyDodge = 11;
constexpr u8 kNotifyActMultiHitCriticalDamage = 13;
constexpr u8 kAutospellProcDamageFlag = 0x80;
constexpr int kDefaultAttackMotionTime = 1440;
constexpr int kDefaultSkillMotionTime = 450;
constexpr u32 kRefDoubleAttackTermMs = 200;
constexpr u32 kSkillHitNumberIntervalMs = 160;
constexpr u16 kSkillIdSoulStrike = 13;
constexpr u16 kSkillIdStoneCurse = 16;
constexpr u16 kSkillIdQuagmire = 92;
constexpr u16 kSkillIdDarkStrike = 340;
constexpr u16 kSkillIdArrowRain = 1009;
constexpr u16 kSkillIdVulcanArrow = 394;
constexpr u16 kSkillIdTripleShuriken = 524;
constexpr u16 kSkillIdDeathBlossomDamage = 939;
constexpr u16 kSkillIdDeathBlossomInit = 940;
constexpr int kEffectIdRhythmShootingShot = 50222;
constexpr int kEffectIdSevereRainstormCast = 50224;
constexpr int kEffectIdQuagmire = 95;
constexpr u16 kSkillUnitPoisonousCloud = 224; // UNT_CLOUD_KILL
constexpr int kPoisonousCloudRadiusInCells = 3; // The legacy unit packet carries only the center.
constexpr u32 kSoulStrikeFirstImpactMs = 240;

bool UsesSoulStrikeProjectiles(u16 skillId)
{
    return skillId == kSkillIdSoulStrike || skillId == kSkillIdDarkStrike;
}

bool UsesAutospellProcPresentation(u16 skillId)
{
    switch (skillId) {
    case kSkillIdSoulStrike:
    case kSkillIdDarkStrike:
    case 14: // Cold Bolt
    case 19: // Fire Bolt
    case 20: // Lightning Bolt
    case 839: // Earth Bolt
        return true;
    default:
        return false;
    }
}

struct ScheduledAttackHit {
    int damage = 0;
    u32 delayMs = 0;
    bool offhand = false;
};

bool IsAttackNotifyType(u8 actionType)
{
    switch (actionType) {
    case kNotifyActDamage:
    case kNotifyActEndureDamage:
    case kNotifyActMultiHitDamage:
    case kNotifyActMultiHitEndure:
    case kNotifyActCriticalDamage:
    case kNotifyActMultiHitCriticalDamage:
    case kNotifyActLuckyDodge:
        return true;
    default:
        return false;
    }
}

u32 ResolveCombatNumberColor(int damage, u8 actionType)
{
    if (damage < 0) {
        return 0xFF00FF00u;
    }

    switch (actionType) {
    case kNotifyActCriticalDamage:
        return 0xFFFFFF00u;
    default:
        return 0xFFFFFFFFu;
    }
}

int ResolveCombatNumberKind(int damage, u8 actionType)
{
    if (damage < 0) {
        return kRecoveryNumberKind;
    }

    switch (actionType) {
    case kNotifyActCriticalDamage:
        return 16;
    default:
        return 14;
    }
}

u16 ResolveAttackRepeatHitCount(u8 actionType, u16 div)
{
    if (actionType == kNotifyActMultiHitDamage || actionType == kNotifyActMultiHitEndure
        || actionType == kNotifyActMultiHitCriticalDamage) {
        return static_cast<u16>((std::max)(1, (std::min)(36, static_cast<int>(div))));
    }

    return 1;
}

u32 ResolveAttackImpactDelayMs(const CGameActor& actor)
{
    u32 delayMs = static_cast<u32>((std::max)(0.0f, actor.m_attackMotion * actor.m_motionSpeed * kActDelayUnitMs));
    switch (actor.m_job) {
    case 1016:
    case 1420:
        delayMs += 192;
        break;
    case 1285:
    case 1830:
        delayMs += 912;
        break;
    case 1286:
    case 1287:
    case 1829:
        delayMs += 408;
        break;
    default:
        break;
    }
    return delayMs;
}

bool IsDualWeaponPcJob(int job)
{
    return job == 12 || job == 4013 || job == 4035;
}

int ResolveCombatHitWaveWeaponType(const CGameActor& sourceActor)
{
    int weaponValue = 0;

    if (const CPc* pcActor = dynamic_cast<const CPc*>(&sourceActor)) {
        weaponValue = pcActor->m_weapon & 0xFFFF;
        if (IsDualWeaponPcJob(sourceActor.m_job) && pcActor->m_shield != 0) {
            weaponValue = (pcActor->m_weapon & 0xFFFF) | ((pcActor->m_shield & 0xFFFF) << 16);
        }
    } else if (const CGrannyPc* grannyPcActor = dynamic_cast<const CGrannyPc*>(&sourceActor)) {
        weaponValue = grannyPcActor->m_weapon & 0xFFFF;
        if (IsDualWeaponPcJob(sourceActor.m_job) && grannyPcActor->m_shield != 0) {
            weaponValue = (grannyPcActor->m_weapon & 0xFFFF) | ((grannyPcActor->m_shield & 0xFFFF) << 16);
        }
    }

    const bool isLocalPlayer = sourceActor.m_gid != 0
        && (sourceActor.m_gid == g_session.m_gid || sourceActor.m_gid == g_session.m_aid);
    if (isLocalPlayer) {
        const int localWeaponValue = g_session.GetCurrentPlayerWeaponValue();
        if (localWeaponValue != 0) {
            weaponValue = localWeaponValue;
        }
    }

    if (weaponValue == 0) {
        return -1;
    }

    if (IsDualWeaponPcJob(sourceActor.m_job)) {
        const int primaryWeaponValue = weaponValue & 0xFFFF;
        if (primaryWeaponValue == 0) {
            return -1;
        }

        int primaryWeaponType = g_session.ResolvePackedWeaponType(sourceActor.m_job, primaryWeaponValue);
        if (primaryWeaponType <= 0 || primaryWeaponType >= 31) {
            primaryWeaponType = g_session.ResolvePackedWeaponType(0, primaryWeaponValue);
        }

        return (primaryWeaponType > 0 && primaryWeaponType < 31) ? primaryWeaponType : -1;
    }

    int weaponType = g_session.ResolvePackedWeaponType(sourceActor.m_job, weaponValue);
    if (weaponType <= 0 || weaponType >= 31) {
        weaponType = g_session.ResolvePackedWeaponType(sourceActor.m_job, weaponValue & 0xFFFF);
    }

    return (weaponType > 0 && weaponType < 31) ? weaponType : -1;
}

bool IsRangedProjectileWeaponType(int weaponType)
{
    return weaponType == 11 || weaponType == 13 || weaponType == 14;
}

bool IsRefArrowMonsterJob(int job)
{
    switch (job) {
    case 1016:
    case 1189:
    case 1253:
    case 1258:
    case 1271:
    case 1282:
    case 1285:
    case 1410:
    case 1412:
    case 1420:
    case 1453:
    case 1455:
    case 1473:
    case 1495:
    case 1498:
    case 1500:
    case 1531:
    case 1550:
    case 1555:
    case 1664:
    case 1665:
    case 1666:
    case 1667:
    case 1688:
    case 1865:
        return true;
    default:
        break;
    }

    return job >= 6017 && job <= 6026;
}

bool ShouldSpawnAttackProjectile(const CGameActor& sourceActor)
{
    if (sourceActor.m_isPc != 0) {
        return IsRangedProjectileWeaponType(ResolveCombatHitWaveWeaponType(sourceActor));
    }

    return IsRefArrowMonsterJob(sourceActor.m_job);
}

float ResolveAttackProjectileTravelFrames(const CGameActor& sourceActor)
{
    (void)sourceActor;
    return 8.0f;
}

float ResolveRefProjectileTravelFrames(const vector3d& startPos, const vector3d& targetPos)
{
    const float dx = targetPos.x - startPos.x;
    const float dy = targetPos.y - startPos.y;
    const float dz = targetPos.z - startPos.z;
    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    return (std::max)(1.0f, (std::min)(8.0f, distance * 0.2f));
}

float ResolveAttackProjectileDelayFrames(const CGameActor& sourceActor,
    const vector3d& startPos,
    const vector3d& targetPos)
{
    const float impactFrames = static_cast<float>(ResolveAttackImpactDelayMs(sourceActor)) / 24.0f;
    const float travelFrames = ResolveRefProjectileTravelFrames(startPos, targetPos);
    return (std::max)(0.0f, impactFrames - travelFrames);
}

void SpawnAttackProjectile(CGameMode& mode, CGameActor* sourceActor, CGameActor* targetActor)
{
    if (!mode.m_world || !sourceActor || !targetActor || !ShouldSpawnAttackProjectile(*sourceActor)) {
        return;
    }

    const float travelFrames = ResolveRefProjectileTravelFrames(sourceActor->m_pos, targetActor->m_pos);
    const float delayFrames = ResolveAttackProjectileDelayFrames(*sourceActor, sourceActor->m_pos, targetActor->m_pos);
    const float impactFrames = static_cast<float>(ResolveAttackImpactDelayMs(*sourceActor)) / 24.0f;
    DbgLog("[Projectile] queue attack src=%u dst=%u srcJob=%d dstJob=%d srcPc=%d visual=arrow impact=%.2f travel=%.2f delay=%.2f\n",
        static_cast<unsigned int>(sourceActor->m_gid),
        static_cast<unsigned int>(targetActor->m_gid),
        sourceActor->m_job,
        targetActor->m_job,
        sourceActor->m_isPc,
        impactFrames,
        travelFrames,
        delayFrames);

    mode.m_world->SpawnProjectileEffect(sourceActor->m_pos,
        targetActor->m_pos,
        targetActor->m_gid,
        WorldProjectileVisual::Arrow,
        travelFrames,
        delayFrames);
}

bool UsesArrowSkillProjectiles(u16 skillId, const CombatHitAudio& hit)
{
    if (skillId == 0 || !hit.player || (hit.weaponType != 11 && hit.weaponType != 13)) return false;

    const SkillDamageAudio* skill = FindSkillDamageAudio(skillId);
    if (skill && skill->consumesArrows) return true;
    return hit.weaponType == 11 && hit.longRange
        && (hit.kind == CombatDamageKind::Physical
            || (hit.kind == CombatDamageKind::Magic && skill && skill->element == -1
                && skillId != kSpellFistAttackSkillId));
}

struct SkillProjectile {
    WorldProjectileVisual visual = WorldProjectileVisual::Arrow;
    float travelFrames = 0.0f;
    bool visible = true;
    int directionalEffectId = -1;
};

SkillProjectile ResolveSkillProjectile(const CGameMode& mode, const CGameActor* sourceActor,
    const vector3d& targetPos, u16 skillId, const CombatHitAudio& hit)
{
    if (!mode.m_world || !sourceActor) return {};

    const SkillPresentation* presentation = FindSkillPresentationEntry(skillId);
    if (!presentation && skillId == kSkillIdDeathBlossomDamage) {
        presentation = FindSkillPresentationEntry(kSkillIdDeathBlossomInit);
    }
    const bool visible = !presentation || presentation->showArrowProjectiles;
    if (presentation && (presentation->shurikenProjectile || presentation->directionalProjectileEffectId >= 0)) {
        constexpr float kShurikenFlightMs = 200.0f;
        return {WorldProjectileVisual::Shuriken, kShurikenFlightMs / kWorldProjectileFrameMs, visible,
            presentation->directionalProjectileEffectId};
    }
    return UsesArrowSkillProjectiles(skillId, hit)
        ? SkillProjectile{WorldProjectileVisual::Arrow,
            ResolveRefProjectileTravelFrames(sourceActor->m_pos, targetPos), visible}
        : SkillProjectile{};
}

void SpawnScheduledProjectiles(CGameMode& mode, CGameActor* sourceActor,
    const vector3d& targetPos, u32 targetGid, const SkillProjectile& projectile, u16 hitCount,
    const std::vector<u32>& hitDelays, u16 skillId = 0)
{
    if (!mode.m_world || !sourceActor || projectile.travelFrames == 0.0f || !projectile.visible) return;

    const size_t projectileCount = skillId == kSkillIdTripleShuriken ? 1 : hitCount;
    float nextLaunchFrame = 0.0f;
    for (size_t hit = 0; hit < projectileCount; ++hit) {
        const float arrivalFrames = hit < hitDelays.size()
            ? static_cast<float>(hitDelays[hit]) / kWorldProjectileFrameMs : 0.0f;
        // A miss or immune target can have no damage-number timing.
        const float scheduledLaunchFrame = arrivalFrames >= projectile.travelFrames
            ? arrivalFrames - projectile.travelFrames
            : static_cast<float>(hit * kSkillHitNumberIntervalMs) / kWorldProjectileFrameMs;
        // Keep projectiles distinct when the display groups hits on the same frame.
        const float delayFrames = (std::max)(nextLaunchFrame, scheduledLaunchFrame);
        if (projectile.directionalEffectId >= 0) {
            if (CRagEffect* effect = sourceActor->LaunchEffect(projectile.directionalEffectId)) {
                effect->SendMsg(effect, 14, reinterpret_cast<msgparam_t>(&targetPos), 0, 0);
                const u32 delayMs = static_cast<u32>(std::round(delayFrames * kWorldProjectileFrameMs));
                effect->SetStartDelayMs(delayMs);
                if (hit > 0) effect->SuppressPresentationSound();
            }
        } else {
            mode.m_world->SpawnProjectileEffect(sourceActor->m_pos, targetPos, targetGid,
                projectile.visual, projectile.travelFrames, delayFrames, sourceActor->m_gid);
        }
        nextLaunchFrame = delayFrames + 1.0f;
    }
}

void StartVulcanArrowPresentation(u16 skillId, CGameActor* sourceActor, CGameActor* targetActor,
    const vector3d& targetPos, int attackMotionMs, u16 hitCount, u32 firstImpactDelayMs,
    const std::vector<u32>& hitDelays)
{
    if (skillId != kSkillIdVulcanArrow || !sourceActor) return;

    constexpr size_t shotCount = 9;
    constexpr int impactFrame = 8; // The last visible frame of the STR's main shot layer.
    const u32 hitIntervalMs = hitDelays.size() > 1 && hitDelays[1] >= hitDelays[0]
        ? hitDelays[1] - hitDelays[0] : kSkillHitNumberIntervalMs;
    SkillAttackMotionTiming timing;
    timing.intervalMs = hitIntervalMs;
    timing.startTicks.reserve(shotCount);
    const u32 now = timeGetTime();
    bool launchShots = FindSkillEffectPresentation(kEffectIdRhythmShootingShot) != nullptr;
    u32 impactDelayMs = firstImpactDelayMs;
    for (size_t shot = 0; shot < shotCount; ++shot) {
        if (shot < hitDelays.size()) impactDelayMs = hitDelays[shot];
        u32 startTick = now + impactDelayMs;
        if (launchShots) {
            if (CRagEffect* effect = sourceActor->LaunchEffect(kEffectIdRhythmShootingShot)) {
                effect->SendMsg(effect, 14, reinterpret_cast<msgparam_t>(&targetPos), 0, 0);
                startTick = effect->ScheduleStrImpact(impactFrame, impactDelayMs, hitIntervalMs).value_or(startTick);
            } else {
                launchShots = false;
            }
        }
        timing.startTicks.push_back(startTick);
        impactDelayMs += hitIntervalMs;
    }
    StartSkillSourceAnimation(sourceActor, &targetPos, attackMotionMs, skillId, targetActor, hitCount, 0, timing);
}

HitTimedMeleeCast* FindHitTimedMeleeCast(CGameActor* actor, u16 skillId)
{
    if (!actor) return nullptr;
    switch (skillId) {
    case kSkillIdHundredSpear: return &actor->m_hundredSpearCast;
    case kSkillIdSonicBlow: return &actor->m_sonicBlowCast;
    case kSkillIdCrossImpact: return &actor->m_crossImpactCast;
    default: return nullptr;
    }
}

void StartHitTimedMeleePresentation(u16 skillId, CGameActor* sourceActor, CGameActor* targetActor,
    int attackMotionMs, u16 hitCount, u32 packetTick, const std::vector<u32>& hitDelays)
{
    HitTimedMeleeCast* cast = FindHitTimedMeleeCast(sourceActor, skillId);
    if (!cast || !targetActor || cast->lastMotionTick == packetTick) return;

    const u32 castTarget = cast->targetGid;
    if (castTarget != 0 && castTarget != targetActor->m_gid) return;
    cast->targetGid = 0;
    cast->lastMotionTick = packetTick;

    SkillAttackMotionTiming timing;
    if (hitDelays.size() > 1 && hitDelays[1] > hitDelays[0]) {
        timing.intervalMs = hitDelays[1] - hitDelays[0];
        timing.startTicks.reserve(hitDelays.size());
        const u32 now = timeGetTime();
        for (u32 delay : hitDelays) {
            timing.startTicks.push_back(now + delay);
        }
    }
    StartSkillSourceAnimation(sourceActor, &targetActor->m_pos, attackMotionMs, skillId, targetActor, hitCount, 0, timing);
    if (skillId == kSkillIdSonicBlow) {
        sourceActor->LaunchEffect(kEffectIdSonicBlowCast);
    }
}

u32 ResolveCombatNumberColor(CGameActor* sourceActor, const CGameActor& targetActor, int damage, u8 actionType)
{
    const bool isLocalPlayerTarget = targetActor.m_gid == g_session.m_gid || targetActor.m_gid == g_session.m_aid;
    const bool isLocalPlayerSource = sourceActor && (sourceActor->m_gid == g_session.m_gid || sourceActor->m_gid == g_session.m_aid);
    return (isLocalPlayerTarget && !isLocalPlayerSource)
        ? 0xFFFF4040u
        : ResolveCombatNumberColor(damage, actionType);
}

u32 EmitCombatNumber(CGameActor* sourceActor, CGameActor* targetActor, int damage, u8 actionType,
    u32 delayMs = 0, bool serializeWhiteNumbers = true)
{
    if (!targetActor || damage == 0 || actionType == kNotifyActLuckyDodge) {
        return 0;
    }

    const int numberValue = damage < 0 ? -damage : damage;
    if (numberValue <= 0) {
        return 0;
    }

    const u32 numberColor = ResolveCombatNumberColor(sourceActor, *targetActor, damage, actionType);
    return targetActor->QueueDamageNumber(sourceActor, numberValue, numberColor,
        ResolveCombatNumberKind(damage, actionType), delayMs, serializeWhiteNumbers);
}

void AppendCombatDamageHits(std::vector<int>& hitDamages, int damage, u16 hitCountRaw)
{
    if (damage == 0) {
        return;
    }

    const int hitCount = (std::max)(1, static_cast<int>(hitCountRaw));
    if (hitCount <= 1) {
        hitDamages.push_back(damage);
        return;
    }

    const int absDamage = damage < 0 ? -damage : damage;
    const int sign = damage < 0 ? -1 : 1;
    const int basePerHit = absDamage / hitCount;
    int remainder = absDamage % hitCount;
    for (int hitIndex = 0; hitIndex < hitCount; ++hitIndex) {
        int perHit = basePerHit;
        if (remainder > 0) {
            ++perHit;
            --remainder;
        }
        hitDamages.push_back(perHit * sign);
    }
}

std::vector<int> ResolveAttackHitDamages(int damage, int leftDamage, u16 hitCountRaw)
{
    std::vector<int> hitDamages;
    hitDamages.reserve((std::max)(1, static_cast<int>(hitCountRaw)) + (leftDamage != 0 ? 1 : 0));
    AppendCombatDamageHits(hitDamages, damage, hitCountRaw);
    if (leftDamage != 0) {
        hitDamages.push_back(leftDamage);
    }
    return hitDamages;
}

std::vector<ScheduledAttackHit> ResolveAttackHitSchedule(const CGameActor& sourceActor,
    int damage,
    int leftDamage,
    u16 div,
    u8 actionType)
{
    std::vector<ScheduledAttackHit> scheduledHits;
    const u16 repeatHitCount = ResolveAttackRepeatHitCount(actionType, div);
    const u32 impactDelayMs = ResolveAttackImpactDelayMs(sourceActor);
    const bool hasRefOffhandFollowup = leftDamage != 0
        && (sourceActor.m_job < 1000 || sourceActor.m_job > 4000);

    if (actionType == kNotifyActLuckyDodge) {
        scheduledHits.push_back({ 0, impactDelayMs });
        return scheduledHits;
    }

    if (damage != 0) {
        if (repeatHitCount <= 1) {
            scheduledHits.push_back({ damage, impactDelayMs });
        } else {
            const int perHitDamage = damage / static_cast<int>(repeatHitCount);
            scheduledHits.reserve(static_cast<size_t>(repeatHitCount) + (hasRefOffhandFollowup ? 1u : 0u));
            scheduledHits.push_back({ perHitDamage, impactDelayMs });

            if (hasRefOffhandFollowup) {
                const u32 followupDelayMs = impactDelayMs + kRefDoubleAttackTermMs / 2;
                for (u16 hitIndex = 1; hitIndex < repeatHitCount; ++hitIndex) {
                    scheduledHits.push_back({ perHitDamage, followupDelayMs });
                }
            } else {
                for (u16 hitIndex = 1; hitIndex < repeatHitCount; ++hitIndex) {
                    scheduledHits.push_back({ perHitDamage, impactDelayMs + kRefDoubleAttackTermMs * hitIndex });
                }
            }
        }
    }

    if (hasRefOffhandFollowup) {
        const u32 offhandDelayMs = impactDelayMs + kRefDoubleAttackTermMs / 4 + kRefDoubleAttackTermMs + kRefDoubleAttackTermMs / 2;
        scheduledHits.push_back({ leftDamage, offhandDelayMs, true });
    }

    if (scheduledHits.empty() && actionType != kNotifyActLuckyDodge) {
        scheduledHits.push_back({ 0, impactDelayMs });
    }

    return scheduledHits;
}

int ResolveQueuedCombatMessage(u8 actionType)
{
    if (actionType == kNotifyActLuckyDodge) {
        return 94;
    }
    if (actionType == kNotifyActCriticalDamage || actionType == kNotifyActMultiHitCriticalDamage) {
        return 93;
    }
    return 133;
}

int ResolveEquippedArrowElement()
{
    for (const ITEM_INFO& item : g_session.GetInventoryItems()) {
        if ((item.m_wearLocation & ITEM_INFO::kAmmoWearLocation) == 0) continue;
        const CombatWeaponInfo* arrow = FindCombatWeaponInfo(static_cast<int>(item.GetItemId()));
        return arrow && arrow->weaponType == -1 ? arrow->element : -1;
    }
    return -1;
}

struct ArrowRainCastElement {
    u32 casterGid = 0;
    u32 serverTick = 0;
    int element = -1;
};

ArrowRainCastElement g_localArrowRainCastElement;

int ResolveLocalWeaponImpactElement(const CGameActor& sourceActor, bool offhand, int& weaponType,
    bool longRange, bool requireWeaponMatch = false)
{
    // Other players' legacy appearances omit arrows and forged properties.
    if (!IsLocalActorId(sourceActor.m_gid)) return -1;
    const ITEM_INFO* equippedItem = nullptr;
    for (const ITEM_INFO& item : g_session.GetInventoryItems()) {
        const int handMask = offhand ? 32 : 2;
        if ((item.m_wearLocation & handMask) == 0 || (offhand && (item.m_wearLocation & 2))) continue;
        const CombatWeaponInfo* weapon = FindCombatWeaponInfo(static_cast<int>(item.GetItemId()));
        if (weapon && weapon->weaponType >= 0) {
            equippedItem = &item;
            break;
        }
    }
    if (!equippedItem) return -1;
    const CombatWeaponInfo* weapon = FindCombatWeaponInfo(static_cast<int>(equippedItem->GetItemId()));
    if (requireWeaponMatch && weapon->weaponType != weaponType) return -1;
    weaponType = weapon->weaponType;

    // Bow and ranged instrument hits use the equipped arrow's element.
    if (weaponType == 11 || (weaponType == 13 && longRange)) {
        return ResolveEquippedArrowElement();
    }

    bool poison = false, holy = false;
    for (const ACTIVE_STATUS_ICON& status : g_session.GetActiveStatusIcons()) {
        if (status.hasTimer && status.expireServerTime <= g_session.GetServerTime()) continue;
        if (status.statusType == 6) poison = true; // EFST_ENCHANTPOISON
        if (status.statusType == 17) holy = true; // EFST_ASPERSIO
    }
    if (poison) return 5;
    if (holy) return 6;
    if (weapon->element == 0 && equippedItem->m_slot[0] == 255) {
        return equippedItem->m_slot[1] & 0x0f;
    }
    return weapon->element;
}

bool IsMeleeInstrumentHit(const CombatHitAudio& hit)
{
    return hit.kind == CombatDamageKind::Physical && hit.weaponType == 13 && !hit.longRange;
}

void ApplyLocalRangedMagicArrowElement(CombatHitAudio& hit, const PacketView& packet,
    const CGameActor* sourceActor, u16 skillId)
{
    if (hit.kind != CombatDamageKind::Magic || !hit.player || !hit.longRange
        || CombatImpactWeaponType(hit) != 11 || skillId == kSpellFistAttackSkillId
        || !sourceActor || !IsLocalActorId(sourceActor->m_gid)) {
        return;
    }
    const SkillDamageAudio* skill = FindSkillDamageAudio(skillId);
    if (skill && skill->element == -1) {
        const bool arrowRainCast = skillId == kSkillIdArrowRain && packet.packetLength >= 16
            && ReadLE32(packet.data + 4) == g_localArrowRainCastElement.casterGid
            && ReadLE32(packet.data + 12) == g_localArrowRainCastElement.serverTick;
        const int arrowElement = arrowRainCast ? g_localArrowRainCastElement.element : ResolveEquippedArrowElement();
        if (arrowElement >= 0) hit.element = hit.weaponImpactElement = arrowElement;
    }
}

CombatHitAudio ApplySpellFistAttackElement(CombatHitAudio hit, const CGameActor* sourceActor, u16 skillId)
{
    if (skillId != kSpellFistAttackSkillId) return hit;

    // Prefer the converted property carried by this hit, including after login
    // or when another caster's conversion was outside our view. Cast memory is
    // only a fallback for legacy packets that cannot report that property.
    const int element = hit.element > 0 && hit.element <= 8
        ? hit.element : sourceActor ? sourceActor->m_spellFistAttackElement : -1;
    hit.kind = CombatDamageKind::Magic;
    hit.element = element;
    hit.weaponImpactElement = element;
    return hit;
}

CombatHitAudio ResolveCombatHitAudio(const PacketView& packet, CGameActor* sourceActor,
    u16 skillId = 0, bool offhand = false)
{
    CombatHitAudio hit;
    if (skillId == 0 && sourceActor && sourceActor->m_objectType == 10) {
        // Regular elemental attacks have their own impact WAV regardless of
        // the weapon, range, or element reported by the server.
        hit.waveOverride = CombatElementalAttackWave(sourceActor->m_job);
    }
    if ((packet.packetId == kActorDamageAudioPacket || packet.packetId == kSkillDamageAudioPacket)
        && packet.packetLength >= kDamageAudioPacketSize) {
        const u8 flags = packet.data[33];
        hit.kind = (flags & 2) ? CombatDamageKind::Magic
            : (flags & 1) ? CombatDamageKind::Physical : CombatDamageKind::Unknown;
        hit.player = (flags & 8) != 0;
        hit.longRange = (flags & 4) != 0;
        hit.element = packet.data[offhand ? 36 : 34];
        hit.weaponType = packet.data[offhand ? 37 : 35];
        if (packet.packetId == kSkillDamageAudioPacket && (flags & kMagicSquaredHitAudioCountFlag) != 0) {
            // Magic Squared puts its unbuffed count in the offhand element slot.
            hit.magicSquaredHitAudioCount = packet.data[36];
        }
        if (IsMeleeInstrumentHit(hit) && (flags & kMeleeInstrumentElementFlag) == 0) {
            // Older servers send the equipped arrow's element even for melee instrument hits.
            const SkillDamageAudio* skill = FindSkillDamageAudio(skillId);
            hit.element = skill && skill->element >= 0 ? skill->element : -1;
            if (sourceActor && (skillId == 0 || (skill && skill->element == -1))) {
                int equippedWeaponType = hit.weaponType;
                hit.element = ResolveLocalWeaponImpactElement(*sourceActor, offhand, equippedWeaponType,
                    hit.longRange, /*requireWeaponMatch=*/true);
            }
        }
        hit.weaponImpactElement = hit.element;
        if ((flags & kRangedMagicArrowElementFlag) == 0) {
            ApplyLocalRangedMagicArrowElement(hit, packet, sourceActor, skillId);
        }
        return ApplySpellFistAttackElement(hit, sourceActor, skillId);
    }
    // Legacy packets have no property or damage-kind fields. Skill metadata
    // and the local inventory/statuses can supply the additional neutral layer.
    hit.player = sourceActor && sourceActor->m_isPc != 0;
    hit.weaponType = sourceActor ? ResolveCombatHitWaveWeaponType(*sourceActor) : -1;
    if (hit.player && hit.weaponType < 0) hit.weaponType = 0;
    hit.longRange = sourceActor && ShouldSpawnAttackProjectile(*sourceActor);
    hit.kind = skillId == 0 ? CombatDamageKind::Physical : CombatDamageKind::Unknown;
    hit.element = skillId == 0 ? 0 : -1;
    const SkillDamageAudio* skill = FindSkillDamageAudio(skillId);
    if (skill) {
        hit.kind = skill->kind;
        hit.element = skill->element >= 0 ? skill->element : -1;
        hit.weaponImpactElement = skill->element >= 0 ? skill->element : -1;
        hit.longRange = skill->longRange;
    }
    if (sourceActor && hit.player && hit.kind == CombatDamageKind::Physical) {
        int weaponType = hit.weaponType;
        const int element = ResolveLocalWeaponImpactElement(*sourceActor, offhand, weaponType,
            skillId != 0 && hit.longRange);
        hit.weaponType = weaponType;
        // The server treats basic instrument attacks as melee. Legacy packets
        // lack a range flag, and the projectile heuristic includes instruments.
        if (skillId == 0 && weaponType == 13) hit.longRange = false;
        const bool inheritsWeaponElement = skillId == 0 || (skill && skill->element == -1);
        const bool arrowWeapon = CombatImpactWeaponType(hit) == 11;
        if (IsMeleeInstrumentHit(hit)) {
            if (inheritsWeaponElement) {
                hit.element = element;
                hit.weaponImpactElement = element;
            }
        } else if (inheritsWeaponElement || arrowWeapon) {
            hit.weaponImpactElement = element;
            if (hit.longRange && arrowWeapon && element >= 0) hit.element = element;
        }
        if (IsLocalActorId(sourceActor->m_gid)) {
            DbgLog("[CombatAudio] legacy opcode=0x%04X src=%u skill=%u weapon=%d impactElement=%d offhand=%d\n",
                packet.packetId, sourceActor->m_gid, static_cast<unsigned int>(skillId),
                hit.weaponType, hit.weaponImpactElement, offhand ? 1 : 0);
        }
    }
    ApplyLocalRangedMagicArrowElement(hit, packet, sourceActor, skillId);
    return ApplySpellFistAttackElement(hit, sourceActor, skillId);
}

int ResolveElementalHitEffectId(const CombatHitAudio& hit, const CGameActor* sourceActor, u16 skillId = 0)
{
    if (skillId == kGreatEchoSkillId) return -1;

    const SkillDamageAudio* skill = FindSkillDamageAudio(skillId);
    const bool weaponElementMagic = hit.kind == CombatDamageKind::Magic
        && (skillId == kSpellFistAttackSkillId || (skill && skill->element == -1));
    if (hit.kind != CombatDamageKind::Physical && !weaponElementMagic) {
        return -1;
    }

    int element = hit.weaponImpactElement >= 0 ? hit.weaponImpactElement : hit.element;
    // Some physical bow notifications report the weapon's neutral property.
    // Ranged instrument and magic arrow properties are resolved with the hit.
    const bool bowAttack = hit.kind == CombatDamageKind::Physical && hit.player && hit.weaponType == 11
        && (skillId == 0 || (skill && skill->element == -1));
    if (element <= 0 && bowAttack && sourceActor && IsLocalActorId(sourceActor->m_gid)) {
        const int arrowElement = ResolveEquippedArrowElement();
        if (arrowElement >= 0) element = arrowElement;
    }
    switch (element) {
    case 1: return 50143; // Water.
    case 2: return 50144; // Earth.
    case 3: return 50145; // Fire.
    case 4: return 50146; // Wind.
    case 5: return 50147; // Poison.
    case 6: return 50148; // Holy.
    case 7: return 50149; // Dark.
    case 8: return 50150; // Ghost.
    default: return -1;
    }
}

void EmitElementalHitEffects(CGameActor* sourceActor, CGameActor* targetActor, u16 skillId, int damage, u8 actionType,
    const std::vector<u32>& hitDelays, const CombatHitAudio& hitAudio)
{
    if (!targetActor || damage <= 0 || actionType == kNotifyActLuckyDodge) {
        return;
    }
    const int effectId = ResolveElementalHitEffectId(hitAudio, sourceActor, skillId);
    if (effectId < 0) {
        return;
    }
    for (u32 delayMs : hitDelays) {
        if (CRagEffect* effect = targetActor->LaunchEffect(effectId, vector3d{}, 0.0f)) {
            effect->SetStartDelayMs(delayMs);
        }
    }
}

std::vector<u32> EmitCombatNumbers(CGameActor* sourceActor, CGameActor* targetActor,
    const std::vector<int>& hitDamages, u8 actionType, u32 impactDelayMs = 0, u32 numberDelayMs = 0,
    bool showFinalTotalOnly = false)
{
    std::vector<u32> hitDelays;
    if (!targetActor || actionType == kNotifyActLuckyDodge) {
        return hitDelays;
    }
    hitDelays.reserve(hitDamages.size());
    std::vector<DamageTotalUpdate> totalUpdates;
    const bool showDamageTotal = showFinalTotalOnly || hitDamages.size() > 1;
    if (showDamageTotal) totalUpdates.reserve(showFinalTotalOnly ? 1 : hitDamages.size());
    s64 totalDamage = 0;
    for (size_t hitIndex = 0; hitIndex < hitDamages.size(); ++hitIndex) {
        const int hitDamage = hitDamages[hitIndex];
        const bool isWhite = IsWhiteDamageNumber(ResolveCombatNumberKind(hitDamage, actionType),
            ResolveCombatNumberColor(sourceActor, *targetActor, hitDamage, actionType));
        const u32 intervalMs = isWhite
            ? GetWhiteDamageNumberSettings().delayBetweenNumbersMs
            : kSkillHitNumberIntervalMs;
        // Each damage notification is its own hit sequence. Serializing it
        // behind earlier attacks makes frequent autocasts accumulate latency;
        // these delays also control the spell's projectiles and hit audio.
        const u32 scheduledDelayMs = impactDelayMs + numberDelayMs + static_cast<u32>(hitIndex) * intervalMs;
        const u32 displayDelayMs = showFinalTotalOnly && hitDamage > 0 ? scheduledDelayMs
            : EmitCombatNumber(sourceActor, targetActor, hitDamage, actionType, scheduledDelayMs, false);
        // Audio, projectiles, and elemental effects retain their existing hit timing.
        hitDelays.push_back((std::max)(displayDelayMs, numberDelayMs) - numberDelayMs);
        if (hitDamage > 0 && showDamageTotal) {
            totalDamage += hitDamage;
            const int totalValue = static_cast<int>((std::min)(totalDamage,
                static_cast<s64>((std::numeric_limits<int>::max)())));
            if (showFinalTotalOnly && !totalUpdates.empty()) {
                totalUpdates.front().value = totalValue;
            } else {
                totalUpdates.push_back({ displayDelayMs, totalValue });
            }
        }
    }
    if (!totalUpdates.empty()) {
        targetActor->QueueDamageTotal(sourceActor, std::move(totalUpdates));
    }
    return hitDelays;
}

u16 ResolveDisplayedSkillHitCount(u16 skillId, u16 level, u16 div)
{
    if (div > 1) {
        return div;
    }

    switch (skillId) {
    case 14: // MG_COLDBOLT
    case 19: // MG_FIREBOLT
    case 20: // MG_LIGHTNINGBOLT
        return level > 1 ? level : 1;
    default:
        return div > 0 ? div : 1;
    }
}

std::vector<u32> EmitCombatNumbers(CGameActor* sourceActor, CGameActor* targetActor,
    int damage, u8 actionType, u16 hitCountRaw, u32 impactDelayMs = 0, u32 numberDelayMs = 0,
    bool showFinalTotalOnly = false)
{
    std::vector<int> hitDamages;
    hitDamages.reserve((std::max)(1, static_cast<int>(hitCountRaw)));
    AppendCombatDamageHits(hitDamages, damage, hitCountRaw);
    return EmitCombatNumbers(sourceActor, targetActor, hitDamages, actionType, impactDelayMs, numberDelayMs, showFinalTotalOnly);
}

void SpawnSoulStrikeProjectiles(CGameMode& mode, u16 skillId, CGameActor* sourceActor,
    CGameActor* targetActor, const vector3d& targetPos, u16 hitCountRaw, std::vector<u32> hitDelays)
{
    if (!mode.m_world || !sourceActor || !g_session.m_isEffectOn) return;
    // Immune targets have no damage numbers, but each reported hit still needs a ball.
    if (hitDelays.empty()) {
        hitDelays.resize((std::max)(1, static_cast<int>(hitCountRaw)));
        for (size_t hit = 0; hit < hitDelays.size(); ++hit) {
            hitDelays[hit] = kSoulStrikeFirstImpactMs + static_cast<u32>(hit) * kSkillHitNumberIntervalMs;
        }
    }
    const u32 tint = skillId == kSkillIdDarkStrike ? 0x00B478FFu : 0x00FFFFFFu;
    mode.m_world->SpawnSoulStrikeProjectiles(sourceActor->m_pos, targetPos,
        sourceActor->m_gid, targetActor ? targetActor->m_gid : 0, hitDelays, tint);
}

template <typename LaunchEffect>
void EmitSkillPresentationEffects(const std::vector<int>& effectIds, bool serverNotified,
    u16 hitCountRaw, LaunchEffect launch)
{
    const int hitCount = (std::max)(1, static_cast<int>(hitCountRaw));
    for (int effectId : effectIds) {
        const SkillEffectPresentation* effectPresentation = FindSkillEffectPresentation(effectId);
        const int playbackCount = effectPresentation && effectPresentation->oncePerHit ? hitCount : 1;
        const u32 configuredDelayMs = effectPresentation ? static_cast<u32>(effectPresentation->delayMs) : 0;
        const u64 hitIntervalMs = kSkillHitNumberIntervalMs + static_cast<u64>(configuredDelayMs);
        // Server-notified effects already have their first playback supplied by the server.
        for (int hitIndex = serverNotified ? 1 : 0; hitIndex < playbackCount; ++hitIndex) {
            if (CRagEffect* effect = launch(effectId)) {
                // SetStartDelayMs adds delay_ms for this playback; each earlier hit
                // contributes its own configured delay as well as the normal hit interval.
                const u32 hitOffsetMs = static_cast<u32>((std::min)(static_cast<u64>(hitIndex) * hitIntervalMs,
                    static_cast<u64>((std::numeric_limits<u32>::max)() - configuredDelayMs)));
                effect->SetStartDelayMs(hitOffsetMs);
                // A configured WAV plays once, even when its visual repeats.
                if (hitIndex > 0) effect->SuppressPresentationSound();
            }
        }
    }
}

void EmitSkillImpactEffect(CGameActor* targetActor, u16 skillId, u32 delayMs)
{
    if (!targetActor) {
        return;
    }

    const auto launch = [targetActor, delayMs](int effectId) {
        if (CRagEffect* effect = targetActor->LaunchEffect(effectId, vector3d{}, 0.0f)) effect->SetStartDelayMs(delayMs);
    };
    LuaSkillEffectInfo luaInfo;
    const bool hasLuaTargetEffects = g_buabridge.GetSkillEffectInfoBySkillId(static_cast<int>(skillId), &luaInfo)
        && !luaInfo.targetEffectIds.empty();
    if (skillId == kSkillIdSonicBlow && (!hasLuaTargetEffects
        || std::find(luaInfo.targetEffectIds.begin(), luaInfo.targetEffectIds.end(), kEffectIdSonicBlowImpact)
            == luaInfo.targetEffectIds.end())) {
        launch(kEffectIdSonicBlowImpact);
    }
    if (skillId == kSkillIdVenomSplasher && (!hasLuaTargetEffects
        || std::find(luaInfo.targetEffectIds.begin(), luaInfo.targetEffectIds.end(), kEffectIdElementalBusterPoison)
            == luaInfo.targetEffectIds.end())) {
        launch(kEffectIdElementalBusterPoison);
    }
    if (hasLuaTargetEffects) {
        for (int effectId : luaInfo.targetEffectIds) {
            if (effectId > 0) {
                launch(effectId);
            }
        }
        return;
    }

    switch (skillId) {
    case 17: // MG_FIREBALL
    case 19: // MG_FIREBOLT
        launch(49);
        break;
    case 14: // MG_COLDBOLT
        launch(135);
        break;
    case 20: // MG_LIGHTNINGBOLT
        launch(29);
        break;
    case 42: launch(10); break;
    case 56: launch(148); break;
    case 57: launch(144); break;
    case 58: launch(150); break;
    case 62: launch(149); break;
    case 79: launch(152); break;
    case kSkillIdSonicBlow: launch(143); break;
    case kSkillIdVenomSplasher: launch(129); break;
    case 253: launch(245); break;
    case 2413: // WM_METALICSOUND / custom BA_METALLICSOUND
        targetActor->LaunchEffect(kRagEffectMetallicSoundHit, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kRagEffectMetallicSoundGround, vector3d{}, 0.0f);
        break;
    case 864: // Custom CL_METALLICFURY
        targetActor->LaunchEffect(kRagEffectMetallicFury, vector3d{}, 0.0f);
        break;
    case kSkillIdGrimtooth:
        targetActor->LaunchEffect(static_cast<int>(kEffectIdGrimtoothImpact), vector3d{}, 0.0f);
        break;
    default:
        break;
    }
}

void EmitSkillImpactEffects(CGameActor* targetActor, u16 skillId, u16 hitCountRaw, bool landedHit = false)
{
    if (!targetActor || (!landedHit && (skillId == kGreatEchoSkillId || skillId == kSkillIdDeathBlossomDamage))) {
        return;
    }
    if (const SkillPresentation* presentation = FindSkillPresentationEntry(skillId);
        presentation && (!presentation->name.empty() || !presentation->targetEffects.empty())) {
        if (!presentation->passive) {
            EmitSkillPresentationEffects(presentation->targetEffects, presentation->targetServerNotified,
                hitCountRaw, [targetActor](int effectId) {
                    return targetActor->LaunchEffect(effectId, vector3d{}, 0.0f);
                });
        }
        return;
    }
    const bool isBolt = skillId == 14 || skillId == 19 || skillId == 20;
    const int hitCount = isBolt ? (std::max)(1, (std::min)(64, static_cast<int>(hitCountRaw))) : 1;
    for (int hitIndex = 0; hitIndex < hitCount; ++hitIndex) {
        EmitSkillImpactEffect(targetActor, skillId, static_cast<u32>(hitIndex) * kSkillHitNumberIntervalMs);
    }
}

bool CombatHitCausesFlinch(int attackedMT, int damage, u8 actionType)
{
    return damage > 0 && attackedMT > 0
        && actionType != kNotifyActEndureDamage && actionType != kNotifyActMultiHitEndure
        && actionType != kNotifyActLuckyDodge;
}

void QueueCombatHitReaction(CGameActor* sourceActor, CGameActor* targetActor, int attackedMT, int damage,
    u8 actionType, u32 delayMs)
{
    if (!targetActor) {
        return;
    }

    WBA hitInfo{};
    hitInfo.gid = sourceActor ? sourceActor->m_gid : 0;
    hitInfo.time = timeGetTime() + delayMs;
    hitInfo.message = ResolveQueuedCombatMessage(actionType);
    hitInfo.attackedMotionTime = attackedMT;
    // Preserve hit/miss detection. Keep damageKind zero because skill numbers
    // are emitted separately by the packet handler.
    hitInfo.damage = damage;
    hitInfo.causesFlinch = CombatHitCausesFlinch(attackedMT, damage, actionType);
    // Skill audio is scheduled separately at the damage-number cadence.
    hitInfo.playHitSound = false;

    targetActor->QueueWillBeAttacked(hitInfo);
}

void QueueTimedAttackHit(CGameActor* sourceActor,
    CGameActor* targetActor,
    int attackedMT,
    int damage,
    u8 actionType,
    u32 queueTime,
    const CombatHitAudio& hitAudio,
    bool showDamageNumber = true)
{
    if (!targetActor) {
        return;
    }

    WBA hitInfo{};
    hitInfo.gid = sourceActor ? sourceActor->m_gid : 0;
    hitInfo.time = queueTime;
    hitInfo.message = ResolveQueuedCombatMessage(actionType);
    hitInfo.attackedMotionTime = attackedMT;
    hitInfo.damage = damage < 0 ? -damage : damage;
    hitInfo.showDamageNumber = showDamageNumber;
    if (damage != 0) {
        const u8 numberActionType = actionType == kNotifyActMultiHitCriticalDamage
            ? kNotifyActCriticalDamage : actionType;
        hitInfo.damageColor = ResolveCombatNumberColor(sourceActor, *targetActor, damage, numberActionType);
        hitInfo.damageKind = ResolveCombatNumberKind(damage, numberActionType);
    }
    hitInfo.causesFlinch = CombatHitCausesFlinch(attackedMT, damage, actionType);
    if (actionType != kNotifyActLuckyDodge) {
        hitInfo.hitAudio = hitAudio;
        hitInfo.playHitSound = damage > 0;
        if (damage > 0) hitInfo.elementalHitEffectId = ResolveElementalHitEffectId(hitAudio, sourceActor);
    }
    targetActor->QueueWillBeAttacked(hitInfo);
}

void QueueAttackHitReactions(CGameActor* sourceActor,
    CGameActor* targetActor,
    int attackedMT,
    const std::vector<ScheduledAttackHit>& scheduledHits,
    u8 actionType,
    const PacketView& packet)
{
    const u32 now = timeGetTime();
    for (const ScheduledAttackHit& scheduledHit : scheduledHits) {
        QueueTimedAttackHit(sourceActor,
            targetActor,
            attackedMT,
            scheduledHit.damage,
            actionType,
            now + scheduledHit.delayMs,
            ResolveCombatHitAudio(packet, sourceActor, 0, scheduledHit.offhand));
    }
}

size_t PresentMultiHitAttack(CGameMode& mode, CGameActor* sourceActor, CGameActor* targetActor,
    int attackMT, int attackedMT, int damage, int leftDamage, u16 hitCount, u8 actionType, const PacketView& packet)
{
    const std::vector<int> hitDamages = ResolveAttackHitDamages(damage, leftDamage, hitCount);
    const CombatHitAudio hitAudio = ResolveCombatHitAudio(packet, sourceActor);
    const bool bowVolley = mode.m_world && leftDamage == 0 && hitAudio.player && hitAudio.weaponType == 11;
    const float travelFrames = bowVolley
        ? ResolveRefProjectileTravelFrames(sourceActor->m_pos, targetActor->m_pos) : 0.0f;

    const u32 flightMs = static_cast<u32>(std::ceil(travelFrames * kWorldProjectileFrameMs));
    const u32 firstHitMs = (std::max)(ResolveAttackImpactDelayMs(*sourceActor), flightMs);
    // Fit the sequence into the attack cadence so its total can finish before the next attack.
    const u32 spacingMs = static_cast<u32>(std::clamp(attackMT / static_cast<int>(hitDamages.size()),
        static_cast<int>(kWorldProjectileFrameMs), static_cast<int>(kSkillHitNumberIntervalMs)));
    const u32 now = timeGetTime();
    std::vector<u32> hitDelays;
    std::vector<DamageTotalUpdate> totalUpdates;
    hitDelays.reserve(hitDamages.size());
    totalUpdates.reserve(hitDamages.size());
    s64 damageTotal = 0;
    for (size_t hitIndex = 0; hitIndex < hitDamages.size(); ++hitIndex) {
        const int hitDamage = hitDamages[hitIndex];
        const u32 delayMs = firstHitMs + static_cast<u32>(hitIndex) * spacingMs;
        hitDelays.push_back(delayMs);
        if (hitDamage == 0) continue;

        const CombatHitAudio impactAudio = hitIndex < hitCount
            ? hitAudio : ResolveCombatHitAudio(packet, sourceActor, 0, true);
        QueueTimedAttackHit(sourceActor, targetActor, attackedMT, hitDamage, actionType,
            now + delayMs, impactAudio, /*showDamageNumber=*/hitDamage < 0);
        if (hitDamage > 0) {
            damageTotal += hitDamage;
            const int totalValue = static_cast<int>((std::min)(damageTotal,
                static_cast<s64>((std::numeric_limits<int>::max)())));
            totalUpdates.push_back({delayMs, totalValue});
        }
    }

    targetActor->QueueDamageTotal(sourceActor, std::move(totalUpdates), actionType == kNotifyActMultiHitCriticalDamage);
    if (bowVolley) {
        SpawnScheduledProjectiles(mode, sourceActor, targetActor->m_pos, targetActor->m_gid,
            {WorldProjectileVisual::Arrow, travelFrames}, hitCount, hitDelays);
    } else {
        SpawnAttackProjectile(mode, sourceActor, targetActor);
    }
    return hitDamages.size();
}

void FaceActorTowardTarget(CGameActor* actor, CGameActor* target)
{
    if (!actor || !target) {
        return;
    }

    const float dx = target->m_pos.x - actor->m_pos.x;
    const float dz = target->m_pos.z - actor->m_pos.z;
    if (dx == 0.0f && dz == 0.0f) {
        return;
    }

    actor->m_roty = std::atan2(dx, -dz) * (180.0f / 3.14159265f);
    if (actor->m_roty < 0.0f) {
        actor->m_roty += 360.0f;
    }
    if (actor->m_roty >= 360.0f) {
        actor->m_roty -= 360.0f;
    }
}

void FaceActorTowardPosition(CGameActor* actor, const vector3d& targetPos)
{
    if (!actor) {
        return;
    }

    const float dx = targetPos.x - actor->m_pos.x;
    const float dz = targetPos.z - actor->m_pos.z;
    if (dx == 0.0f && dz == 0.0f) {
        return;
    }

    actor->m_roty = std::atan2(dx, -dz) * (180.0f / 3.14159265f);
    if (actor->m_roty < 0.0f) {
        actor->m_roty += 360.0f;
    }
    if (actor->m_roty >= 360.0f) {
        actor->m_roty -= 360.0f;
    }
}

CGameActor* EnsureRuntimeActor(CGameMode& mode, u32 gid, bool preferPc);
bool IsLikelyPlayerGid(u32 gid);

CGameActor* ResolveCombatActor(CGameMode& mode, u32 actorId, bool preferPc)
{
    if (mode.m_world && mode.m_world->m_player) {
        CPlayer* player = mode.m_world->m_player;
        if (actorId == g_session.m_aid || actorId == g_session.m_gid
            || actorId == player->m_gid || actorId == 0u - player->m_gid) {
            return player;
        }
    }
    return EnsureRuntimeActor(mode, actorId, preferPc);
}

void StartAttackAnimation(CGameActor* actor, CGameActor* target, int attackMT)
{
    if (!actor) {
        return;
    }

    actor->CancelRepeatedSkillAttackMotion();
    actor->m_isSitting = 0;
    actor->m_targetGid = target ? target->m_gid : 0;
    actor->StopWalking();
    FaceActorTowardTarget(actor, target);
    actor->SetModifyFactorOfmotionSpeed(attackMT);
    DbgLog("[ActorTrace2] attack before actor=%p gid=%u state=%d base=%d cur=%d motion=%d isPc=%d isCPc=%d target=%u attackMT=%d roty=%.1f\n",
        static_cast<void*>(actor),
        actor->m_gid,
        actor->m_stateId,
        actor->m_baseAction,
        actor->m_curAction,
        actor->m_curMotion,
        actor->m_isPc,
        dynamic_cast<CPc*>(actor) != nullptr,
        actor->m_targetGid,
        attackMT,
        actor->m_roty);
    actor->SetState(kGameActorAttackStateId);
    DbgLog("[ActorTrace2] attack after SetState actor=%p gid=%u state=%d base=%d cur=%d motion=%d atkMotion=%.1f\n",
        static_cast<void*>(actor),
        actor->m_gid,
        actor->m_stateId,
        actor->m_baseAction,
        actor->m_curAction,
        actor->m_curMotion,
        actor->m_attackMotion);
    actor->ProcessMotion();
    DbgLog("[ActorTrace2] attack after ProcessMotion actor=%p gid=%u state=%d base=%d cur=%d motion=%d finished=%d atkMotion=%.1f\n",
        static_cast<void*>(actor),
        actor->m_gid,
        actor->m_stateId,
        actor->m_baseAction,
        actor->m_curAction,
        actor->m_curMotion,
        actor->m_isMotionFinished,
        actor->m_attackMotion);

    if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
        pcActor->InvalidateBillboard();
    }
}

void StartPickupAnimation(CGameMode& mode, CGameActor* actor, u32 objectAid)
{
    if (!mode.m_world || !actor || objectAid == 0 || !actor->m_isPc) {
        return;
    }

    actor->CancelRepeatedSkillAttackMotion();
    actor->m_isSitting = 0;
    actor->m_targetGid = 0;
    actor->StopWalking();

    for (CItem* item : mode.m_world->m_itemList) {
        if (!item || item->m_aid != objectAid) {
            continue;
        }
        FaceActorTowardPosition(actor, item->m_pos);
        break;
    }

    DbgLog("[ActorTrace2] pickup before actor=%p gid=%u state=%d base=%d cur=%d motion=%d isPc=%d isCPc=%d item=%u roty=%.1f\n",
        static_cast<void*>(actor),
        actor->m_gid,
        actor->m_stateId,
        actor->m_baseAction,
        actor->m_curAction,
        actor->m_curMotion,
        actor->m_isPc,
        dynamic_cast<CPc*>(actor) != nullptr,
        objectAid,
        actor->m_roty);
    actor->SetState(kGameActorPickupStateId);
    DbgLog("[ActorTrace2] pickup after SetState actor=%p gid=%u state=%d base=%d cur=%d motion=%d atkMotion=%.1f\n",
        static_cast<void*>(actor),
        actor->m_gid,
        actor->m_stateId,
        actor->m_baseAction,
        actor->m_curAction,
        actor->m_curMotion,
        actor->m_attackMotion);
    actor->ProcessMotion();
    DbgLog("[ActorTrace2] pickup after ProcessMotion actor=%p gid=%u state=%d base=%d cur=%d motion=%d finished=%d atkMotion=%.1f\n",
        static_cast<void*>(actor),
        actor->m_gid,
        actor->m_stateId,
        actor->m_baseAction,
        actor->m_curAction,
        actor->m_curMotion,
        actor->m_isMotionFinished,
        actor->m_attackMotion);

    if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
        pcActor->InvalidateBillboard();
    }
}

void StartLocalPickupAnimation(CGameMode& mode, u32 objectAid)
{
    StartPickupAnimation(mode,
        mode.m_world ? static_cast<CGameActor*>(mode.m_world->m_player) : nullptr,
        objectAid);
}

int ResolveWorldActionDirFromRotation(float rotationDegrees)
{
    const int roundedDir = static_cast<int>(std::floor((rotationDegrees + 22.5f) / 45.0f));
    return roundedDir & 7;
}

void StartSitStandAnimation(CGameActor* actor, bool sitting)
{
    if (!actor) {
        return;
    }

    actor->CancelRepeatedSkillAttackMotion();
    actor->StopWalking();
    actor->m_targetGid = 0;
    actor->m_attackMotion = -1.0f;
    actor->m_isSitting = sitting ? 1 : 0;
    actor->m_stateId = 0;
    actor->m_stateStartTick = timeGetTime();
    actor->m_isMotionFinished = 0;
    actor->m_isMotionFreezed = 0;
    actor->m_motionType = 0;

    // Posture updates should snap directly to the steady sit/idle pose instead
    // of entering a transient animation state like attack or pickup.
    const int baseAction = (actor->m_isPc && sitting) ? 16 : 0;
    const int resolvedAction = baseAction + ResolveWorldActionDirFromRotation(actor->m_roty);
    actor->m_baseAction = baseAction;
    actor->m_curAction = resolvedAction;
    actor->m_curMotion = 0;
    actor->m_oldBaseAction = baseAction;
    actor->m_oldMotion = 0;

    if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
        const int headMotion = (std::max)(0, (std::min)(pcActor->m_headDir, 2));
        pcActor->m_curMotion = headMotion;
        pcActor->m_oldMotion = headMotion;
        pcActor->InvalidateBillboard();
    }
    actor->m_stateId = 0;
}

std::string ResolveSkillFailMessage(u16 skillId, u16 btype, u16 itemId, u8 cause)
{
    if (skillId == 1 && cause == 0) {
        switch (btype) {
        case 0:
            return "Basic skill failed.";
        case 1:
            return "Cannot use emotions.";
        case 2:
            return "Cannot sit.";
        case 3:
            return "Cannot chat.";
        case 4:
            return "Cannot form a party.";
        case 5:
            return "Cannot shout.";
        case 6:
            return "Cannot PK.";
        case 7:
            return "Cannot align.";
        default:
            break;
        }
    }

    if (cause == 0) {
        return "Action failed.";
    }

    switch (cause) {
    case 1:
        return "Not enough SP.";
    case 2:
        return "Not enough HP.";
    case 3:
        return "Not enough required materials.";
    case 4:
        return "Action is still on cooldown.";
    case 5:
        return "Not enough Zeny.";
    case 7:
        return "Not enough Red Gemstones.";
    case 8:
        return "Not enough Blue Gemstones.";
    case 9:
        return "Too much weight.";
    case 13:
        return "Not enough Holy Water.";
    case 14:
        return "Not enough Ancilla.";
    case 24:
        return "This skill requires a Paint Brush.";
    case 34:
        return "Equip enough kunai to use this skill.";
    case 71: // USESKILL_FAIL_NEED_ITEM
        if (itemId != 0 && btype != 0) {
            return "This skill requires " + std::to_string(btype) + " x "
                + g_ttemmgr.GetDisplayName(itemId, true) + ".";
        }
        return "Not enough required items.";
    case 84:
        return "Not enough bullets equipped.";
    default:
        return "Action failed.";
    }
}

void HandleActionFailure(CGameMode&, const PacketView& packet)
{
    if (packet.data && packet.packetLength >= 4 && ReadLE16(packet.data + 2) == 0) {
        g_windowMgr.PushChatEvent("Equip the proper ammunition first.", kSystemNoticeColor, kChatChannelSystem);
    }
}

void HandleSkillFailAck(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 10) {
        return;
    }

    const u16 skillId = ReadLE16(packet.data + 2);
    if (skillId == kSkillIdSummonElementalSpheres) g_session.CancelElementalSphereSkillRequest();
    if (HitTimedMeleeCast* cast = FindHitTimedMeleeCast(mode.m_world ? mode.m_world->m_player : nullptr, skillId)) {
        cast->targetGid = 0;
    }
    if (CPlayer* player = mode.m_world ? mode.m_world->m_player : nullptr;
        player && skillId != 0 && player->m_localCastCompletionSkillId == skillId) {
        player->m_localCastCompletionSkillId = 0;
        player->CancelCastingEffects();
    }
    if (skillId == kSkillIdRollingCutter && mode.m_world && mode.m_world->m_player) {
        mode.m_world->m_player->CancelRollingCutterCast();
    }
    if (skillId == 2016 && mode.m_world && mode.m_world->m_player) {
        mode.m_world->m_player->m_vigorEffectSuppressUntilTick = 0;
    }
    if (skillId == kSkillIdParry && mode.m_world && mode.m_world->m_player) {
        mode.m_world->m_player->m_parryCastAckUntilTick = 0;
    }
    if (skillId == kSkillIdAutoGuard && mode.m_world && mode.m_world->m_player) {
        mode.m_world->m_player->m_autoGuardCastAckUntilTick = 0;
    }
    const u16 btype = ReadLE16(packet.data + 4);
    const u16 itemId = ReadLE16(packet.data + 6);
    const u8 result = packet.data[8];
    const u8 cause = packet.data[9];
    const std::string message = ResolveSkillFailMessage(skillId, btype, itemId, cause);

    DbgLog("[GameMode] skill fail ack opcode=0x%04X skill=%u num=%u result=%u cause=%u msg='%s'\n",
        packet.packetId,
        static_cast<unsigned int>(skillId),
        static_cast<unsigned int>(btype),
        static_cast<unsigned int>(result),
        static_cast<unsigned int>(cause),
        message.c_str());

    g_windowMgr.PushChatEvent(message.c_str(), kSystemNoticeColor, kChatChannelSystem);
}

bool IsDevotionDamageNotify(const CGameActor* sourceActor, const CGameActor* targetActor,
    int damage, int leftDamage, u8 actionType)
{
    // Sworn Protector redirects both normal attacks and skills through
    // clif_damage(caster, caster, ...). The caster is receiving damage,
    // rather than performing an attack or reacting to a direct hit.
    if (!sourceActor || sourceActor != targetActor || damage <= 0 || leftDamage != 0
        || (actionType != kNotifyActDamage && actionType != kNotifyActEndureDamage)) return false;
    return std::any_of(sourceActor->m_effectList.begin(), sourceActor->m_effectList.end(),
        [sourceActor](const CRagEffect* effect) {
            return effect && effect->IsDevotionLinkFrom(sourceActor->m_gid);
        });
}

void HandleActorActionNotify(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data) {
        return;
    }

    const bool isNotifyAct2 = packet.packetId == kActorDamageAudioPacket
        || ro::net::IsActiveActorActionNotifyExtendedPacket(packet.packetId);
    const size_t minLength = packet.packetId == kActorDamageAudioPacket ? kDamageAudioPacketSize
        : isNotifyAct2 ? 33u : 29u;
    if (packet.packetLength < minLength) {
        return;
    }

    const u32 srcGid = ReadLE32(packet.data + 2);
    const u32 dstGid = ReadLE32(packet.data + 6);
    const u32 serverTick = ReadLE32(packet.data + 10);
    int attackMT = static_cast<int>(ReadLE32(packet.data + 14));
    const int attackedMT = static_cast<int>(ReadLE32(packet.data + 18));
    const int damage = isNotifyAct2
        ? static_cast<int>(ReadLE32(packet.data + 22))
        : static_cast<int>(static_cast<int16_t>(ReadLE16(packet.data + 22)));
    const u16 div = isNotifyAct2
        ? ReadLE16(packet.data + 26)
        : ReadLE16(packet.data + 24);
    const u8 actionType = packet.data[isNotifyAct2 ? 28 : 26];
    const int leftDamage = isNotifyAct2
        ? static_cast<int>(ReadLE32(packet.data + 29))
        : static_cast<int>(static_cast<int16_t>(ReadLE16(packet.data + 27)));

    if (attackMT == 0) {
        attackMT = kDefaultAttackMotionTime;
    }
    mode.m_aidList[srcGid] = GetTickCount();
    if (dstGid != 0) {
        mode.m_aidList[dstGid] = GetTickCount();
    }

    if (!IsAttackNotifyType(actionType) && actionType != 1 && actionType != 2 && actionType != 3) {
        static std::map<u32, bool> s_loggedUnsupportedActNotifyTypes;
        const u32 unsupportedKey = (static_cast<u32>(packet.packetId) << 8) | static_cast<u32>(actionType);
        if (!s_loggedUnsupportedActNotifyTypes[unsupportedKey]) {
            s_loggedUnsupportedActNotifyTypes[unsupportedKey] = true;
            DbgLog("[GameMode] unsupported act notify opcode=0x%04X type=%u src=%u dst=%u rawTick=%u\n",
                packet.packetId,
                static_cast<unsigned int>(actionType),
                srcGid,
                dstGid,
                static_cast<unsigned int>(serverTick));
        }
        return;
    }

    CGameActor* sourceActor = ResolveCombatActor(mode, srcGid, true);
    CGameActor* targetActor = (dstGid != 0 && IsAttackNotifyType(actionType))
        ? ResolveCombatActor(mode, dstGid, true)
        : nullptr;
    if (!sourceActor) {
        return;
    }

    DbgLog("[GameMode] act notify stage=resolved src=%u dst=%u srcPtr=%p dstPtr=%p srcPc=%d dstPc=%d srcLocal=%d srcCPc=%d dstCPc=%d\n",
        srcGid,
        dstGid,
        static_cast<void*>(sourceActor),
        static_cast<void*>(targetActor),
        sourceActor->m_isPc,
        targetActor ? targetActor->m_isPc : 0,
        mode.m_world && sourceActor == static_cast<CGameActor*>(mode.m_world->m_player),
        dynamic_cast<CPc*>(sourceActor) != nullptr,
        dynamic_cast<CPc*>(targetActor) != nullptr);

    if (actionType == 1) {
        StartPickupAnimation(mode, sourceActor, dstGid);
        DbgLog("[GameMode] act notify pickup opcode=0x%04X src=%u item=%u action=%d\n",
            packet.packetId,
            srcGid,
            dstGid,
            sourceActor->m_curAction);
        return;
    }

    if (actionType == 2 || actionType == 3) {
        StartSitStandAnimation(sourceActor, actionType == 2);
        DbgLog("[GameMode] act notify posture opcode=0x%04X src=%u type=%u sitting=%d\n",
            packet.packetId,
            srcGid,
            static_cast<unsigned int>(actionType),
            actionType == 2 ? 1 : 0);
        return;
    }

    if (IsDevotionDamageNotify(sourceActor, targetActor, damage, leftDamage, actionType)) {
        // Keep the current movement, attack, or cast intact. Damage numbers
        // are independent of the attack and hit-reaction animation queues.
        EmitCombatNumber(sourceActor, targetActor, damage, actionType);
        DbgLog("[GameMode] devotion redirected damage opcode=0x%04X caster=%u dmg=%d type=%u\n",
            packet.packetId, sourceActor->m_gid, damage, static_cast<unsigned int>(actionType));
        return;
    }

    if (sourceActor == targetActor && leftDamage == 0) {
        const CombatHitAudio hitAudio = ResolveCombatHitAudio(packet, sourceActor, 0, false);
        QueueTimedAttackHit(sourceActor, targetActor, attackedMT, damage, actionType, timeGetTime(), hitAudio);
        return;
    }

    StartAttackAnimation(sourceActor, targetActor, attackMT);
    const u16 repeatHitCount = ResolveAttackRepeatHitCount(actionType, div);
    // Double Attack and Typhoon Flow report the full hit count on a normal attack notification.
    size_t scheduledHitCount = 0;
    if (targetActor && damage > 0 && repeatHitCount > 1) {
        scheduledHitCount = PresentMultiHitAttack(mode, sourceActor, targetActor, attackMT, attackedMT,
            damage, leftDamage, repeatHitCount, actionType, packet);
    } else {
        SpawnAttackProjectile(mode, sourceActor, targetActor);
        const std::vector<ScheduledAttackHit> scheduledHits = ResolveAttackHitSchedule(*sourceActor, damage, leftDamage, div, actionType);
        QueueAttackHitReactions(sourceActor, targetActor, attackedMT, scheduledHits, actionType, packet);
        scheduledHitCount = scheduledHits.size();
    }
    DbgLog("[GameMode] act notify stage=started src=%u action=%d motionSpeed=%.3f atkMotion=%.1f\n",
        srcGid,
        sourceActor->m_curAction,
        sourceActor->m_motionSpeed,
        sourceActor->m_attackMotion);
    DbgLog("[GameMode] act notify stage=number src=%u dst=%u dmg=%d left=%d hits=%u\n",
        srcGid,
        dstGid,
        damage,
        leftDamage,
        static_cast<unsigned int>(scheduledHitCount));

    DbgLog("[GameMode] act notify opcode=0x%04X src=%u dst=%u type=%u attackMT=%d attackedMT=%d dmg=%d left=%d div=%u action=%d motionSpeed=%.3f atkMotion=%.1f\n",
        packet.packetId,
        srcGid,
        dstGid,
        static_cast<unsigned int>(actionType),
        attackMT,
        attackedMT,
        damage,
        leftDamage,
        static_cast<unsigned int>(div),
        sourceActor->m_curAction,
        sourceActor->m_motionSpeed,
        sourceActor->m_attackMotion);
}

void ApplyMapChangeSessionState(const MapChangeInfo& info)
{
    g_localArrowRainCastElement = {};
    constexpr size_t kMaxMapName = sizeof(g_session.m_curMap) - 1;
    const size_t copyLen = (std::min)(kMaxMapName, info.mapName.size());
    std::memset(g_session.m_curMap, 0, sizeof(g_session.m_curMap));
    if (copyLen > 0) {
        std::memcpy(g_session.m_curMap, info.mapName.data(), copyLen);
        g_session.m_curMap[copyLen] = '\0';
    }

    if (info.hasPosition) {
        g_session.SetPlayerPosDir(info.x, info.y, g_session.m_playerDir);
    }
}

bool ReconnectForServerMove(const MapChangeInfo& info)
{
    if (!info.hasServerMove) {
        return true;
    }

    char serverHost[64] = {};
    std::snprintf(serverHost,
        sizeof(serverHost),
        "%u.%u.%u.%u",
        static_cast<unsigned int>(info.ip & 0xFFu),
        static_cast<unsigned int>((info.ip >> 8) & 0xFFu),
        static_cast<unsigned int>((info.ip >> 16) & 0xFFu),
        static_cast<unsigned int>((info.ip >> 24) & 0xFFu));

    CRagConnection::instance()->Disconnect();
    if (!CRagConnection::instance()->Connect(serverHost, static_cast<int>(info.port))) {
        DbgLog("[GameMode] map change reconnect failed zone=%s:%u map='%s'\n",
            serverHost,
            static_cast<unsigned int>(info.port),
            info.mapName.c_str());
        return false;
    }

    std::array<u8, sizeof(PACKET_CZ_ENTER_PACKETVER22)> enterPacket{};
    int enterPacketLength = 0;
    if (!ro::net::BuildActiveWantToConnectionPacket(
            g_session.m_aid,
            g_session.m_gid,
            g_session.m_authCode,
            timeGetTime(),
            g_session.m_sex,
            enterPacket.data(),
            static_cast<int>(enterPacket.size()),
            &enterPacketLength)) {
        DbgLog("[GameMode] map change reconnect failed to build wanttoconnection packet map='%s'\n",
            info.mapName.c_str());
        return false;
    }

    const u16 enterOpcode = static_cast<u16>(enterPacket[0]) | (static_cast<u16>(enterPacket[1]) << 8);
    const bool sent = CRagConnection::instance()->SendPacket(
        reinterpret_cast<const char*>(enterPacket.data()),
        enterPacketLength);
    DbgLog("[GameMode] map change reconnect zone=%s:%u map='%s' opcode=0x%04X sentEnter=%d\n",
        serverHost,
        static_cast<unsigned int>(info.port),
        info.mapName.c_str(),
        enterOpcode,
        sent ? 1 : 0);
    return sent;
}

BroadcastPayload ParseBroadcastPayload(const PacketView& packet)
{
    BroadcastPayload payload{};
    payload.color = 0x0000FFFF;

    if (!packet.data || packet.packetLength < 5) {
        return payload;
    }

    if (!ro::net::IsActiveBroadcastPacket(packet.packetId)) {
        return payload;
    }

    if (ro::net::IsActiveColoredBroadcastPacket(packet.packetId)) {
        if (packet.packetLength >= 16) {
            payload.color = static_cast<u32>(packet.data[4]) |
                            (static_cast<u32>(packet.data[5]) << 8) |
                            (static_cast<u32>(packet.data[6]) << 16);
            payload.text = ExtractPacketString(packet, 16);
        }
        return payload;
    }

    const std::string raw = ExtractPacketString(packet, 4);
    if (raw.empty()) {
        return payload;
    }

    if (raw.size() >= 34 && raw.compare(0, 4, "micc") == 0) {
        std::string talker = raw.substr(4, 24);
        const size_t talkerNul = talker.find('\0');
        if (talkerNul != std::string::npos) {
            talker.resize(talkerNul);
        }
        ParseHexColor(raw, 28, payload.color);

        if (raw.size() > 34) {
            const std::string body = raw.substr(34);
            if (!talker.empty()) {
                payload.text = talker + " : " + body;
            } else {
                payload.text = body;
            }
        } else {
            payload.text = talker;
        }
        return payload;
    }

    if (raw.size() > 10 && raw.compare(0, 4, "tool") == 0) {
        ParseHexColor(raw, 4, payload.color);
        payload.text = raw.substr(10);
        return payload;
    }
    if (raw.size() > 4 && (raw.compare(0, 4, "blue") == 0 || raw.compare(0, 4, "ssss") == 0)) {
        payload.color = 0x00FFFF00;
        payload.text = raw.substr(4);
        return payload;
    }

    const size_t hashPos = raw.find('#');
    if (hashPos != std::string::npos && hashPos > 0) {
        payload.text = raw.substr(0, hashPos);
        const size_t colonPos = raw.find(':', hashPos);
        if (colonPos != std::string::npos && colonPos < raw.size()) {
            payload.text += raw.substr(colonPos);
        }
        return payload;
    }

    payload.text = raw;
    return payload;
}

float TileToWorldCoordX(const CWorld* world, int tileX)
{
    const int width = world && world->m_attr ? world->m_attr->m_width : (world && world->m_ground ? world->m_ground->m_width : 0);
    const float zoom = world && world->m_attr ? static_cast<float>(world->m_attr->m_zoom) : (world && world->m_ground ? world->m_ground->m_zoom : 5.0f);
    return (static_cast<float>(tileX) - static_cast<float>(width) * 0.5f) * zoom + zoom * 0.5f;
}

float TileToWorldCoordZ(const CWorld* world, int tileY)
{
    const int height = world && world->m_attr ? world->m_attr->m_height : (world && world->m_ground ? world->m_ground->m_height : 0);
    const float zoom = world && world->m_attr ? static_cast<float>(world->m_attr->m_zoom) : (world && world->m_ground ? world->m_ground->m_zoom : 5.0f);
    return (static_cast<float>(tileY) - static_cast<float>(height) * 0.5f) * zoom + zoom * 0.5f;
}

struct UseSkillPacketInfo {
    int beginEffectId = 16;
    int motionType = 7;
    bool useConfiguredMotion = false;
    int targetEffectId = -1;
    std::vector<int> impactEffectIds;
    std::vector<int> sourceEffectIds;
    bool useTargetSlot = false;
    bool launchUseSkill = true;
};

UseSkillPacketInfo ResolveUseSkillPacketInfo(u16 skillId)
{
    UseSkillPacketInfo info;
    if (const SkillPresentation* presentation = FindSkillPresentation(skillId)) {
        info.beginEffectId = presentation->beginEffectId;
        info.useConfiguredMotion = presentation->skillMotionType >= 0;
        info.motionType = info.useConfiguredMotion ? presentation->skillMotionType : presentation->motionType;
        info.launchUseSkill = !presentation->passive && !presentation->sourceServerNotified;
        if (info.launchUseSkill) {
            info.sourceEffectIds = presentation->sourceEffects;
        }
        if (!presentation->passive && !presentation->targetServerNotified) {
            info.impactEffectIds = presentation->targetEffects;
        }
        return info;
    }
    GetSkillActionInfo(static_cast<int>(skillId), info.beginEffectId, info.motionType);

    if (skillId == 24) { // AL_RUWACH
        info.launchUseSkill = false;
    }
    if (skillId == kSkillIdDeepSleepLullaby) {
        info.motionType = kGameActorSingStateId;
        info.beginEffectId = -1;
        info.targetEffectId = kRagEffectPerformanceNotes;
    }

    LuaSkillEffectInfo luaInfo;
    if (g_buabridge.GetSkillEffectInfoBySkillId(static_cast<int>(skillId), &luaInfo)) {
        if (luaInfo.hasBeginEffectId) {
            info.beginEffectId = luaInfo.beginEffectId;
        }
        if (luaInfo.hasBeginMotionType) {
            info.motionType = luaInfo.beginMotionType;
        }
        if (luaInfo.hasTargetEffectId) {
            info.targetEffectId = luaInfo.targetEffectId;
        }
        info.impactEffectIds = luaInfo.targetEffectIds;
        info.sourceEffectIds = luaInfo.effectIds;
        if (luaInfo.hasOnTarget) {
            info.useTargetSlot = luaInfo.onTarget;
        }
        if (luaInfo.hasLaunchUseSkill) {
            info.launchUseSkill = luaInfo.launchUseSkill;
        }
    }

    return info;
}

int ResolveGroundSkillEffectId(u16 skillId, u16 level);

int ResolveSkillVisibleEffectId(u16 skillId, const UseSkillPacketInfo& packetInfo, u16 levelOrAmount)
{
    if (packetInfo.targetEffectId >= 0) {
        return packetInfo.targetEffectId;
    }

    switch (skillId) {
    case 6: return 67;
    case 8: return 11;
    case 15: return 28;
    case 16: return 23;
    case 26: return 34;
    case 30: return 38;
    case 32: return 40;
    case 45: return 153;
    case 54: return 77;
    case 66: return 84;
    case 67: return 88;
    case 68: return 86;
    case 73: return 112;
    case 74: return 76;
    case 76: return 87;
    case 112: return 103;
    case 113: return 128;
    case 114: return 104;
    case kSkillIdPoisonReact: return 126;
    case 155: return 311;
    case 157: return 169;
    case 215: return 269;
    case 216: return 270;
    case 217: return 271;
    case 218: return 272;
    case 361: return 440;
    case 29: // AL_INCAGI
        return 37;
    case 33: // AL_ANGELUS
        return 41;
    case 34: // AL_BLESSING
        return 42;
    case 138: // AS_ENCHANTPOISON
        return 20;
    default: {
        // A cast-start visual is not the effect of a successful skill use.
        return ResolveGroundSkillEffectId(skillId, levelOrAmount);
    }
    }
}

void InvalidateActorBillboard(CGameActor* actor)
{
    if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
        pcActor->InvalidateBillboard();
    }
}

void ClearAttachedSkillEffects(CGameActor* actor, int preserveBeginEffectId)
{
    if (!actor) {
        return;
    }

    actor->CancelCastingEffects();
    if (actor->m_beginSpellEffect && actor->m_beginSpellEffect->GetEffectType() != preserveBeginEffectId) {
        actor->m_beginSpellEffect->Cancel();
        actor->m_beginSpellEffect = nullptr;
    }
    if (actor->m_magicTargetEffect) {
        actor->m_magicTargetEffect->Cancel();
        actor->m_magicTargetEffect = nullptr;
    }
}

bool ShouldReplayGrimtoothSourcePresentation(u32 srcGid)
{
    if (srcGid == 0) {
        return true;
    }

    const u32 now = timeGetTime();
    u32& lastTick = g_lastGrimtoothSourcePresentationTickByGid[srcGid];
    if (lastTick != 0 && now - lastTick <= 120) {
        return false;
    }

    lastTick = now;
    return true;
}

void StartDirectedSkillBeginEffect(CGameActor* actor, int effectId, const vector3d& targetPos)
{
    if (!actor || effectId <= 0) {
        return;
    }

    if (effectId == static_cast<int>(kEffectIdGrimtooth)) {
        DbgLog("[Projectile] queue grimtooth src=%u effect=%d visual=effect target=(%.2f,%.2f,%.2f)\n",
            static_cast<unsigned int>(actor->m_gid),
            effectId,
            targetPos.x,
            targetPos.y,
            targetPos.z);
    }

    actor->SendMsg(actor, 85, effectId, 0, 0);
    if (actor->m_beginSpellEffect && actor->m_beginSpellEffect->GetEffectType() == effectId) {
        actor->m_beginSpellEffect->SendMsg(actor->m_beginSpellEffect,
            14,
            reinterpret_cast<msgparam_t>(&targetPos),
            0,
            0);
    }
}

void MaybeStartGrimtoothSourcePresentation(CGameActor* sourceActor, u32 srcGid, const vector3d& targetPos,
    int attackMotionMs)
{
    if (!sourceActor || !ShouldReplayGrimtoothSourcePresentation(srcGid)) {
        return;
    }

    StartSkillSourceAnimation(sourceActor, &targetPos, attackMotionMs, kSkillIdGrimtooth);
    StartDirectedSkillBeginEffect(sourceActor, static_cast<int>(kEffectIdGrimtooth), targetPos);
}

void StartSkillSourceAnimation(CGameActor* actor, const vector3d* targetPos, int attackMotionMs,
    u16 skillId, CGameActor* targetActor, u16 hitCount, u16 skillLevel, const SkillAttackMotionTiming& repeatTiming)
{
    if (!actor) {
        return;
    }

    const SkillPresentation* presentation = FindSkillPresentation(skillId);
    if (presentation && !presentation->sourcePresentation) return;

    if (skillId == kSpellFistAttackSkillId) {
        int weaponMotionMs = attackMotionMs > 0 ? attackMotionMs : kDefaultAttackMotionTime;
        if (IsLocalActorId(actor->m_gid) && g_session.m_aspd > 0 && g_session.m_aspd <= 200) {
            // Spell Fist's hidden damage packet uses a fixed display delay.
            // Animate the weapon with the player's current ASPD instead, so
            // the next hit does not restart a partially played slow swing.
            weaponMotionMs = (std::max)(1, 2000 - g_session.m_aspd * 10);
        }
        StartAttackAnimation(actor, targetActor, weaponMotionMs);
        return;
    }

    const UseSkillPacketInfo packetInfo = skillId != 0 ? ResolveUseSkillPacketInfo(skillId) : UseSkillPacketInfo{};
    if (skillId != 0) {
        g_skillMgr.EnsureLoaded();
        const SkillMetadata* metadata = g_skillMgr.GetSkillMetadata(skillId);
        const PLAYER_SKILL_INFO* learned = g_session.GetSkillItemBySkillId(skillId);
        const std::string name = presentation && !presentation->name.empty()
            ? presentation->name : (metadata && !metadata->displayName.empty()
                ? metadata->displayName : (learned ? learned->skillName : std::string()));
        if (!actor->BeginSkillPresentation(skillId, name, timeGetTime(),
                presentation && presentation->sourceOncePerCast,
                presentation ? presentation->shout : std::string())) {
            return;
        }
    }

    actor->m_localCastCompletionSkillId = 0;

    // Repeated impacts that skip the source presentation also preserve an
    // in-progress cast's effects, movement, facing, and casting bar.
    // Hundred Spear can trigger Spear Cannon without a new cast acknowledgement.
    if (skillId != kSkillIdSpearCannon || !actor->YieldRepeatedSkillAttackMotion(kSkillIdHundredSpear)) {
        actor->CancelRepeatedSkillAttackMotion();
    }
    ClearAttachedSkillEffects(actor,
        skillId == kSkillIdGrimtooth ? static_cast<int>(kEffectIdGrimtooth) : -1);
    actor->m_isSitting = 0;
    actor->m_targetGid = 0;
    // These skills use the legacy effect and sound tables.
    const bool legacyRepeatedMotion = skillId == kSkillIdSonicBlow || skillId == kSkillIdCrossImpact;
    const int repeatCount = legacyRepeatedMotion ? 8 : (presentation ? presentation->attackMotionRepeats : 0);
    const bool repeatAttackMotion = repeatCount > 0 && targetPos;
    if (!repeatAttackMotion) {
        actor->StopWalking();
        if (targetPos) {
            FaceActorTowardPosition(actor, *targetPos);
        }
    }
    actor->SendMsg(actor, 83, 0, 0, 0);
    const int durationMs = attackMotionMs > 0 ? attackMotionMs : kDefaultSkillMotionTime;
    if (repeatAttackMotion) {
        SkillAttackMotionTiming timing = repeatTiming;
        if (timing.intervalMs == 0) timing.intervalMs = kSkillHitNumberIntervalMs;
        actor->StartRepeatedSkillAttackMotion(skillId, targetActor ? targetActor->m_gid : 0, *targetPos,
            repeatCount, legacyRepeatedMotion ? 1 : presentation->attackMotionResumeRange,
            legacyRepeatedMotion || presentation->attackMotionRequiresRange, std::move(timing));
    } else if (actor->m_isPc != 0 && (skillId == kSkillIdAcousticRythm || skillId == kSkillIdBattleDrums
            || skillId == kSkillIdMoonlightSonata || skillId == kSkillIdPaganParty
            || skillId == kSkillIdImpressiveRiff || skillId == kSkillIdMagicStrings
            || skillId == kSkillIdDeepSleepLullaby)) {
        actor->SetState(kGameActorInstrumentPerformanceStateId);
        if (actor->m_stateId == kGameActorInstrumentPerformanceStateId) {
            if (skillId == kSkillIdPaganParty) {
                actor->m_skillMotionPoseDurationMs = kPaganPartyPerformanceDurationMs;
            } else if (skillId == kSkillIdDeepSleepLullaby) {
                actor->m_skillMotionPoseDurationMs = kDeepSleepLullabyPerformanceDurationMs;
            }
        }
        actor->ProcessMotion();
    } else if (packetInfo.useConfiguredMotion) {
        actor->PlaySkillMotion(packetInfo.motionType, durationMs, false);
    } else {
        actor->SetModifyFactorOfmotionSpeed(durationMs);
        int motionType = skillId != 0 ? packetInfo.motionType : kGameActorAttackStateId;
        switch (motionType) {
        case 0:
        case kGameActorAttackStateId:
        case 9:
        case kGameActorSkillStateId:
        case kGameActorDanceStateId:
        case kGameActorSingStateId:
            break;
        default:
            motionType = kGameActorSkillStateId;
            break;
        }
        actor->SetState(motionType);
        if ((motionType == kGameActorSkillStateId || motionType == kGameActorDanceStateId
                || motionType == kGameActorSingStateId) && actor->m_actRes) {
            const int frames = (std::max)(1, actor->m_actRes->GetMotionCount(actor->m_curAction));
            actor->m_motionSpeed = (std::max)(1.0f / kActDelayUnitMs,
                static_cast<float>(durationMs) / (kActDelayUnitMs * frames));
        }
        actor->ProcessMotion();
    }
    InvalidateActorBillboard(actor);

    const SkillPresentation* sourceConfig = presentation ? presentation : FindSkillPresentationEntry(skillId);
    const bool useConfiguredSource = sourceConfig && (presentation || !sourceConfig->sourceEffects.empty());
    CGameActor* effectActor = !useConfiguredSource && packetInfo.useTargetSlot && targetActor ? targetActor : actor;
    const auto launchSourceEffect = [effectActor, targetPos, skillLevel, skillId](int effectId) -> CRagEffect* {
        if (effectId <= 0) {
            return nullptr;
        }
        CRagEffect* effect = effectActor->LaunchEffect(effectId, vector3d{}, 0.0f);
        if (effect) effect->ApplySkillLevelTint(skillLevel);
        if (effect && skillId == kSkillIdEnchantDeadlyPoison
            && (effectId == 20 || effectId == kRagEffectEnchantPoison2)) {
            effect->SuppressPresentationSound();
        }
        if (effect && targetPos) {
            effect->SendMsg(effect, 14, reinterpret_cast<msgparam_t>(targetPos), 0, 0);
        }
        return effect;
    };
    if (useConfiguredSource) {
        if (!sourceConfig->passive && sourceConfig->sourcePresentation) {
            if (sourceConfig->sourceServerNotified && targetPos) {
                // Server effect packets carry only the caster. Supply the skill
                // target to their existing instances without launching a copy.
                for (CRagEffect* effect : effectActor->m_effectList) {
                    const SkillEffectPresentation* effectPresentation = effect
                        ? FindSkillEffectPresentation(effect->GetEffectType()) : nullptr;
                    if (effect && std::find(sourceConfig->sourceEffects.begin(), sourceConfig->sourceEffects.end(),
                            effect->GetEffectType()) != sourceConfig->sourceEffects.end()
                        && effectPresentation && effectPresentation->renderer == SkillEffectPresentation::Renderer::DirectionalStr) {
                        effect->SendMsg(effect, 14, reinterpret_cast<msgparam_t>(targetPos), 0, 0);
                    }
                }
            }
            EmitSkillPresentationEffects(sourceConfig->sourceEffects, sourceConfig->sourceServerNotified,
                hitCount, launchSourceEffect);
        }
    } else if (packetInfo.launchUseSkill) {
        for (int effectId : packetInfo.sourceEffectIds) {
            launchSourceEffect(effectId);
        }
    }

    if (packetInfo.launchUseSkill && skillId == kSkillIdShieldChain && targetPos) {
        g_world.SpawnShieldChainEffect(actor->m_pos, *targetPos,
            actor->m_gid, targetActor ? targetActor->m_gid : 0, true);
    }

    if (packetInfo.launchUseSkill && skillId == kSkillIdShieldSlam && targetPos) {
        g_world.SpawnShieldSlamEffect(targetActor, *targetPos, ResolveAttackImpactDelayMs(*actor));
    }

    if (packetInfo.launchUseSkill && skillId == kSkillIdRapidSmiting && targetPos) {
        g_world.SpawnRapidSmitingEffects(targetActor, *targetPos, hitCount,
            ResolveAttackImpactDelayMs(*actor));
    }

    if (packetInfo.launchUseSkill) {
        if ((skillId == kSkillIdSpearCannon || skillId == kSkillIdShieldBoomerang
                || skillId == kSkillIdMagicTomahawk) && targetPos && (!targetActor || targetActor != actor)) {
            // Delay release to align the projectile's flight with the action's impact.
            const bool isSpear = skillId == kSkillIdSpearCannon;
            float travelMs = isSpear ? 180.0f : 280.0f;
            WorldProjectileVisual visual = isSpear ? WorldProjectileVisual::Spear : WorldProjectileVisual::Shield;
            if (skillId == kSkillIdMagicTomahawk) {
                visual = WorldProjectileVisual::MagicTomahawk;
                travelMs = 600.0f;
            }
            const float travelFrames = travelMs / kWorldProjectileFrameMs;
            const float impactFrames = static_cast<float>(ResolveAttackImpactDelayMs(*actor)) / kWorldProjectileFrameMs;
            g_world.SpawnProjectileEffect(actor->m_pos, *targetPos, targetActor ? targetActor->m_gid : 0,
                visual, travelFrames,
                (std::max)(0.0f, impactFrames - travelFrames), actor->m_gid);
        } else if (skillId == kSkillIdMetallicSound && !presentation) {
            actor->LaunchEffect(kRagEffectMetallicSound, vector3d{}, 0.0f);
        } else if (skillId == 17 && targetActor && targetActor != actor) { // MG_FIREBALL
            if (CRagEffect* effect = actor->LaunchEffect(24, vector3d{}, 0.0f)) {
                effect->SendMsg(effect, 14, reinterpret_cast<msgparam_t>(&targetActor->m_pos), 0, 0);
            }
        }
    }
}

vector3d ResolveSkillCellWorldPosition(const CWorld* world, int cellX, int cellY)
{
    const float worldX = TileToWorldCoordX(world, cellX);
    const float worldZ = TileToWorldCoordZ(world, cellY);
    return vector3d{
        worldX,
        ResolveActorHeight(world, worldX, worldZ),
        worldZ
    };
}

int ResolveGroundSkillEffectId(u16 skillId, u16 level)
{
    if (const SkillPresentation* presentation = FindSkillPresentation(skillId)) {
        return !presentation->passive && !presentation->groundServerNotified && !presentation->groundEffects.empty()
            ? presentation->groundEffects.front() : -1;
    }
    LuaSkillEffectInfo luaInfo;
    if (g_buabridge.GetSkillEffectInfoBySkillId(static_cast<int>(skillId), &luaInfo) && luaInfo.hasGroundEffectId) {
        return luaInfo.groundEffectId;
    }

    switch (skillId) {
    case 21: return 30;
    case 25: return 141;
    case 69: return 91;
    case 70: return 83;
    case 79: return 113;
    case 83: return 92;
    case 85: return 90;
    case 87: return 74;
    case 89: return 89;
    case 91: return 142;
    case 92: return 95;
    case 110: return 102;
    case 111: return 98;
    case 286: return 236;
    case 287: return 237;
    case 288: return 238;
    case 478:
        if (level >= 10) {
            return 499;
        }
        if (level >= 6) {
            return 498;
        }
        return 497;
    case 694: return 91;
    default:
        return -1;
    }
}

void EmitGroundSkillEffects(CGameMode& mode, u16 skillId, u16 level, const vector3d& position,
    u16 hitCount = 1)
{
    if (const SkillPresentation* presentation = FindSkillPresentation(skillId)) {
        if (!presentation->passive) {
            EmitSkillPresentationEffects(presentation->groundEffects, presentation->groundServerNotified,
                hitCount, [&mode, &position](int effectId) {
                    return SpawnWorldSkillEffect(mode, effectId, position);
                });
        }
        return;
    }
    LuaSkillEffectInfo luaInfo;
    if (g_buabridge.GetSkillEffectInfoBySkillId(skillId, &luaInfo) && !luaInfo.groundEffectIds.empty()) {
        for (int effectId : luaInfo.groundEffectIds) {
            if (effectId > 0) {
                SpawnWorldSkillEffect(mode, effectId, position);
            }
        }
        return;
    }
    const int effectId = ResolveGroundSkillEffectId(skillId, level);
    if (effectId > 0) {
        SpawnWorldSkillEffect(mode, effectId, position);
    }
}

static std::string LowercaseAsciiSkillIdName(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        if (ch >= 'A' && ch <= 'Z') {
            return static_cast<char>(ch - 'A' + 'a');
        }
        return static_cast<char>(ch);
    });
    return value;
}

// GRF layout: data\wav\effect\wizard_<stem>.wav (Ref RagEffect Lord/MeteorStorm/StormGust use aEffectWizard* / HunterBl).
static std::string CompactAlnumLower(std::string value)
{
    std::string out;
    out.reserve(value.size());
    for (unsigned char ch : value) {
        if (std::isalnum(ch)) {
            out.push_back(static_cast<char>(std::tolower(ch)));
        }
    }
    return out;
}

static std::string WizardWaveStemFromSkillIdName(std::string idName)
{
    idName = LowercaseAsciiSkillIdName(std::move(idName));
    static constexpr const char* kStripPrefixes[] = {
        "mg_", "wz_", "pr_", "am_", "mo_", "npc_", "tk_", "sl_", "gs_", "cr_", "cg_", "nj_", "lk_", "rms_",
        "st_", "sa_", "pf_", "we_", "bs_", "mc_", "all_", "ba_", "nc_", "sr_", "al_", "ht_", "kn_", "tf_",
    };
    for (const char* pre : kStripPrefixes) {
        const size_t len = std::strlen(pre);
        if (idName.size() > len && idName.compare(0, len, pre) == 0) {
            idName = idName.substr(len);
            break;
        }
    }
    return CompactAlnumLower(idName);
}

static bool TryPlayEffectWaveAtPosition(const vector3d& soundPos, const std::string& relativePath)
{
    if (relativePath.empty()) {
        return false;
    }

    CAudio* audio = CAudio::GetInstance();
    CGameMode* gameMode = g_modeMgr.GetCurrentGameMode();
    if (!audio || !gameMode || !gameMode->m_world || !gameMode->m_world->m_player) {
        return false;
    }

    const vector3d listenerPos = gameMode->m_world->m_player->m_pos;
    const std::array<std::string, 3> candidates = {
        relativePath,
        std::string("wav\\") + relativePath,
        std::string("data\\wav\\") + relativePath,
    };

    for (const std::string& candidate : candidates) {
        if (audio->PlaySound3D(candidate.c_str(), soundPos, listenerPos, 250, 40, 1.0f)) {
            return true;
        }
    }
    return false;
}

static bool TryPlayFirstMatchingEffectWave(const vector3d& pos, std::initializer_list<const char*> paths)
{
    for (const char* path : paths) {
        if (path && TryPlayEffectWaveAtPosition(pos, path)) {
            return true;
        }
    }
    return false;
}

void HandleSoundEffectNotify(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 35
        || packet.packetId != ro::net::GetActiveMapReceiveProfile().soundEffectNotify) {
        return;
    }

    // ZC_SOUND uses a bounded, ANSI filename relative to data\wav.
    const char* nameBegin = reinterpret_cast<const char*>(packet.data + 2);
    const char* nameEnd = std::find(nameBegin, nameBegin + 24, '\0');
    const std::string waveName(nameBegin, nameEnd);
    const u8 action = packet.data[26];
    const u32 actorId = ReadLE32(packet.data + 31);
    if (waveName.empty() || action != 0 || IsServerSkillWaveIgnored(waveName)) {
        DbgLog("[GameMode] sound notify ignored actor=%u action=%u wav='%s'\n",
            actorId, static_cast<unsigned int>(action), waveName.c_str());
        return;
    }

    CGameActor* actor = actorId != 0 ? ResolveCombatActor(mode, actorId, true) : nullptr;
    const bool played = actor && TryPlayEffectWaveAtPosition(actor->m_pos, waveName);
    DbgLog("[GameMode] sound notify actor=%u action=%u wav='%s' resolved=%d played=%d\n",
        actorId, static_cast<unsigned int>(action), waveName.c_str(), actor != nullptr, played);
}

// Schedule skill audio independently of visuals and the effects visibility setting.
class CScheduledSkillSounds : public CGameObject {
public:
    CScheduledSkillSounds(CGameActor* target, const vector3d& position, std::string wavPath,
        std::vector<u32> playDelays)
        : m_target(target), m_position(position), m_wavPath(std::move(wavPath)),
          m_playDelays(std::move(playDelays)), m_startTick(timeGetTime()) {}

    CScheduledSkillSounds(CGameActor* target, const vector3d& position, const CombatHitAudio& hitAudio,
        std::vector<u32> playDelays, std::string skillHitWavPath = {}, u16 skillId = 0,
        const char* singleElementWave = nullptr, bool elementWaveAlreadyScheduled = false)
        : m_target(target), m_position(position), m_wavPath(std::move(skillHitWavPath)),
          m_hitAudio(hitAudio), m_combatHit(true), m_skillId(skillId),
          m_singleElementWave(singleElementWave), m_elementWaveAlreadyScheduled(elementWaveAlreadyScheduled),
          m_playDelays(std::move(playDelays)), m_startTick(timeGetTime()) {}

    u8 OnProcess() override
    {
        if (m_target) m_position = m_target->m_pos;
        const u32 elapsedMs = timeGetTime() - m_startTick;
        while (m_nextPlay < m_playDelays.size() && elapsedMs >= m_playDelays[m_nextPlay]) {
            if (m_combatHit) {
                const u32 randomValue = static_cast<u32>(std::rand());
                const auto hitWaves = CombatHitWaves(m_hitAudio, randomValue, m_skillId);
                const char* suppressedElementWave = (m_nextPlay > 0 || m_elementWaveAlreadyScheduled)
                    ? m_singleElementWave : nullptr;
                for (const char* wave : hitWaves) {
                    if (wave && (!suppressedElementWave || std::strcmp(wave, suppressedElementWave) != 0)) {
                        TryPlayEffectWaveAtPosition(m_position, wave);
                    }
                }
                // Preserve explicitly authored per-hit skill audio alongside
                // the replacement impact, without doubling an identical WAV.
                if (!m_wavPath.empty() && std::none_of(hitWaves.begin(), hitWaves.end(),
                        [this](const char* wave) { return wave && m_wavPath == wave; })) {
                    TryPlayEffectWaveAtPosition(m_position, m_wavPath);
                }
                if (m_skillId == kSpellFistAttackSkillId && !UsesRangedInstrumentSkillImpact(m_skillId, m_hitAudio)) {
                    if (const char* weaponWave = CombatWeaponWave(m_hitAudio.weaponType, randomValue)) {
                        TryPlayEffectWaveAtPosition(m_position, weaponWave);
                    }
                }
            } else {
                TryPlayEffectWaveAtPosition(m_position, m_wavPath);
            }
            ++m_nextPlay;
        }
        return m_nextPlay < m_playDelays.size() ? 1 : 0;
    }

    void OnActorDeleted(const CGameActor* actor) override
    {
        if (actor == m_target) {
            m_position = actor->m_pos;
            m_target = nullptr;
        }
    }

private:
    CGameActor* m_target;
    vector3d m_position;
    std::string m_wavPath;
    CombatHitAudio m_hitAudio;
    bool m_combatHit = false;
    u16 m_skillId = 0;
    const char* m_singleElementWave = nullptr;
    bool m_elementWaveAlreadyScheduled = false;
    std::vector<u32> m_playDelays;
    u32 m_startTick;
    size_t m_nextPlay = 0;
};

static bool PlayConfiguredSkillSound(u16 skillId, SkillSoundPresentation::Trigger trigger,
    const vector3d& position)
{
    const SkillSoundPresentation* sound = FindSkillSoundPresentation(skillId);
    if (!sound || sound->trigger != trigger) {
        return false;
    }
    if (sound->playCount == 1 && sound->delayMs == 0) {
        TryPlayEffectWaveAtPosition(position, sound->wavPath);
    } else if (CGameMode* mode = g_modeMgr.GetCurrentGameMode(); mode && mode->m_world) {
        std::vector<u32> playDelays;
        playDelays.reserve(sound->playCount);
        for (int index = 0; index < sound->playCount; ++index) {
            playDelays.push_back(static_cast<u32>(sound->delayMs)
                + static_cast<u32>(index) * static_cast<u32>(sound->intervalMs));
        }
        mode->m_world->m_gameObjectList.push_back(
            new CScheduledSkillSounds(nullptr, position, sound->wavPath, std::move(playDelays)));
    }
    // A matching definition owns the sound even when muted, out of range, or missing.
    return true;
}

static void PlaySkillDamageSounds(CGameMode& mode, u16 skillId, u16 skillLevel, CGameActor* sourceActor,
    CGameActor* targetActor, const vector3d& position, int damage, u8 actionType,
    std::vector<u32> hitDelays, const CombatHitAudio& hitAudio, bool projectileHits, bool positionDamage = false,
    bool playElementImpactOnce = false)
{
    // Skill audio keeps its existing trigger and timing. Only the generic
    // damage impact below is replaced by the weapon/element recipe.
    const bool secondaryVenomSplasherTarget = skillId == kSkillIdVenomSplasher
        && skillLevel == kVenomSplasherSecondaryTargetLevel;
    const bool playedSkillSound = !secondaryVenomSplasherTarget
        && (PlayConfiguredSkillSound(skillId, SkillSoundPresentation::Trigger::Damage, position)
            || (positionDamage && PlayConfiguredSkillSound(skillId, SkillSoundPresentation::Trigger::Ground, position)));
    if (!mode.m_world || damage <= 0 || actionType == kNotifyActLuckyDodge
        || hitDelays.empty()) return;
    const SkillPresentation* presentation = FindSkillPresentation(skillId);
    if (presentation && (presentation->passive || !presentation->hitSoundEnabled)) return;
    if (hitAudio.magicSquaredHitAudioCount > 0 && hitAudio.magicSquaredHitAudioCount < hitDelays.size()) {
        hitDelays.resize(hitAudio.magicSquaredHitAudioCount);
    }
    if (UsesDedicatedMagicHitAudio(skillId, hitAudio, hitDelays.size())) {
        // Dedicated single-impact spells can supply their own per-hit WAV.
        if (!playedSkillSound && presentation && !presentation->hitWavPath.empty()) {
            mode.m_world->m_gameObjectList.push_back(new CScheduledSkillSounds(
                positionDamage ? nullptr : targetActor, position, presentation->hitWavPath, {hitDelays.front()}));
        }
        return;
    }

    const u32 intervalMs = GetWhiteDamageNumberSettings().delayBetweenNumbersMs;
    const bool whiteNumbers = targetActor && IsWhiteDamageNumber(ResolveCombatNumberKind(damage, actionType),
        ResolveCombatNumberColor(sourceActor, *targetActor, damage, actionType));
    u32 previousDelayMs = 0;
    for (size_t hitIndex = 0; hitIndex < hitDelays.size(); ++hitIndex) {
        u32 delayMs = static_cast<u32>(hitIndex) * intervalMs;
        if (projectileHits) {
            // These hit times also schedule projectile arrivals.
            delayMs = hitDelays[hitIndex];
        } else if (whiteNumbers) {
            // Preserve this spell's hit spacing independently of other attacks.
            delayMs = (std::max)(delayMs, hitDelays[hitIndex]);
            if (hitIndex > 0) delayMs = (std::max)(delayMs, previousDelayMs + intervalMs);
        }
        hitDelays[hitIndex] = delayMs;
        previousDelayMs = delayMs;
    }
    const char* singleElementWave = playElementImpactOnce && hitAudio.kind == CombatDamageKind::Magic
        ? CombatElementWave(hitAudio.element) : nullptr;
    // Fire Bolt already schedules its elemental WAV through its damage sound.
    const SkillSoundPresentation* configuredSound = singleElementWave && playedSkillSound
        ? FindSkillSoundPresentation(skillId) : nullptr;
    const bool elementWaveAlreadyScheduled = configuredSound && configuredSound->wavPath == singleElementWave;
    mode.m_world->m_gameObjectList.push_back(new CScheduledSkillSounds(positionDamage ? nullptr : targetActor,
        position, hitAudio, std::move(hitDelays), presentation ? presentation->hitWavPath : std::string{},
        skillId, singleElementWave, elementWaveAlreadyScheduled));
}

// EzStr world effects do not emit audio from keyframes; timed casts no longer attach begin-spell STR (which
// often carried cast SFX). Play impact SFX when server-driven packets spawn the ground/cell effect.
static void PlayGroundSkillImpactSound(u16 skillId, const vector3d& worldPos)
{
    if (!g_soundMode || !g_isSoundOn) {
        return;
    }

    if (PlayConfiguredSkillSound(skillId, SkillSoundPresentation::Trigger::GroundCast, worldPos)
        || PlayConfiguredSkillSound(skillId, SkillSoundPresentation::Trigger::Ground, worldPos)) {
        return;
    }

    switch (skillId) {
    case 21: // MG_THUNDERSTORM — client ground effect id 30 (thunderstorm.str)
        if (TryPlayFirstMatchingEffectWave(worldPos, {
                "effect\\wizard_thunderstorm.wav",
                "effect\\ef_thunderstorm.wav",
                "effect\\ef_thunder.wav",
            })) {
            return;
        }
        break;
    case 83: // WZ_METEOR — client ground effect id 92 (Meteor*.str); Ref PlayWave aEffectWizardMe
        if (TryPlayFirstMatchingEffectWave(worldPos, {
                "effect\\wizard_meteor.wav",
                "effect\\wizard_meteorstorm.wav",
                "effect\\ef_meteor.wav",
            })) {
            return;
        }
        break;
    case 85: // WZ_VERMILION — client ground effect id 90 (lord.str); Ref Lord() uses aEffectWizardMe_0 + aEffectHunterBl
        if (TryPlayFirstMatchingEffectWave(worldPos, {
                "effect\\wizard_vermilion.wav",
                "effect\\wizard_lord.wav",
                "effect\\wizard_meteor.wav",
                "effect\\hunter_blitz.wav",
                "effect\\ef_vermillion.wav",
                "effect\\ef_lord.wav",
                "effect\\ef_lov.wav",
            })) {
            return;
        }
        break;
    case 89: // WZ_STORMGUST — client ground effect id 89 (storm gust.str); Ref PlayWave aEffectWizardSt
        if (TryPlayFirstMatchingEffectWave(worldPos, {
                "effect\\wizard_stormgust.wav",
                "effect\\ef_stormgust.wav",
            })) {
            return;
        }
        break;
    }

    const SkillMetadata* md = g_skillMgr.GetSkillMetadata(skillId);
    if (!md || md->skillIdName.empty()) {
        return;
    }

    const std::string n = LowercaseAsciiSkillIdName(md->skillIdName);
    const std::string wizardStem = WizardWaveStemFromSkillIdName(md->skillIdName);
    if (!wizardStem.empty() && TryPlayEffectWaveAtPosition(worldPos, std::string("effect\\wizard_") + wizardStem + ".wav")) {
        return;
    }

    const std::string compactUnderscore = CompactAlnumLower(n);
    if (!compactUnderscore.empty()
        && TryPlayEffectWaveAtPosition(worldPos, std::string("effect\\wizard_") + compactUnderscore + ".wav")) {
        return;
    }

    if (TryPlayEffectWaveAtPosition(worldPos, std::string("effect\\ef_") + n + ".wav")) {
        return;
    }

    if (!compactUnderscore.empty()
        && TryPlayEffectWaveAtPosition(worldPos, std::string("effect\\ef_") + compactUnderscore + ".wav")) {
        return;
    }

    static constexpr const char* kStripPrefixes[] = {
        "mg_",
        "wz_",
        "pr_",
        "am_",
        "mo_",
        "we_",
        "bs_",
        "mc_",
        "all_",
        "ba_",
        "nc_",
        "sr_",
    };

    for (const char* pre : kStripPrefixes) {
        const size_t len = std::strlen(pre);
        if (n.size() > len && n.compare(0, len, pre) == 0) {
            const std::string tail = n.substr(len);
            if (TryPlayEffectWaveAtPosition(worldPos, std::string("effect\\wizard_") + CompactAlnumLower(tail) + ".wav")) {
                return;
            }
            if (TryPlayEffectWaveAtPosition(worldPos, std::string("effect\\ef_") + tail + ".wav")) {
                return;
            }
        }
    }
}

CRagEffect* SpawnWorldSkillEffect(CGameMode& mode, int effectId, const vector3d& position)
{
    if (effectId < 0 || !mode.m_world) {
        return nullptr;
    }

    CRagEffect* effect = new CRagEffect();
    if (!effect) {
        return nullptr;
    }

    effect->InitAtWorldPosition(effectId, position);
    mode.m_world->m_gameObjectList.push_back(effect);
    return effect;
}

float ResolveActorHeight(const CWorld* world, float worldX, float worldZ)
{
    if (world && world->m_attr) {
        return world->m_attr->GetHeight(worldX, worldZ);
    }
    return 0.0f;
}

// Companion mode changes use the cast acknowledgement to time their completion.
class CLocalCastCompletion : public CGameObject {
public:
    CLocalCastCompletion(CGameActor* caster, u16 skillId, u16 tintLevel)
        : m_caster(caster), m_skillId(skillId), m_tintLevel(tintLevel),
          m_castEndTick(caster->m_localCastCompletionTick) {}

    u8 OnProcess() override
    {
        if (!m_caster || m_caster->m_localCastCompletionSkillId != m_skillId
            || m_caster->m_localCastCompletionTick != m_castEndTick
            || m_caster->m_stateId == kGameActorDeathStateId) return 0;
        if (static_cast<s32>(timeGetTime() - m_castEndTick) < 0) return 1;
        m_caster->m_localCastCompletionSkillId = 0;
        StartSkillSourceAnimation(m_caster, &m_caster->m_pos, kDefaultSkillMotionTime,
            m_skillId, m_caster, 1, m_tintLevel);
        return 0;
    }

    void OnActorDeleted(const CGameActor* actor) override
    {
        if (actor == m_caster) m_caster = nullptr;
    }

private:
    CGameActor* m_caster;
    u16 m_skillId;
    u16 m_tintLevel;
    u32 m_castEndTick;
};

void HandleSkillCastAck(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 24) {
        return;
    }

    const u32 srcGid = ReadLE32(packet.data + 2);
    const u32 dstGid = ReadLE32(packet.data + 6);
    const int cellX = static_cast<int>(ReadLE16(packet.data + 10));
    const int cellY = static_cast<int>(ReadLE16(packet.data + 12));
    const u16 skillId = ReadLE16(packet.data + 14);
    const u32 property = ReadLE32(packet.data + 16);
    const int castTimeMs = static_cast<int>(ReadLE32(packet.data + 20));

    // The server can acknowledge these casts before checking for a summon.
    if ((skillId == kSkillIdFalconry || skillId == kSkillIdWargTraining || skillId == kSkillIdElementalControl)
        && IsLocalActorId(srcGid) && !HasActiveLocalElemental(mode)) {
        return;
    }

    CGameActor* sourceActor = ResolveCombatActor(mode, srcGid, true);
    CGameActor* targetActor = dstGid != 0 ? ResolveCombatActor(mode, dstGid, true) : nullptr;
    if (!sourceActor) {
        DbgLog("[GameMode] skill cast ack unresolved src=%u dst=%u skill=%u\n",
            srcGid,
            dstGid,
            static_cast<unsigned int>(skillId));
        return;
    }

    const vector3d targetPos = targetActor
        ? targetActor->m_pos
        : ResolveSkillCellWorldPosition(mode.m_world, cellX, cellY);

    sourceActor->CancelRepeatedSkillAttackMotion();
    if (skillId == kSkillIdRollingCutter) sourceActor->BeginRollingCutterCast();
    else sourceActor->CancelRollingCutterCast();
    sourceActor->m_hundredSpearCast.targetGid = 0;
    sourceActor->m_sonicBlowCast.targetGid = 0;
    sourceActor->m_crossImpactCast.targetGid = 0;
    if (HitTimedMeleeCast* cast = FindHitTimedMeleeCast(sourceActor, skillId)) {
        cast->targetGid = targetActor ? targetActor->m_gid : 0;
        cast->lastMotionTick.reset();
    }
    sourceActor->StopWalking();
    const SkillPresentation* presentation = FindSkillPresentation(skillId);
    if (presentation && !presentation->sourcePresentation) return;

    const int castSkillLevel = skillId == kSkillIdSummonElemental
        ? sourceActor->ConsumeElementalSummonRequestLevel() : 0;
    const u16 elementalTintLevel = skillId == kSkillIdElementalControl
        ? ResolveActiveElementalTintLevel(mode, *sourceActor) : 0;
    const bool completeFromCastAck = skillId == kSkillIdWargTraining
        || skillId == kSkillIdFalconry || elementalTintLevel != 0;
    sourceActor->m_localCastCompletionSkillId = 0;

    // A fresh acknowledgement re-arms only this skill, including instant casts.
    sourceActor->ResetSkillPresentationForCast(skillId);
    if (skillId == kSkillIdWindmillPoem) sourceActor->m_windmillPoemSelfEffectPlayed = false;

    // Track Vigor even for instant casts: its effect notifications precede the
    // successful-use response. Bound the suppression if that response never arrives.
    sourceActor->m_vigorEffectSuppressUntilTick = skillId == 2016
        ? timeGetTime() + static_cast<u32>((std::max)(0, castTimeMs)) + 2000u : 0;

    // Parry and Auto Guard blocks use the same successful-use packet as activation,
    // but only a manual cast has this acknowledgement. Track even instant casts.
    sourceActor->m_parryCastAckUntilTick = skillId == kSkillIdParry
        ? timeGetTime() + static_cast<u32>((std::max)(0, castTimeMs)) + 2000u : 0;
    sourceActor->m_autoGuardCastAckUntilTick = skillId == kSkillIdAutoGuard
        ? timeGetTime() + static_cast<u32>((std::max)(0, castTimeMs)) + 2000u : 0;

    // Most instant skills receive their action/effects from the successful-use packet.
    if (castTimeMs <= 0) {
        // Wind Racer reports successful use separately for each buff recipient.
        if (skillId == kSkillIdSummonElemental || skillId == kSkillIdWindRacer) {
            PlayConfiguredSkillSound(skillId, SkillSoundPresentation::Trigger::Casting, sourceActor->m_pos);
        }
        // Stone Curse sends only this acknowledgement and the target's effect,
        // so present the configured caster/target effects and skill-name shout here.
        if (skillId == kSkillIdStoneCurse) {
            StartSkillSourceAnimation(sourceActor, &targetPos, kDefaultSkillMotionTime, skillId, targetActor);
            EmitSkillImpactEffects(targetActor, skillId, 1);
        }
        // The instant cast acknowledgement identifies Death Blossom's selected target.
        if (skillId == kSkillIdDeathBlossomInit && targetActor) {
            const SkillProjectile projectile = ResolveSkillProjectile(mode, sourceActor, targetPos, skillId, {});
            if (projectile.directionalEffectId >= 0) {
                StartSkillSourceAnimation(sourceActor, &targetPos, kDefaultSkillMotionTime, skillId, targetActor);
                SpawnScheduledProjectiles(mode, sourceActor, targetPos, targetActor->m_gid, projectile, 1, {});
                EmitSkillImpactEffects(targetActor, skillId, 1);
            }
        }
        // Reading Spellbook has no successful-use notification after this acknowledgement.
        if (skillId == kSkillIdBookRead) {
            StartSkillSourceAnimation(sourceActor, &sourceActor->m_pos, kDefaultSkillMotionTime,
                skillId, sourceActor);
        }
        if (completeFromCastAck) {
            StartSkillSourceAnimation(sourceActor, &sourceActor->m_pos, kDefaultSkillMotionTime,
                skillId, sourceActor, 1, elementalTintLevel);
        }
        DbgLog("[GameMode] skill cast ack src=%u dst=%u skill=%u property=%u castMs=%d cell=(%d,%d)\n",
            srcGid, dstGid, static_cast<unsigned int>(skillId), static_cast<unsigned int>(property),
            castTimeMs, cellX, cellY);
        return;
    }

    PlayConfiguredSkillSound(skillId, SkillSoundPresentation::Trigger::Casting, sourceActor->m_pos);

    int beginEffectId = 16;
    int motionType = kGameActorCastingStateId;
    if (presentation) {
        beginEffectId = presentation->beginEffectId;
        motionType = presentation->motionType;
    } else {
        GetSkillActionInfo2(static_cast<int>(skillId), beginEffectId, motionType, static_cast<int>(property), sourceActor->m_job);
        if (beginEffectId == 16) beginEffectId = 12;
        LuaSkillEffectInfo luaInfo;
        if (g_buabridge.GetSkillEffectInfoBySkillId(static_cast<int>(skillId), &luaInfo)) {
            if (luaInfo.hasBeginEffectId) {
                beginEffectId = luaInfo.beginEffectId;
            }
            if (luaInfo.hasBeginMotionType) {
                motionType = luaInfo.beginMotionType;
            }
        }
    }

    // Ruwach's real visual is already driven by its state/visible effect path; some servers still emit a cast ack
    // for this instant skill, which otherwise adds a spurious begin-spell ring.
    if (skillId == 24) {
        beginEffectId = -1;
    }

    int motion = motionType;
    if (motion == 0 && castTimeMs > 0) {
        motion = kGameActorCastingStateId;
    } else if ((motion == 5 || motion == 11 || motion == 12 || motion == kGameActorSkillStateId) && castTimeMs > 0) {
        motion = kGameActorCastingStateId;
    }

    const bool useConfiguredCastMotion = presentation && presentation->castMotionType >= 0;
    const bool frozenCast = !useConfiguredCastMotion && (skillId == 57 || skillId == 62);

    sourceActor->m_isSitting = 0;
    FaceActorTowardPosition(sourceActor, targetPos);

    if (frozenCast) {
        ClearAttachedSkillEffects(sourceActor);
        sourceActor->SetModifyFactorOfmotionSpeed(castTimeMs > 0 ? castTimeMs : kDefaultAttackMotionTime);
        sourceActor->SetState(kGameActorAttackStateId);
        sourceActor->m_isMotionFreezed = 1;
        sourceActor->m_freezeEndTick = timeGetTime() + static_cast<u32>((std::max)(0, castTimeMs));
    } else {
        ClearAttachedSkillEffects(sourceActor);
        if (useConfiguredCastMotion) {
            sourceActor->PlaySkillMotion(presentation->castMotionType, castTimeMs, true);
            sourceActor->m_targetGid = dstGid;
        } else if (motion == kGameActorAttackStateId && castTimeMs > 0) {
            StartSkillSourceAnimation(sourceActor, &targetPos, castTimeMs);
        } else {
            sourceActor->m_targetGid = dstGid;
            int motionToApply = motion;
            // Hold the casting pose until the server releases or cancels the skill.
            if (castTimeMs > 0 && motionToApply == kGameActorCastingStateId) {
                motionToApply = kGameActorCastingLoopStateId;
            }
            sourceActor->SetState(motionToApply);
        }
        const bool beginEffectOverlay = presentation && presentation->beginEffectOverlay;
        if (beginEffectId >= 0 && (!presentation || beginEffectOverlay
                || (presentation->castingEffects.empty() && presentation->castingGroundEffects.empty()
                    && presentation->castingTargetEffects.empty()))) {
            sourceActor->SendMsg(sourceActor, 85, beginEffectId, 0, 0);
            if (CRagEffect* beginEffect = sourceActor->m_beginSpellEffect) {
                beginEffect->SetCastDurationMs(castTimeMs);
                if (beginEffectOverlay) beginEffect->SuppressPresentationSound();
            }
        }
        if (castTimeMs > 0) {
            sourceActor->SendMsg(sourceActor, 82, castTimeMs, 0, 0);
        }
    }

    if (presentation) {
        for (int effectId : presentation->castingEffects) {
            if (CRagEffect* effect = sourceActor->LaunchCastingEffect(effectId, castTimeMs)) {
                effect->ApplySkillLevelTint(castSkillLevel);
            }
        }
        const vector3d groundPos = ResolveSkillCellWorldPosition(mode.m_world, cellX, cellY);
        for (int effectId : presentation->castingGroundEffects) {
            if (CRagEffect* effect = sourceActor->LaunchCastingEffect(effectId, castTimeMs)) {
                effect->FixWorldPosition(groundPos);
            }
        }
        if (targetActor) {
            for (int effectId : presentation->castingTargetEffects) {
                if (CRagEffect* effect = sourceActor->LaunchCastingEffect(effectId, castTimeMs)) {
                    effect->FollowCastingTarget(targetActor->m_gid);
                }
            }
        }
    }

    if (dstGid != 0 && targetActor && targetActor != sourceActor) {
        sourceActor->SendMsg(sourceActor, 81, dstGid, 0, 0);
        targetActor->SendMsg(targetActor, 86, 60, castTimeMs >> 4, 0);
    }

    sourceActor->m_castingSkillId = skillId;
    if (completeFromCastAck && mode.m_world) {
        sourceActor->m_localCastCompletionSkillId = skillId;
        sourceActor->m_localCastCompletionTick = sourceActor->m_skillRechargeEndTick;
        mode.m_world->m_gameObjectList.push_back(new CLocalCastCompletion(sourceActor, skillId, elementalTintLevel));
    }
    DbgLog("[GameMode] skill cast ack src=%u dst=%u skill=%u property=%u castMs=%d cell=(%d,%d)\n",
        srcGid,
        dstGid,
        static_cast<unsigned int>(skillId),
        static_cast<unsigned int>(property),
        castTimeMs,
        cellX,
        cellY);
}

void HandleSkillDamageNotify(CGameMode& mode, const PacketView& packet)
{
    const bool hasHitAudio = packet.packetId == kSkillDamageAudioPacket;
    if (!packet.data || (hasHitAudio && packet.packetLength < kDamageAudioPacketSize)
        || (!ro::net::IsActiveSkillDamageNotifyExtendedPacket(packet.packetId) && packet.packetLength < 31)
        || (ro::net::IsActiveSkillDamageNotifyExtendedPacket(packet.packetId) && packet.packetLength < 33)) {
        return;
    }

    const bool isLongDamage = hasHitAudio || ro::net::IsActiveSkillDamageNotifyExtendedPacket(packet.packetId);
    const u16 skillId = ReadLE16(packet.data + 2);
    const u32 srcGid = ReadLE32(packet.data + 4);
    const u32 dstGid = ReadLE32(packet.data + 8);
    const int attackMT = static_cast<int>(ReadLE32(packet.data + 16));
    const int attackedMT = static_cast<int>(ReadLE32(packet.data + 20));
    const int damage = isLongDamage
        ? static_cast<int>(ReadLE32(packet.data + 24))
        : static_cast<int>(static_cast<int16_t>(ReadLE16(packet.data + 24)));
    const u16 level = ReadLE16(packet.data + (isLongDamage ? 28 : 26));
    const u16 div = ReadLE16(packet.data + (isLongDamage ? 30 : 28));
    const u16 displayHitCount = ResolveDisplayedSkillHitCount(skillId, level, div);
    const u8 actionType = packet.data[isLongDamage ? 32 : 30];

    CGameActor* sourceActor = srcGid != 0 ? ResolveCombatActor(mode, srcGid, true) : nullptr;
    CGameActor* targetActor = ResolveCombatActor(mode, dstGid, true);
    if (!targetActor) {
        DbgLog("[GameMode] skill damage unresolved src=%u dst=%u skill=%u opcode=0x%04X\n",
            srcGid,
            dstGid,
            static_cast<unsigned int>(skillId),
            packet.packetId);
        return;
    }

    // Elementals first notify their summoner, which can already start the motion.
    // Apply the real target's facing even when that presentation is deduplicated.
    if (sourceActor && sourceActor->m_objectType == 10) {
        FaceActorTowardPosition(sourceActor, targetActor->m_pos);
        InvalidateActorBillboard(sourceActor);
    }
    const CombatHitAudio hitAudio = ResolveCombatHitAudio(packet, sourceActor, skillId);

    if (skillId == kSkillIdShieldChainAttack) {
        if (sourceActor && mode.m_world && damage != kSkillAnimationOnlyDamage) {
            mode.m_world->SpawnShieldChainEffect(sourceActor->m_pos, targetActor->m_pos,
                sourceActor->m_gid, targetActor->m_gid, false);
        }
    } else if (skillId == kSkillIdGrimtooth) {
        DbgLog("[Projectile] grimtooth damage packet opcode=0x%04X src=%u dst=%u level=%u div=%u damage=%d type=%u\n",
            packet.packetId,
            srcGid,
            dstGid,
            static_cast<unsigned int>(level),
            static_cast<unsigned int>(div),
            damage,
            static_cast<unsigned int>(actionType));
        MaybeStartGrimtoothSourcePresentation(sourceActor, srcGid, targetActor->m_pos, attackMT);
    } else if (skillId != kSkillIdSevereRainstorm && skillId != kSkillIdSevereRainstormMelee
        && !FindHitTimedMeleeCast(sourceActor, skillId)
        && (skillId != kSkillIdVulcanArrow || damage == kSkillAnimationOnlyDamage)
        && (skillId != kSkillIdPoisonReact || !FindSkillPresentation(skillId))) {
        // Poison React's configured caster effect plays on its self-targeted completion.
        StartSkillSourceAnimation(sourceActor, &targetActor->m_pos, attackMT, skillId, targetActor, displayHitCount);
    }
    // Area skills such as Ignition Break send this marker to animate the
    // caster even without victims. A hit reaction here interrupts that action.
    if (damage == kSkillAnimationOnlyDamage) {
        if (sourceActor && skillId == kSkillIdRollingCutter) sourceActor->BeginRollingCutterCast();
        DbgLog("[GameMode] skill animation only opcode=0x%04X src=%u dst=%u skill=%u level=%u div=%u\n",
            packet.packetId,
            srcGid,
            dstGid,
            static_cast<unsigned int>(skillId),
            static_cast<unsigned int>(level),
            static_cast<unsigned int>(div));
        return;
    }
    const SkillProjectile projectile = ResolveSkillProjectile(mode, sourceActor, targetActor->m_pos, skillId, hitAudio);
    const u32 flightMs = static_cast<u32>(std::ceil(projectile.travelFrames * kWorldProjectileFrameMs));
    QueueCombatHitReaction(sourceActor, targetActor, attackedMT, damage, actionType, flightMs);
    EmitSkillImpactEffects(targetActor, skillId, displayHitCount, damage > 0 && actionType != kNotifyActLuckyDodge);
    if (skillId == kSkillIdHeal && damage > 0) {
        const int healEffectId = ResolveHealVisualEffectId(static_cast<u32>(damage));
        if (healEffectId > 0) {
            targetActor->LaunchEffect(healEffectId, vector3d{}, 0.0f);
        }
    }
    const bool soulStrike = UsesSoulStrikeProjectiles(skillId);
    const u32 impactDelayMs = soulStrike ? kSoulStrikeFirstImpactMs : flightMs;
    const SkillPresentation* presentation = FindSkillPresentation(skillId);
    const u32 numberDelayMs = presentation ? static_cast<u32>(presentation->damageNumberDelayMs) : 0;
    const bool useAutospellProcPresentation = hasHitAudio && (packet.data[33] & kAutospellProcDamageFlag) != 0
        && UsesAutospellProcPresentation(skillId);
    std::vector<u32> hitDelays = EmitCombatNumbers(sourceActor, targetActor, damage, actionType, displayHitCount,
        impactDelayMs, numberDelayMs, useAutospellProcPresentation);
    if (soulStrike) {
        SpawnSoulStrikeProjectiles(mode, skillId, sourceActor, targetActor, targetActor->m_pos,
            displayHitCount, hitDelays);
    }
    SpawnScheduledProjectiles(mode, sourceActor, targetActor->m_pos, targetActor->m_gid,
        projectile, displayHitCount, hitDelays, skillId);
    StartVulcanArrowPresentation(skillId, sourceActor, targetActor, targetActor->m_pos, attackMT,
        displayHitCount, impactDelayMs, hitDelays);
    StartHitTimedMeleePresentation(skillId, sourceActor, targetActor, attackMT,
        displayHitCount, ReadLE32(packet.data + 12), hitDelays);
    EmitElementalHitEffects(sourceActor, targetActor, skillId, damage, actionType, hitDelays, hitAudio);
    PlaySkillDamageSounds(mode, skillId, level, sourceActor, targetActor, targetActor->m_pos,
        damage, actionType, std::move(hitDelays), hitAudio, soulStrike || flightMs != 0,
        false, useAutospellProcPresentation);

    DbgLog("[GameMode] skill damage opcode=0x%04X src=%u dst=%u skill=%u level=%u damage=%d div=%u type=%u kind=%d element=%d\n",
        packet.packetId,
        srcGid,
        dstGid,
        static_cast<unsigned int>(skillId),
        static_cast<unsigned int>(level),
        damage,
        static_cast<unsigned int>(div),
        static_cast<unsigned int>(actionType),
        static_cast<int>(hitAudio.kind),
        hitAudio.element);
}

void HandleSkillDamagePositionNotify(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 35) {
        return;
    }

    if (packet.packetId != ro::net::GetActiveMapReceiveProfile().skillDamagePositionNotify) {
        return;
    }

    const u16 skillId = ReadLE16(packet.data + 2);
    const u32 srcGid = ReadLE32(packet.data + 4);
    const u32 dstGid = ReadLE32(packet.data + 8);
    const int attackMT = static_cast<int>(ReadLE32(packet.data + 16));
    const int attackedMT = static_cast<int>(ReadLE32(packet.data + 20));
    const int cellX = static_cast<int>(ReadLE16(packet.data + 24));
    const int cellY = static_cast<int>(ReadLE16(packet.data + 26));
    const int damage = static_cast<int>(static_cast<int16_t>(ReadLE16(packet.data + 28)));
    const u16 level = ReadLE16(packet.data + 30);
    const u16 div = ReadLE16(packet.data + 32);
    const u16 displayHitCount = ResolveDisplayedSkillHitCount(skillId, level, div);
    const u8 actionType = packet.data[34];

    CGameActor* sourceActor = ResolveCombatActor(mode, srcGid, true);
    CGameActor* targetActor = ResolveCombatActor(mode, dstGid, true);
    const vector3d impactPos = ResolveSkillCellWorldPosition(mode.m_world, cellX, cellY);
    const CombatHitAudio hitAudio = ResolveCombatHitAudio(packet, sourceActor, skillId);

    if (sourceActor) {
        if (sourceActor->m_objectType == 10) {
            FaceActorTowardPosition(sourceActor, impactPos);
            InvalidateActorBillboard(sourceActor);
        }
        if (skillId == kSkillIdShieldChainAttack) {
            if (mode.m_world && damage != kSkillAnimationOnlyDamage) {
                mode.m_world->SpawnShieldChainEffect(sourceActor->m_pos, impactPos,
                    sourceActor->m_gid, targetActor ? targetActor->m_gid : dstGid, false);
            }
        } else if (skillId == kSkillIdGrimtooth) {
            DbgLog("[Projectile] grimtooth pos packet src=%u dst=%u level=%u div=%u damage=%d cell=(%d,%d)\n",
                srcGid,
                dstGid,
                static_cast<unsigned int>(level),
                static_cast<unsigned int>(div),
                damage,
                cellX,
                cellY);
            MaybeStartGrimtoothSourcePresentation(sourceActor, srcGid, impactPos, attackMT);
        } else if (skillId != kSkillIdSevereRainstorm && skillId != kSkillIdSevereRainstormMelee
            && !FindHitTimedMeleeCast(sourceActor, skillId)
            && (skillId != kSkillIdVulcanArrow || damage == kSkillAnimationOnlyDamage)
            && (skillId != kSkillIdPoisonReact || !FindSkillPresentation(skillId))) {
            StartSkillSourceAnimation(sourceActor, &impactPos, attackMT, skillId, targetActor, displayHitCount);
        }
    }
    if (damage == kSkillAnimationOnlyDamage) {
        DbgLog("[GameMode] skill animation only pos src=%u dst=%u skill=%u level=%u div=%u cell=(%d,%d)\n",
            srcGid,
            dstGid,
            static_cast<unsigned int>(skillId),
            static_cast<unsigned int>(level),
            static_cast<unsigned int>(div),
            cellX,
            cellY);
        return;
    }
    const vector3d& projectileTargetPos = targetActor ? targetActor->m_pos : impactPos;
    const SkillProjectile projectile = ResolveSkillProjectile(mode, sourceActor, projectileTargetPos, skillId, hitAudio);
    const u32 flightMs = static_cast<u32>(std::ceil(projectile.travelFrames * kWorldProjectileFrameMs));
    const bool soulStrike = UsesSoulStrikeProjectiles(skillId);
    const u32 impactDelayMs = soulStrike ? kSoulStrikeFirstImpactMs : flightMs;
    const SkillPresentation* presentation = FindSkillPresentation(skillId);
    const u32 numberDelayMs = presentation ? static_cast<u32>(presentation->damageNumberDelayMs) : 0;
    std::vector<u32> hitDelays;
    if (targetActor) {
        QueueCombatHitReaction(sourceActor, targetActor, attackedMT, damage, actionType, flightMs);
        EmitSkillImpactEffects(targetActor, skillId, displayHitCount, damage > 0 && actionType != kNotifyActLuckyDodge);
        hitDelays = EmitCombatNumbers(sourceActor, targetActor, damage, actionType, displayHitCount,
            impactDelayMs, numberDelayMs);
    } else {
        hitDelays.resize(displayHitCount);
        if (impactDelayMs != 0) {
            for (size_t hit = 0; hit < hitDelays.size(); ++hit) {
                hitDelays[hit] = impactDelayMs + static_cast<u32>(hit) * kSkillHitNumberIntervalMs;
            }
        }
    }
    if (soulStrike) {
        SpawnSoulStrikeProjectiles(mode, skillId, sourceActor, targetActor, impactPos, displayHitCount, hitDelays);
    }
    SpawnScheduledProjectiles(mode, sourceActor, projectileTargetPos, targetActor ? targetActor->m_gid : 0,
        projectile, displayHitCount, hitDelays, skillId);
    StartVulcanArrowPresentation(skillId, sourceActor, targetActor, projectileTargetPos, attackMT,
        displayHitCount, impactDelayMs, hitDelays);
    StartHitTimedMeleePresentation(skillId, sourceActor, targetActor, attackMT,
        displayHitCount, ReadLE32(packet.data + 12), hitDelays);

    EmitGroundSkillEffects(mode, skillId, level, impactPos, displayHitCount);
    EmitElementalHitEffects(sourceActor, targetActor, skillId, damage, actionType, hitDelays, hitAudio);
    PlaySkillDamageSounds(mode, skillId, level, sourceActor, targetActor, impactPos,
        damage, actionType, std::move(hitDelays), hitAudio, soulStrike || flightMs != 0, true);
    DbgLog("[GameMode] skill damage pos src=%u dst=%u skill=%u level=%u damage=%d div=%u cell=(%d,%d)\n",
        srcGid,
        dstGid,
        static_cast<unsigned int>(skillId),
        static_cast<unsigned int>(level),
        damage,
        static_cast<unsigned int>(div),
        cellX,
        cellY);
}

void HandleGroundSkillNotify(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 18 || !mode.m_world) {
        return;
    }

    if (packet.packetId != ro::net::GetActiveMapReceiveProfile().groundSkillNotify) {
        return;
    }

    const u16 skillId = ReadLE16(packet.data + 2);
    const u32 srcGid = ReadLE32(packet.data + 4);
    const u16 level = ReadLE16(packet.data + 8);
    const int cellX = static_cast<int>(ReadLE16(packet.data + 10));
    const int cellY = static_cast<int>(ReadLE16(packet.data + 12));

    if (skillId == kSkillIdArrowRain && IsLocalActorId(srcGid)) {
        // The cast notification precedes hit packets and any last-arrow unequip.
        g_localArrowRainCastElement = {srcGid, ReadLE32(packet.data + 14), ResolveEquippedArrowElement()};
    }
    CGameActor* sourceActor = ResolveCombatActor(mode, srcGid, true);
    const vector3d worldPos = ResolveSkillCellWorldPosition(mode.m_world, cellX, cellY);
    if (sourceActor) {
        StartSkillSourceAnimation(sourceActor, &worldPos, kDefaultSkillMotionTime, skillId);
        if (skillId == kSkillIdSevereRainstorm) {
            sourceActor->LaunchEffect(kEffectIdSevereRainstormCast);
        }
    }
    if (skillId == kSkillIdQuagmire) {
        if (CRagEffect* effect = SpawnWorldSkillEffect(mode, kEffectIdQuagmire, worldPos)) {
            // The center unit enables looping when it arrives. Until then,
            // the STR keeps its normal lifetime if no ground unit is created.
            effect->SetSkillUnitId(0, srcGid);
        }
    } else {
        EmitGroundSkillEffects(mode, skillId, level, worldPos);
    }
    PlayGroundSkillImpactSound(skillId, worldPos);

    DbgLog("[GameMode] ground skill src=%u skill=%u level=%u cell=(%d,%d)\n",
        srcGid,
        static_cast<unsigned int>(skillId),
        static_cast<unsigned int>(level),
        cellX,
        cellY);
}

CRagEffect* SpawnActorLink(CWorld& world, CGameActor& caster, int effectId)
{
    // Track links even with effects hidden so they return when effects are enabled.
    auto* link = new CRagEffect();
    link->Init(&caster, effectId, vector3d{});
    world.m_gameObjectList.push_back(link);
    caster.m_effectList.push_back(link);
    return link;
}

void StartMarionetteLink(CWorld& world, CGameActor& caster, const CGameActor& target)
{
    if (caster.m_gid == 0 || target.m_gid == 0 || caster.m_gid == target.m_gid) return;

    for (CRagEffect* effect : caster.m_effectList) {
        if (!effect || !effect->IsMarionetteLinkEndpoint(caster.m_gid, true)) continue;
        if (effect->IsMarionetteLinkEndpoint(target.m_gid, false)) return;
        effect->Cancel();
    }
    SpawnActorLink(world, caster, kRagEffectMarionetteLink)
        ->SetActorLinkTarget(target.m_gid, kMarionetteLinkRangeCells);
}

void HandleSkillNoDamageNotify(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 15) {
        return;
    }

    if (packet.packetId != ro::net::GetActiveMapReceiveProfile().skillNoDamageNotify) {
        return;
    }

    const u16 skillId = ReadLE16(packet.data + 2);
    const u16 levelOrAmount = ReadLE16(packet.data + 4);
    const u32 dstGid = ReadLE32(packet.data + 6);
    const u32 srcGid = ReadLE32(packet.data + 10);
    const u8 result = packet.data[14];

    if (skillId == kSkillIdElementalAction2) {
        if (result != 0) {
            // This command's acknowledgement comes from the elemental itself.
            // Display the command on its summoner without replacing the elemental's insignia shout.
            const auto owner = mode.m_companionVitals.find(srcGid);
            const u32 summonerGid = owner != mode.m_companionVitals.end() ? owner->second.ownerAid
                : (srcGid == mode.m_ownedElementalGid ? g_session.m_aid : srcGid);
            CGameActor* summoner = ResolveNotifyEffectActor(mode, summonerGid);
            if (summoner && summoner->m_objectType != 10) {
                StartSkillSourceAnimation(summoner, &summoner->m_pos, kDefaultSkillMotionTime,
                    skillId, summoner, 1, levelOrAmount);
            }
        }
        return;
    }

    CGameActor* sourceActor = srcGid != 0 ? ResolveCombatActor(mode, srcGid, true) : nullptr;
    CGameActor* targetActor = ResolveCombatActor(mode, dstGid, true);
    if (skillId == kSkillIdMarionetteControl && result != 0 && mode.m_world && sourceActor && targetActor) {
        StartMarionetteLink(*mode.m_world, *sourceActor, *targetActor);
    }
    const UseSkillPacketInfo packetInfo = ResolveUseSkillPacketInfo(skillId);
    const u32 now = timeGetTime();
    if (sourceActor && skillId == kSkillIdSpellFist && result != 0) {
        // Choose and play both layers locally before cancellation clears the
        // interrupted skill. No special-effect notification is required.
        if (const auto* spellFist = FindSpellFistEffectPair(sourceActor->m_castingSkillId)) {
            sourceActor->m_spellFistCastSkillId = spellFist->castSkillId;
            sourceActor->m_spellFistEffectUntilTick = now + 2000u;
            sourceActor->m_spellFistAttackElement = spellFist->element;
            sourceActor->LaunchEffect(spellFist->mainEffectId, vector3d{}, 0.0f);
            sourceActor->LaunchEffect(spellFist->bottomEffectId, vector3d{}, 0.0f);
            DbgLog("[GameMode] spell fist presentation actor=%u interruptedSkill=%u main=%d bottom=%d\n",
                srcGid, static_cast<unsigned int>(spellFist->castSkillId),
                spellFist->mainEffectId, spellFist->bottomEffectId);
        }
    }
    if (sourceActor && skillId == 2016) sourceActor->m_vigorEffectSuppressUntilTick = 0;
    const bool parryTrigger = skillId == kSkillIdParry
        && (!sourceActor || sourceActor->m_parryCastAckUntilTick == 0
            || static_cast<s32>(sourceActor->m_parryCastAckUntilTick - now) <= 0);
    if (sourceActor && skillId == kSkillIdParry) {
        sourceActor->m_parryCastAckUntilTick = 0;
    }
    const bool autoGuardTrigger = skillId == kSkillIdAutoGuard
        && (!sourceActor || sourceActor->m_autoGuardCastAckUntilTick == 0
            || static_cast<s32>(sourceActor->m_autoGuardCastAckUntilTick - now) <= 0);
    if (sourceActor && skillId == kSkillIdAutoGuard) {
        sourceActor->m_autoGuardCastAckUntilTick = 0;
    }
    const bool receivingBuffDuringCast = sourceActor && sourceActor == targetActor
        && sourceActor->m_castingSkillId != 0 && sourceActor->m_castingSkillId != skillId
        && (static_cast<s32>(sourceActor->m_skillRechargeEndTick - now) > 0
            || (sourceActor->m_isMotionFreezed && static_cast<s32>(sourceActor->m_freezeEndTick - now) > 0));
    // This server sends a zero-result completion after applying the four sphere
    // statuses. It still needs the configured invocation motion and name shout.
    const bool sphereSummonCompleted = skillId == kSkillIdSummonElementalSpheres
        && sourceActor && sourceActor == targetActor;
    // Elemental attack skills notify the master first. The following animation
    // packet supplies the actual victim and the elemental's attack timing.
    const bool elementalAttackAck = sourceActor && sourceActor->m_objectType == 10
        && (skillId == kSkillIdElementalEarthSpike || skillId == kSkillIdElementalRockTomb
            || skillId == kSkillIdElementalIcicle || skillId == kSkillIdElementalHydroPump
            || skillId == kSkillIdElementalWindSlash || skillId == kSkillIdElementalJupitelThunder
            || skillId == kSkillIdElementalFireball || skillId == kSkillIdElementalInferno);
    // Automatic blocks keep the actor's current action and attached cast effects.
    // Their target barrier is emitted independently below.
    if (sourceActor && (result != 0 || sphereSummonCompleted)
        && !receivingBuffDuringCast && !parryTrigger && !autoGuardTrigger && !elementalAttackAck) {
        const u16 skillLevel = skillId == kSkillIdSummonElemental ? levelOrAmount
            : (skillId == kSkillIdElementalControl ? ResolveActiveElementalTintLevel(mode, *sourceActor) : 0);
        StartSkillSourceAnimation(sourceActor, targetActor ? &targetActor->m_pos : nullptr,
            kDefaultSkillMotionTime, skillId, targetActor, 1, skillLevel);
    }

    if ((result != 0 || sphereSummonCompleted) && (targetActor || sourceActor)) {
        PlayConfiguredSkillSound(skillId, SkillSoundPresentation::Trigger::NoDamage,
            targetActor ? targetActor->m_pos : sourceActor->m_pos);
    }

    if (sourceActor && result != 0 && skillId == kSkillIdSummonElemental) {
        constexpr std::array<int, 4> kSummonElementsByLevel = { 2, 4, 1, 3 }; // Tera, Ventus, Aqua, Agni.
        if (levelOrAmount >= 1 && levelOrAmount <= kSummonElementsByLevel.size()) {
            if (const char* wav = CombatElementWave(kSummonElementsByLevel[levelOrAmount - 1])) {
                TryPlayEffectWaveAtPosition(sourceActor->m_pos, wav);
            }
        }
    }

    if (sourceActor && sourceActor == targetActor && result != 0 && skillId == kSkillIdStasis) {
        EmitGroundSkillEffects(mode, skillId, levelOrAmount, sourceActor->m_pos);
    }
    if (sourceActor && sourceActor == targetActor && result != 0 && skillId == kSkillIdLeaderOfThePack) {
        sourceActor->RemoveEffectById(kRagEffectLeaderOfThePack);
        sourceActor->LaunchEffect(kRagEffectLeaderOfThePack);
    }
    if (sourceActor && sourceActor == targetActor && result != 0 && skillId == kSkillIdRollingCutter) {
        sourceActor->FinishRollingCutterCast();
    }

    if (targetActor && result != 0 && skillId == kSkillIdHeal) {
        EmitRecoveryNumber(sourceActor, targetActor, levelOrAmount, kRecoveryHpNumberColor);
        const int effectId = ResolveHealVisualEffectId(levelOrAmount);
        if (effectId >= 0) {
            targetActor->LaunchEffect(effectId, vector3d{}, 0.0f);
        }
    } else if (targetActor && result != 0 && skillId == kSkillIdTetraVortexWater) {
        // The server selects this subskill for the four-water-sphere cast.
        // Play on its completion notification, once before the damage packets.
        targetActor->LaunchEffect(kEffectIdTetraVortexWaterExplosion, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexWaterColdForce, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexWaterIceBottom, vector3d{}, 0.0f);
    } else if (targetActor && result != 0 && skillId == kSkillIdTetraVortexWind) {
        // The wind-form completion identifies the four-wind-sphere cast.
        targetActor->LaunchEffect(kEffectIdTetraVortexWindExplosion, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexWindHurricane, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexWindHurricaneBottom, vector3d{}, 0.0f);
    } else if (targetActor && result != 0 && skillId == kSkillIdTetraVortexFire) {
        // The fire-form completion identifies the four-fire-sphere cast.
        targetActor->LaunchEffect(kEffectIdTetraVortexFireExplosion, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexFireArdor, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexFireArdorBottom, vector3d{}, 0.0f);
    } else if (targetActor && result != 0 && skillId == kSkillIdTetraVortexEarth) {
        // The earth-form completion identifies the four-earth-sphere cast.
        targetActor->LaunchEffect(kEffectIdTetraVortexEarthExplosion, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexEarthBuster, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexEarthEffligoBottom, vector3d{}, 0.0f);
    } else if (targetActor && result != 0 && skillId == kSkillIdTetraVortexMixed) {
        // The neutral-form completion identifies the mixed elemental sphere set.
        targetActor->LaunchEffect(kEffectIdTetraVortexMixedExplosion, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexMixedChainLightning, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexMixedConflagration, vector3d{}, 0.0f);
        targetActor->LaunchEffect(kEffectIdTetraVortexMixedPsychicWave, vector3d{}, 0.0f);
    } else if (targetActor && result != 0 && skillId == 9) { // SK_SM_SRECOVERY: server SP restoration
        const u32 numberDelayMs = targetActor->m_pendingElementalTransfusionSpRecovery
            ? kElementalTransfusionSpRecoveryDelayMs : 0;
        targetActor->m_pendingElementalTransfusionSpRecovery = false;
        EmitRecoveryNumber(sourceActor, targetActor, levelOrAmount, kRecoverySpNumberColor, numberDelayMs);
        targetActor->LaunchEffect(332, vector3d{}, 0.0f);
    } else if (targetActor && result != 0 && FindSkillPresentation(skillId)) {
        // The party iteration includes the caster, who also gets a final confirmation.
        const bool repeatedWindmillPoemSelfNotify = skillId == kSkillIdWindmillPoem && sourceActor == targetActor
            && std::exchange(targetActor->m_windmillPoemSelfEffectPlayed, true);
        // Elemental attack notifications target the summoner; their damage packets
        // identify the victim. Soul Burn also supplies its target effects with damage.
        // Poison React's self-targeted completion confirms the caster effect only.
        if (!repeatedWindmillPoemSelfNotify && skillId != kSkillIdSoulBurn
            && !(skillId == kSkillIdPoisonReact && srcGid == dstGid)
            && skillId != kSkillIdWargSlash && skillId != kSkillIdWargCrunch
            && skillId != kSkillIdFalconBlitzBeat && skillId != kSkillIdFalconAssaultAttack
            && skillId != kSkillIdElementalIcicle
            && skillId != kSkillIdElementalFireball && skillId != kSkillIdElementalInferno
            && skillId != kSkillIdElementalRockTomb && skillId != kSkillIdElementalHydroPump
            && skillId != kSkillIdElementalWindSlash && skillId != kSkillIdElementalEarthSpike
            && skillId != kSkillIdElementalJupitelThunder) {
            EmitSkillImpactEffects(targetActor, skillId, 1);
        }
    } else if (targetActor && result != 0 && packetInfo.launchUseSkill) {
        if (!packetInfo.impactEffectIds.empty()) {
            for (int effectId : packetInfo.impactEffectIds) {
                if (effectId > 0) {
                    targetActor->LaunchEffect(effectId, vector3d{}, 0.0f);
                }
            }
        } else {
            const int effectId = ResolveSkillVisibleEffectId(skillId, packetInfo, levelOrAmount);
            if (effectId >= 0) {
                targetActor->LaunchEffect(effectId, vector3d{}, 0.0f);
                if (skillId == 138) {
                    targetActor->LaunchEffect(493, vector3d{}, 0.0f);
                }
            }
        }
    }

    if (result != 0
        && targetActor
        && sourceActor == targetActor
        && IsLocalActorId(srcGid)
        && IsLocalActorId(dstGid)) {
        ApplyPendingLocalHideSkillFallback(targetActor, skillId);
    }

    DbgLog("[GameMode] skill nodamage src=%u dst=%u skill=%u value=%u result=%u\n",
        srcGid,
        dstGid,
        static_cast<unsigned int>(skillId),
        static_cast<unsigned int>(levelOrAmount),
        static_cast<unsigned int>(result));
}

// Skill menus use the same keyboard/mouse-accessible choice window as NPC menus.
// Keep long production lists within the viewport and retain the original indices.
struct SkillChoiceMenu {
    std::vector<std::string> labels;
    std::function<void(int)> submit;
};

void ShowSkillChoicePage(const std::shared_ptr<SkillChoiceMenu>& menu, size_t first = 0)
{
    constexpr size_t pageSize = 12;
    if (menu->labels.empty()) {
        menu->submit(-1);
        return;
    }
    const size_t end = (std::min)(first + pageSize, menu->labels.size());
    std::vector<std::string> labels(menu->labels.begin() + first, menu->labels.begin() + end);
    const int previous = first > 0 ? static_cast<int>(labels.size()) : -1;
    if (previous >= 0) labels.push_back("Previous page");
    const int next = end < menu->labels.size() ? static_cast<int>(labels.size()) : -1;
    if (next >= 0) labels.push_back("Next page");
    auto* window = static_cast<UINpcMenuWnd*>(g_windowMgr.MakeWindow(UIWindowMgr::WID_NPCMENUWND));
    if (!window) {
        menu->submit(-1);
        return;
    }
    window->SetChoiceMenu(labels, [menu, first, end, previous, next, pageSize](int choice) {
        if (choice >= 0 && choice == previous) ShowSkillChoicePage(menu, first - pageSize);
        else if (choice >= 0 && choice == next) ShowSkillChoicePage(menu, end);
        else menu->submit(choice < 0 ? -1 : static_cast<int>(first) + choice);
    });
}

void ShowSkillChoices(std::vector<std::string> labels, std::function<void(int)> submit)
{
    auto menu = std::make_shared<SkillChoiceMenu>();
    menu->labels = std::move(labels);
    menu->submit = std::move(submit);
    ShowSkillChoicePage(menu);
}

bool SendSkillMenuReply(const std::vector<u16>& words)
{
    std::vector<u8> bytes;
    bytes.reserve(words.size() * 2);
    for (u16 word : words) {
        bytes.push_back(static_cast<u8>(word));
        bytes.push_back(static_cast<u8>(word >> 8));
    }
    if (!CRagConnection::instance()->SendPacket(reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()))) {
        g_windowMgr.PushChatEvent("Could not send the skill selection.", 0x00FF4040u, 6);
        return false;
    }
    return true;
}

void EmitSkillSelectionEffect(u16 menuSkillId, u16 selectedSkillId)
{
    if (selectedSkillId == 0) return;
    const SkillPresentation* presentation = FindSkillPresentation(menuSkillId);
    if (!presentation || presentation->passive) return;
    const auto selected = presentation->selectionEffects.find(selectedSkillId);
    if (selected == presentation->selectionEffects.end()) return;
    CGameMode* mode = g_modeMgr.GetCurrentGameMode();
    if (mode && mode->m_world && mode->m_world->m_player) {
        mode->m_world->m_player->LaunchEffect(selected->second, vector3d{}, 0.0f);
    }
}

void HandleSkillMenuResult(CGameMode&, const PacketView& packet)
{
    if (!packet.data) return;
    if (packet.packetId == 0x011E && packet.packetLength >= 3) {
        static const char* messages[] = {"Warp memo point saved.", "Warp skill level is too low.", "You have not learned Warp."};
        if (packet.data[2] < std::size(messages)) g_windowMgr.PushChatEvent(messages[packet.data[2]], kSystemNoticeColor, 6);
    } else if (packet.packetId == 0x0189 && packet.packetLength >= 4) {
        const u16 result = ReadLE16(packet.data + 2);
        if (result <= 1) g_windowMgr.PushChatEvent(result == 0 ? "Teleport is unavailable in this area." : "This location cannot be saved as a warp memo.", kSystemNoticeColor, 6);
    } else if (packet.packetId == 0x018F && packet.packetLength >= 6) {
        const u16 result = ReadLE16(packet.data + 2);
        const std::string item = g_ttemmgr.GetDisplayName(ReadLE16(packet.data + 4), true);
        const std::string message = (result == 0 || result == 2 ? "Created " : "Could not create ") + item + ".";
        g_windowMgr.PushChatEvent(message.c_str(), kSystemNoticeColor, 6);
    }
}

void HandleSkillWarpChoices(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 68) return;
    const u16 skillId = ReadLE16(packet.data + 2);
    std::vector<std::string> maps, labels;
    for (int i = 0; i < 4; ++i) {
        const char* name = reinterpret_cast<const char*>(packet.data + 4 + i * 16);
        const size_t length = std::find(name, name + 16, '\0') - name;
        if (length == 0) continue;
        maps.emplace_back(name, length);
        std::string label = maps.back();
        if (label == "Random") label = "Random destination";
        else if (label.size() >= 4 && label.substr(label.size() - 4) == ".gat") label.resize(label.size() - 4);
        labels.push_back(std::move(label));
    }
    ShowSkillChoices(std::move(labels), [skillId, maps](int choice) {
        std::array<u8, sizeof(PACKET_CZ_USESKILLMAP)> bytes{};
        int length = 0;
        const char* map = choice < 0 ? "cancel" : maps[choice].c_str();
        if (ro::net::BuildActiveUseSkillMapPacket(skillId, map, bytes.data(), static_cast<int>(bytes.size()), &length)) {
            CRagConnection::instance()->SendPacket(reinterpret_cast<const char*>(bytes.data()), length);
        }
    });
}

void HandleSkillSelectChoices(CGameMode&, const PacketView& packet)
{
    if (!packet.data) return;
    const bool modern = packet.packetId == 0x0442;
    // The server also sends 0x0442 lists to 2008 clients; their reply remains 0x01CE.
    const bool useSkillSelectResponse = modern
        && ro::net::GetActiveAccountLoginPacketProfile().clientDate >= 20081210;
    if (packet.packetLength < (modern ? 8 : 30)) return;
    const size_t count = modern ? ReadLE32(packet.data + 4) : 7;
    const size_t stride = modern ? 2 : 4;
    const size_t offset = modern ? 8 : 2;
    if (count > (static_cast<size_t>(packet.packetLength) - offset) / stride) return;
    std::vector<u16> skills;
    std::vector<std::string> labels;
    g_skillMgr.EnsureLoaded();
    for (size_t i = 0; i < count; ++i) {
        const u32 skill = modern ? ReadLE16(packet.data + offset + i * stride) : ReadLE32(packet.data + offset + i * stride);
        if (skill == 0 || skill > 65535) continue;
        skills.push_back(static_cast<u16>(skill));
        const SkillMetadata* metadata = g_skillMgr.GetSkillMetadata(static_cast<int>(skill));
        labels.push_back(metadata && !metadata->displayName.empty() ? metadata->displayName : "Skill " + std::to_string(skill));
    }
    ShowSkillChoices(std::move(labels), [skills, useSkillSelectResponse](int choice) {
        const u16 skill = choice < 0 ? 0 : skills[choice];
        const bool sent = useSkillSelectResponse
            ? SendSkillMenuReply({0x0443, 0, 0, skill})
            : SendSkillMenuReply({0x01CE, skill, 0});
        if (sent) EmitSkillSelectionEffect(279, skill);
    });
}

void HandleSkillProductionChoices(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) return;
    const bool typed = packet.packetId == 0x025A;
    const bool forge = packet.packetId == 0x018D;
    const size_t offset = typed ? 6 : 4;
    const size_t stride = forge ? 8 : 2;
    if (static_cast<size_t>(packet.packetLength) < offset || (packet.packetLength - offset) % stride != 0) return;
    const u16 type = typed ? ReadLE16(packet.data + 4) : 0;
    std::vector<u16> items;
    std::vector<std::string> labels;
    for (size_t i = offset; i + stride <= static_cast<size_t>(packet.packetLength); i += stride) {
        const u16 item = ReadLE16(packet.data + i);
        if (item == 0) continue;
        items.push_back(item);
        labels.push_back(g_ttemmgr.GetDisplayName(item, true));
    }
    ShowSkillChoices(std::move(labels), [items, typed, forge, type](int choice) {
        const u16 item = choice < 0 ? 0 : items[choice];
        if (typed) SendSkillMenuReply({0x025B, type, item});
        else if (forge) SendSkillMenuReply({0x018E, item, 0, 0, 0});
        else SendSkillMenuReply({0x01AE, item});
    });
}

void HandleSkillRepairChoices(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4 || (packet.packetLength - 4) % 13 != 0) return;
    std::vector<std::array<u8, 13>> items;
    std::vector<std::string> labels;
    for (int offset = 4; offset + 13 <= packet.packetLength; offset += 13) {
        std::array<u8, 13> item{};
        std::copy_n(packet.data + offset, item.size(), item.data());
        items.push_back(item);
        labels.push_back("+" + std::to_string(item[4]) + " " + g_ttemmgr.GetDisplayName(ReadLE16(item.data() + 2), true));
    }
    ShowSkillChoices(std::move(labels), [items](int choice) {
        std::array<u8, 15> reply{};
        reply[0] = 0xFD; reply[1] = 0x01;
        if (choice < 0) { reply[2] = 0xFF; reply[3] = 0xFF; }
        else std::copy(items[choice].begin(), items[choice].end(), reply.begin() + 2);
        CRagConnection::instance()->SendPacket(reinterpret_cast<const char*>(reply.data()), static_cast<int>(reply.size()));
    });
}

void HandleSkillRepairResult(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 5) return;
    g_windowMgr.PushChatEvent(packet.data[4] == 0 ? "Equipment repaired." : "Equipment repair failed.", kSystemNoticeColor, 6);
}

void HandleSkillSenseResult(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 29) return;
    char text[256];
    std::snprintf(text, sizeof(text), "Sense: monster %u, level %u, HP %u, DEF %u, MDEF %u, size %u, race %u, element %u.",
        ReadLE16(packet.data + 2), ReadLE16(packet.data + 4), ReadLE32(packet.data + 8),
        ReadLE16(packet.data + 12), ReadLE16(packet.data + 16), ReadLE16(packet.data + 6),
        ReadLE16(packet.data + 14), ReadLE16(packet.data + 18));
    g_windowMgr.PushChatEvent(text, kSystemNoticeColor, 6);
    static const char* elements[] = {"Water", "Earth", "Fire", "Wind", "Poison", "Holy", "Shadow", "Ghost", "Undead"};
    std::string ratios = "Element damage: ";
    for (int i = 0; i < 9; ++i) {
        if (i) ratios += ", ";
        ratios += std::string(elements[i]) + " " + std::to_string(packet.data[20 + i]) + "%";
    }
    g_windowMgr.PushChatEvent(ratios.c_str(), kSystemNoticeColor, 6);
}

int ResolveSkillUnitEffectId(u16 unitId)
{
    // rAthena e_skill_unit_id is a separate namespace from e_special_effects.
    switch (unitId) {
    case 126: return 13;  // Safety Wall
    case 127: return 25;  // Firewall
    case 128: return kRagEffectReadyPortal;
    case 129: return kRagEffectPortal;
    case 130: return 91;
    case 131: return 319; // Sanctuary floor
    case 132: return 318; // Magnus floor
    case 133: return 141;
    case 135: return 96;
    case 136: return 97;
    case 142: return kEffectIdQuagmire;
    case 143: case 144: case 145:
    case 147: case 148: case 149: case 150: case 151: case 152: case 153:
    case 214: case 215: case 216: case 217:
        return kRagEffectTrap;
    case 146: return 124;
    case 154: return 239;
    case 155: return 240;
    case 156: return 241;
    case 157: return 242;
    case 177: return 302;
    case 179: return 370;
    case 180: return 374;
    case 182: return 405;
    case 183: return 404;
    case 187: return 620;
    case 202: return 1654;
    case 210: return kRagEffectMagentaTrap;
    case 211: return kRagEffectCobaltTrap;
    case 212: return kRagEffectMaizeTrap;
    case 213: return kRagEffectVerdureTrap;
    case 219: return kRagEffectSevereRainstorm;
    case 223: return kRagEffectPsychicWave;
    case 226: return 783;
    case 227: return kRagEffectStealthField; // Hold the Line / Stealth Field
    case 230: return 912;
    case 231: return 916;
    case 241: return 50190; // Fire Insignia.
    case 242: return 50191; // Water Insignia.
    case 243: return 50192; // Wind Insignia.
    case 244: return 50193; // Earth Insignia.
    default: return -1; // Dummy and hidden units have no presentation.
    }
}

void CancelSkillUnitEffect(CWorld* world, u32 unitAid, CRagEffect* preservedEffect = nullptr)
{
    if (!world || unitAid == 0) return;
    for (CGameObject* object : world->m_gameObjectList) {
        if (auto* effect = dynamic_cast<CRagEffect*>(object)) {
            if (effect != preservedEffect) effect->RemoveSkillUnit(unitAid);
        }
    }
}

void HandleSkillUnitDisappear(CGameMode& mode, const PacketView& packet)
{
    if (packet.data && packet.packetLength >= 6) CancelSkillUnitEffect(mode.m_world, ReadLE32(packet.data + 2));
}

bool IsPoisonousCloudCell(const C3dAttr& attr, int centerX, int centerY, int cellX, int cellY)
{
    if (cellX < 0 || cellX >= attr.m_width || cellY < 0 || cellY >= attr.m_height) return false;
    const auto isWall = [&attr](int x, int y) {
        return attr.m_cells[static_cast<size_t>(y) * attr.m_width + x].flag == 1;
    };
    if (isWall(cellX, cellY)) return false;

    // Sample the same straight tile path in increasing X as the server's wall check.
    if (centerX > cellX) {
        std::swap(centerX, cellX);
        std::swap(centerY, cellY);
    }
    const int steps = (std::max)(cellX - centerX, std::abs(cellY - centerY));
    for (int step = 1; step < steps; ++step) {
        const int x = (centerX * (steps - step) + cellX * step) / steps;
        const int y = (centerY * (steps - step) + cellY * step) / steps;
        if (isWall(x, y)) return false;
    }
    return true;
}

void SetPoisonousCloudUnit(CWorld& world, u32 unitAid, u32 srcGid, int centerX, int centerY)
{
    if (unitAid == 0) return;
    const vector3d center = ResolveSkillCellWorldPosition(&world, centerX, centerY);
    for (CGameObject* object : world.m_gameObjectList) {
        auto* effect = dynamic_cast<CRagEffect*>(object);
        if (effect && effect->IsPoisonousCloud() && effect->GetSkillUnitId() == unitAid
            && effect->IsSkillUnitCenterFor(srcGid, kRagEffectEnchantPoison2, center)) return;
    }
    CancelSkillUnitEffect(&world, unitAid);

    const C3dAttr* attr = world.m_attr;
    if (attr && (centerX < 0 || centerX >= attr->m_width || centerY < 0 || centerY >= attr->m_height)) return;
    std::vector<vector3d> cellOffsets{vector3d{}};
    int affectedCellCount = 1;
    for (int y = centerY - kPoisonousCloudRadiusInCells; y <= centerY + kPoisonousCloudRadiusInCells; ++y) {
        for (int x = centerX - kPoisonousCloudRadiusInCells; x <= centerX + kPoisonousCloudRadiusInCells; ++x) {
            if ((x == centerX && y == centerY)
                || (attr && !IsPoisonousCloudCell(*attr, centerX, centerY, x, y))) continue;
            if (++affectedCellCount % 4 != 1) continue;
            const vector3d cell = ResolveSkillCellWorldPosition(&world, x, y);
            cellOffsets.push_back({cell.x - center.x, cell.y - center.y, cell.z - center.z});
        }
    }

    const size_t cellCount = cellOffsets.size();
    auto* effect = new CRagEffect();
    effect->InitPoisonousCloud(center, std::move(cellOffsets));
    effect->SetSkillUnitId(unitAid, srcGid);
    world.m_gameObjectList.push_back(effect);
    DbgLog("[SkillUnit] poisonous cloud unitAid=%u src=%u cell=(%d,%d) cells=%zu\n",
        unitAid, srcGid, centerX, centerY, cellCount);
}

void HandleDevotionList(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 28 || !mode.m_world) return;
    const u32 sourceGid = ReadLE32(packet.data + 2);
    if (sourceGid == 0) return;
    CGameActor* caster = ResolveCombatActor(mode, sourceGid, true);
    if (!caster) return;
    std::array<u32, 5> targets{};
    for (size_t i = 0; i < targets.size(); ++i) targets[i] = ReadLE32(packet.data + 6 + i * 4);
    const u16 maxDistance = ReadLE16(packet.data + 26);
    // Each packet is a complete replacement list, including empty slots.
    for (CRagEffect* effect : caster->m_effectList) {
        if (!effect || effect->GetEffectType() != kRagEffectDevotionLink) continue;
        const bool retained = std::any_of(targets.begin(), targets.end(), [&](u32 target) {
            return target != 0 && effect->IsDevotionLinkFor(caster->m_gid, target);
        });
        if (!retained) effect->Cancel();
    }
    for (u32 targetGid : targets) {
        if (targetGid == 0 || targetGid == sourceGid) continue;
        CRagEffect* link = nullptr;
        for (CRagEffect* effect : caster->m_effectList) {
            if (effect && effect->IsDevotionLinkFor(caster->m_gid, targetGid)) {
                link = effect;
                break;
            }
        }
        if (!link) {
            link = SpawnActorLink(*mode.m_world, *caster, kRagEffectDevotionLink);
        }
        link->SetActorLinkTarget(targetGid, maxDistance);
    }
    DbgLog("[SkillPresentation] devotion list caster=%u range=%u targets=%u,%u,%u,%u,%u\n",
        sourceGid, maxDistance, targets[0], targets[1], targets[2], targets[3], targets[4]);
}

void HandleSkillUnitSet(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 16 || !mode.m_world) {
        return;
    }

    if (!ro::net::IsActiveSkillUnitSetPacket(packet.packetId)) {
        return;
    }

    const u32 unitAid = ReadLE32(packet.data + 2);
    const u32 srcGid = ReadLE32(packet.data + 6);
    const int cellX = static_cast<int>(ReadLE16(packet.data + 10));
    const int cellY = static_cast<int>(ReadLE16(packet.data + 12));
    const u16 unitId = packet.data[14] < 126 ? static_cast<u16>(packet.data[14]) + 256 : packet.data[14];

    if (packet.data[15] == 0) {
        CancelSkillUnitEffect(mode.m_world, unitAid);
        return;
    }
    if (unitId == kSkillUnitPoisonousCloud) {
        SetPoisonousCloudUnit(*mode.m_world, unitAid, srcGid, cellX, cellY);
        return;
    }
    const int effectId = ResolveSkillUnitEffectId(unitId);
    if (unitId == 142) { // Quagmire: only the notified cast center owns a visual.
        const vector3d worldPos = ResolveSkillCellWorldPosition(mode.m_world, cellX, cellY);
        CRagEffect* centerEffect = nullptr;
        for (CGameObject* object : mode.m_world->m_gameObjectList) {
            auto* effect = dynamic_cast<CRagEffect*>(object);
            if (!effect || !effect->IsSkillUnitCenterFor(srcGid, effectId, worldPos)) continue;
            if (effect->GetSkillUnitId() == unitAid) {
                centerEffect = effect;
                break; // An update preserves this cast's existing loop.
            }
            if (effect->GetSkillUnitId() == 0) centerEffect = effect;
        }
        CancelSkillUnitEffect(mode.m_world, unitAid, centerEffect);
        if (centerEffect) {
            centerEffect->SetSkillUnitId(unitAid, srcGid);
            centerEffect->SetLooping(true);
            DbgLog("[SkillUnit] quagmire center unitAid=%u src=%u cell=(%d,%d)\n",
                unitAid, srcGid, cellX, cellY);
        }
        return;
    }
    if (effectId == kRagEffectSevereRainstorm || (unitId >= 241 && unitId <= 244)) {
        // Repeated updates of the same unit retain its animation phase.
        const vector3d worldPos = ResolveSkillCellWorldPosition(mode.m_world, cellX, cellY);
        for (CGameObject* object : mode.m_world->m_gameObjectList) {
            auto* effect = dynamic_cast<CRagEffect*>(object);
            if (effect && effect->GetSkillUnitId() == unitAid
                && effect->IsSkillUnitCenterFor(srcGid, effectId, worldPos)) return;
        }
    }
    CRagEffect* areaEffect = nullptr;
    const int areaEffectId = unitId == 179 ? kRagEffectGospelArea
        : unitId == 227 ? kRagEffectStealthField : -1;
    if (areaEffectId >= 0) {
        if (CGameActor* caster = ResolveNotifyEffectActor(mode, srcGid)) {
            for (CRagEffect* effect : caster->m_effectList) {
                if (effect && effect->IsSkillUnitAreaFor(caster->m_gid, areaEffectId)) {
                    areaEffect = effect;
                    break;
                }
            }
            if (!areaEffect) {
                areaEffect = caster->LaunchEffect(areaEffectId);
                if (areaEffect) {
                    areaEffect->SetLooping(true);
                    // Adopt cells received before the caster entered view so
                    // their old individual visuals cannot overlap this aura.
                    for (CGameObject* object : mode.m_world->m_gameObjectList) {
                        if (auto* effect = dynamic_cast<CRagEffect*>(object);
                            effect && effect->IsSkillUnitFor(srcGid, effectId)) {
                            areaEffect->TrackAreaSkillUnit(effect->GetSkillUnitId());
                            effect->Cancel();
                        }
                    }
                    DbgLog("[SkillUnit] caster area caster=%u effect=%d layoutSkill=%d\n", caster->m_gid,
                        areaEffectId, unitId == 227 ? 950 : (caster->m_lastPresentedSkillId == 369 ? 369 : 951));
                }
            }
        }
    }
    // Updating an area unit keeps the existing aura and its other unit IDs.
    CancelSkillUnitEffect(mode.m_world, unitAid, areaEffect);
    if (effectId < 0) {
        if (unitId != 134) { // Server dummy units intentionally have no image.
            static std::map<u16, bool> loggedMissingUnits;
            if (!loggedMissingUnits[unitId]) {
                DbgLog("[SkillUnit] no presentation for unit=%u\n", static_cast<unsigned int>(unitId));
                loggedMissingUnits[unitId] = true;
            }
        }
        return;
    }

    if (areaEffect) {
        areaEffect->TrackAreaSkillUnit(unitAid);
    } else {
        const vector3d worldPos = ResolveSkillCellWorldPosition(mode.m_world, cellX, cellY);
        if (CRagEffect* effect = SpawnWorldSkillEffect(mode, effectId, worldPos)) {
            effect->SetSkillUnitId(unitAid, srcGid);
            effect->SetLooping(true);
        }
    }

    DbgLog("[GameMode] skill unit opcode=0x%04X unitAid=%u src=%u unitId=%u cell=(%d,%d)\n",
        packet.packetId,
        unitAid,
        srcGid,
        static_cast<unsigned int>(unitId),
        cellX,
        cellY);
}

void DecodePosDir(const u8* src, int& posX, int& posY, int& dir)
{
    if (!src) {
        posX = posY = dir = 0;
        return;
    }

    posX = (static_cast<int>(src[0]) << 2) | (src[1] >> 6);
    posY = ((src[1] & 0x3F) << 4) | (src[2] >> 4);
    dir = src[2] & 0x0F;
}

bool IsKnownObjectType(u8 objectType)
{
    return objectType <= 9;
}

enum LookType {
    kLookBase = 0,
    kLookHair = 1,
    kLookWeapon = 2,
    kLookHeadBottom = 3,
    kLookHeadTop = 4,
    kLookHeadMid = 5,
    kLookHairColor = 6,
    kLookClothesColor = 7,
    kLookShield = 8,
    kLookRobe = 12,
    kLookBodyStyle = 13,
};

bool IsPlayerLikeObjectType(u8 objectType)
{
    return objectType <= 1;
}

bool IsPotentialPcObjectType(u8 objectType)
{
    return IsPlayerLikeObjectType(objectType);
}

bool IsLikelyPlayerGid(u32 gid)
{
    return gid >= 2000000u && gid <= 100000000u;
}

bool IsNpcLikeJob(int job)
{
    return job >= 45 && job < 4000;
}

bool IsMonsterLikeJob(int job)
{
    return job >= 1000 && (job < 6001 || job > 6047);
}

bool IsHomunOrMercenaryJob(int job)
{
    return job >= 6001 && job <= 6047;
}

bool ShouldTreatActorAsPc(u8 objectType, int job)
{
    if (!IsPotentialPcObjectType(objectType)) {
        return false;
    }

    if (objectType == 9) {
        return false;
    }

    if (IsNpcLikeJob(job)) {
        return false;
    }

    if (IsHomunOrMercenaryJob(job)) {
        return false;
    }

    return true;
}

bool ShouldUseSpriteBillboardActor(u8 objectType, int job)
{
    if (ShouldTreatActorAsPc(objectType, job)) {
        return true;
    }

    if (IsNpcLikeJob(job) || IsMonsterLikeJob(job) || IsHomunOrMercenaryJob(job)) {
        return true;
    }

    return objectType >= 5 && objectType <= 9;
}

float PacketDirToRotationDegrees(int dir)
{
    return static_cast<float>(45 * ((dir & 7) + 4));
}

void DecodePos2MoveData(const u8* src, int& srcX, int& srcY, int& dstX, int& dstY, int& cellX, int& cellY)
{
    if (!src) {
        srcX = srcY = dstX = dstY = cellX = cellY = 0;
        return;
    }

    srcX = (static_cast<int>(src[0]) << 2) | (src[1] >> 6);
    srcY = ((src[1] & 0x3F) << 4) | (src[2] >> 4);
    dstX = ((src[2] & 0x0F) << 6) | (src[3] >> 2);
    dstY = ((src[3] & 0x03) << 8) | src[4];
    cellX = (src[5] >> 4) & 0x0F;
    cellY = src[5] & 0x0F;
}

struct RuntimeActorState {
    u16 packetId = 0;
    u32 gid = 0;
    u32 speed = 0;
    int job = 0;
    int sex = 0;
    int hairStyle = 0;
    int weapon = 0;
    int shield = 0;
    int headBottom = 0;
    int headTop = 0;
    int headMid = 0;
    int hairColor = 0;
    int clothColor = 0;
    int headDir = 0;
    int manner = 0;
    int karma = 0;
    int bodyState = 0;
    int healthState = 0;
    int effectState = 0;
    int pkState = 0;
    int clevel = 0;
    int xSize = 0;
    int ySize = 0;
    int state = 0;
    int headType = 0;
    int guildId = 0;
    int emblemVersion = 0;
    int charfont = 0;
    int tileX = 0;
    int tileY = 0;
    int dir = 0;
    u8 objectType = 0;
    bool hasPosition = false;
    bool positionIsFixed = false;
};

CGameActor* EnsureRuntimeActor(CGameMode& mode, u32 gid, bool preferPc = false);

int ScoreLegacyActorState(const RuntimeActorState& state, bool hasObjectType)
{
    int score = 0;

    if (state.gid != 0) {
        score += 2;
    }
    if (state.job >= 0 && state.job < 6000) {
        score += 4;
    } else {
        score -= 8;
    }
    if (state.speed > 0 && state.speed < 1000) {
        score += 2;
    } else {
        score -= 2;
    }
    if (state.sex >= 0 && state.sex <= 1) {
        score += 2;
    } else {
        score -= 2;
    }
    if (state.tileX > 0 && state.tileX < 512) {
        score += 2;
    } else {
        score -= 2;
    }
    if (state.tileY > 0 && state.tileY < 512) {
        score += 2;
    } else {
        score -= 2;
    }
    if (state.dir >= 0 && state.dir < 8) {
        score += 1;
    } else {
        score -= 1;
    }
    if (state.clevel >= 0 && state.clevel < 200) {
        score += 1;
    } else {
        score -= 1;
    }

    if (hasObjectType) {
        score += IsKnownObjectType(state.objectType) ? 2 : -4;
    }

    return score;
}

void UpdateRuntimeActorPosition(CGameMode& mode, u32 gid, int tileX, int tileY, int srcX = -1, int srcY = -1);
void ApplyRuntimeActorFixPosition(CGameMode& mode, u32 gid, int tileX, int tileY, bool preserveAction = false);

    bool FindActivePathSegmentForPacketView(const CPathInfo& path, u32 now, size_t* outStartIndex)
    {
        if (!outStartIndex || path.m_cells.size() < 2) {
            return false;
        }

        for (size_t index = 0; index + 1 < path.m_cells.size(); ++index) {
            if (now < path.m_cells[index + 1].arrivalTime) {
                *outStartIndex = index;
                return true;
            }
        }

        return false;
    }

    bool InterpolateRuntimeActorPathPosition(const CWorld* world, const CGameActor& actor, u32 now, vector3d* outPos)
    {
        if (!world || !outPos || actor.m_path.m_cells.empty()) {
            return false;
        }

        if (actor.m_path.m_cells.size() == 1) {
            const PathCell& cell = actor.m_path.m_cells.front();
            outPos->x = TileToWorldCoordX(world, cell.x);
            outPos->z = TileToWorldCoordZ(world, cell.y);
            outPos->y = ResolveActorHeight(world, outPos->x, outPos->z);
            return true;
        }

        if (now >= actor.m_path.m_cells.back().arrivalTime) {
            const PathCell& cell = actor.m_path.m_cells.back();
            outPos->x = TileToWorldCoordX(world, cell.x);
            outPos->z = TileToWorldCoordZ(world, cell.y);
            outPos->y = ResolveActorHeight(world, outPos->x, outPos->z);
            return true;
        }

        size_t startIndex = 0;
        if (!FindActivePathSegmentForPacketView(actor.m_path, now, &startIndex)) {
            return false;
        }

        const PathCell& startCell = actor.m_path.m_cells[startIndex];
        const PathCell& endCell = actor.m_path.m_cells[startIndex + 1];
        const u32 startTime = startCell.arrivalTime;
        const u32 endTime = endCell.arrivalTime;
        const float duration = static_cast<float>((std::max)(1u, endTime - startTime));
        const float ratio = static_cast<float>(now - startTime) / duration;
        const float clamped = (std::max)(0.0f, (std::min)(1.0f, ratio));

        const float startX = startIndex == 0 ? actor.m_moveStartPos.x : TileToWorldCoordX(world, startCell.x);
        const float startZ = startIndex == 0 ? actor.m_moveStartPos.z : TileToWorldCoordZ(world, startCell.y);
        const float endX = TileToWorldCoordX(world, endCell.x);
        const float endZ = TileToWorldCoordZ(world, endCell.y);

        outPos->x = startX + (endX - startX) * clamped;
        outPos->z = startZ + (endZ - startZ) * clamped;
        outPos->y = ResolveActorHeight(world, outPos->x, outPos->z);
        return true;
    }

void InitializeRuntimeActorDefaults(CGameActor* actor, u32 gid)
{
    if (!actor) {
        return;
    }

    actor->m_gid = gid;
    actor->m_isVisible = 1;
    actor->m_isPc = 0;
    actor->m_roty = 0.0f;
    actor->m_zoom = 1.0f;
    actor->m_speed = 150;
    actor->m_job = 0;
    actor->m_sex = 0;
    actor->m_bodyState = 0;
    actor->m_healthState = 0;
    actor->m_effectState = 0;
    actor->m_pkState = 0;
    actor->m_isSitting = 0;
    actor->m_clevel = 0;
    actor->m_xSize = 0;
    actor->m_ySize = 0;
    actor->m_shadowOn = 1;
    actor->m_shadowZoom = 1.0f;
    actor->m_headType = 0;
    actor->m_gdid = 0;
    actor->m_emblemVersion = 0;
    actor->m_charfont = 0;
    actor->m_objectType = 0;
    actor->m_actorType = 0;
    actor->m_bodyPalette = 0;
    actor->m_bodyStyle = 0;
    actor->m_birdEffect = nullptr;
    actor->m_moveSrcX = 0;
    actor->m_moveSrcY = 0;
    actor->m_moveDestX = 0;
    actor->m_moveDestY = 0;
    actor->m_moveStartTime = 0;
    actor->m_moveEndTime = 0;
    actor->m_isMoving = 0;
    actor->m_dist = 0.0f;
    actor->m_Hp = 0;
    actor->m_MaxHp = 0;
    actor->m_Sp = 0;
    actor->m_MaxSp = 0;
    actor->m_targetGid = 0;
    actor->m_willBeDead = 0;
    actor->m_vanishTime = 0;
    actor->m_stateId = 0;
    actor->m_oldstateId = 0;
    actor->m_isLieOnGround = 0;
    actor->m_isMotionFinished = 0;
    actor->m_isMotionFreezed = 0;
    actor->m_stateStartTick = timeGetTime();
    actor->m_motionType = 0;
    actor->m_motionSpeed = 1.0f;
    actor->m_modifyFactorOfmotionSpeed = 1.0f;
    actor->m_modifyFactorOfmotionSpeed2 = 1.0f;
    actor->m_attackMotion = -1.0f;
    actor->m_curAction = 0;
    actor->m_baseAction = 0;
    actor->m_curMotion = 0;
    actor->m_oldBaseAction = 0;
    actor->m_oldMotion = 0;
    actor->m_forceAct = 0;
    actor->m_forceMot = 0;
    actor->m_forceMaxMot = 0;
    actor->m_forceAnimSpeed = 0;
    actor->m_forceFinishedAct = 0;
    actor->m_forceFinishedMot = 0;
    actor->m_forceStartMot = 0;
    actor->m_isForceState = 0;
    actor->m_isForceAnimLoop = 0;
    actor->m_isForceAnimation = 0;
    actor->m_isForceAnimFinish = 0;
    actor->m_isForceState2 = 0;
    actor->m_isForceState3 = 0;
    actor->m_forceStateCnt = 0;
    actor->m_forceStateEndTick = 0;
    actor->m_sprRes = nullptr;
    actor->m_actRes = nullptr;
    actor->m_pos = vector3d{ 0.0f, 0.0f, 0.0f };
    actor->m_moveStartPos = actor->m_pos;
    actor->m_moveEndPos = actor->m_pos;
    actor->m_path.Reset();
    actor->m_msgEffectList.clear();

    if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
        pcActor->m_honor = 0;
        pcActor->m_virtue = 0;
        pcActor->m_headDir = 0;
        pcActor->m_head = 0;
        pcActor->m_headPalette = 0;
        pcActor->m_weapon = 0;
        pcActor->m_accessory = 0;
        pcActor->m_accessory2 = 0;
        pcActor->m_accessory3 = 0;
        pcActor->m_shield = 0;
        pcActor->InvalidateBillboard();
    }
}

bool IsLocalPlayerActor(const CGameMode& mode, u32 gid)
{
    if (gid == g_session.m_gid || gid == g_session.m_aid) {
        return true;
    }

    return mode.m_world && mode.m_world->m_player && mode.m_world->m_player->m_gid == gid;
}

CGameActor* FindRuntimeActorForVanish(CGameMode& mode, u32 gid)
{
    const auto it = mode.m_runtimeActors.find(gid);
    if (it != mode.m_runtimeActors.end()) {
        return it->second;
    }

    if (IsLocalPlayerActor(mode, gid) && mode.m_world && mode.m_world->m_player) {
        return mode.m_world->m_player;
    }

    return nullptr;
}

void BeginActorDeath(CGameMode& mode, CGameActor& actor, u32 gid)
{
    actor.m_isVisible = !actor.IsHidingOrCloaked();
    actor.m_vanishTime = 0;
    actor.m_willBeDead = 0;
    actor.SendMsg(&actor, 28, 0, 0, 0);

    if (mode.m_world && mode.m_world->m_player && mode.m_world->m_player->m_proceedTargetGid == gid) {
        mode.m_world->m_player->m_proceedTargetGid = 0;
    }

    if (CPc* pcActor = dynamic_cast<CPc*>(&actor)) {
        pcActor->InvalidateBillboard();
    }

    // Monsters keep the existing corpse hold + fade timing, but PCs should
    // remain visible on the ground until a later vanish/remove packet arrives.
    if (!IsLocalPlayerActor(mode, gid) && actor.m_isPc == 0) {
        actor.m_willBeDead = 1;
    }
}

bool IsElementalOwnerDead(CGameMode& mode, u32 ownerAid)
{
    if (const CGameActor* owner = FindRuntimeActorForVanish(mode, ownerAid)) {
        return owner->m_stateId == kGameActorDeathStateId;
    }
    const FRIEND_INFO* member = g_session.FindPartyMemberByAid(ownerAid);
    return member && member->partyMaxHp > 0 && member->partyHp == 0;
}

void BeginElementalDeathCorpse(CGameMode& mode, CGameActor& actor, u32 gid)
{
    if (actor.m_isElementalDeathCorpse) return;
    actor.m_isElementalDeathCorpse = true;
    actor.m_elementalRemoveAfterTick = 0;
    actor.m_elementalCorpseHoldUntilTick = 0;
    actor.m_Hp = 0;
    actor.m_Sp = 0;
    actor.m_isVisible = 1;
    actor.m_vanishTime = 0;
    actor.m_willBeAttackList.clear();
    actor.m_willBeAttackedList.clear();
    actor.m_isPlayHitWave = 0;
    actor.m_hitWaveName[0] = '\0';
    actor.SetState(kGameActorDeathStateId);
    actor.m_willBeDead = 1;
    actor.m_shouldAddPickInfo = 0;
    if (auto vitals = mode.m_companionVitals.find(gid); vitals != mode.m_companionVitals.end()) {
        vitals->second.hp = 0;
        vitals->second.sp = 0;
    }
    if (mode.m_ownedElementalGid == gid) mode.m_ownedElementalGid = 0;
    if (mode.m_world && mode.m_world->m_player && mode.m_world->m_player->m_proceedTargetGid == gid) {
        mode.m_world->m_player->m_proceedTargetGid = 0;
    }
    if (CPc* pc = dynamic_cast<CPc*>(&actor)) pc->InvalidateBillboard();
    DbgLog("[GameMode] elemental owner death gid=%u hp=0 sp=0 holdMs=%u\n", gid, kElementalCorpseHoldMs);
}

void BeginSummonerElementalDeaths(CGameMode& mode, u32 ownerGid)
{
    for (const auto& [gid, vitals] : mode.m_companionVitals) {
        if (vitals.ownerAid != ownerGid
            && !(IsLocalPlayerActor(mode, ownerGid) && IsLocalPlayerActor(mode, vitals.ownerAid))) continue;
        if (CGameActor* actor = FindRuntimeActorForVanish(mode, gid); actor && actor->m_objectType == 10) {
            BeginElementalDeathCorpse(mode, *actor, gid);
        }
    }
}

void HandleActorResurrection(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 8) {
        return;
    }

    const u32 gid = ReadLE32(packet.data + 2);
    if (gid == 0) {
        return;
    }

    if (CGameActor* actor = FindRuntimeActorForVanish(mode, gid)) {
        actor->SendMsg(actor, 98, 0, 0, 0);
    }

    if (IsLocalPlayerActor(mode, gid)) {
        mode.m_isOnQuest = 0;
        mode.m_isPlayerDead = 0;
        mode.m_waitingUseItemAck = 0;
    }

    DbgLog("[GameMode] resurrection gid=%u self=%d\n",
        gid,
        IsLocalPlayerActor(mode, gid) ? 1 : 0);
}

void LogActorPacketSample(const char* reason, const PacketView& packet)
{
    if (!packet.data || !reason) {
        return;
    }

    static std::map<u16, bool> loggedPacketIds;
    if (loggedPacketIds[packet.packetId]) {
        return;
    }
    loggedPacketIds[packet.packetId] = true;

    char hexBytes[3 * 24 + 1] = {};
    const int sampleBytes = (std::min)(static_cast<int>(packet.packetLength), 24);
    int cursor = 0;
    for (int i = 0; i < sampleBytes && cursor < static_cast<int>(sizeof(hexBytes)) - 4; ++i) {
        cursor += std::snprintf(hexBytes + cursor, sizeof(hexBytes) - cursor, "%02X%s",
            packet.data[i], (i + 1 < sampleBytes) ? " " : "");
    }

    DbgLog("[GamePacket] %s id=0x%04X len=%u sample=%s\n",
        reason, packet.packetId, packet.packetLength, hexBytes);
}

void LogDecodedActorOnce(const RuntimeActorState& state, bool isPc)
{
    static std::map<u32, bool> loggedActorIds;
    if (loggedActorIds[state.gid]) {
        return;
    }
    loggedActorIds[state.gid] = true;

    DbgLog("[GameMode] decoded actor pkt=0x%04X gid=%u job=%d objType=%u pc=%d pos=%d,%d dir=%d\n",
        state.packetId,
        state.gid,
        state.job,
        static_cast<unsigned int>(state.objectType),
        isPc ? 1 : 0,
        state.tileX,
        state.tileY,
        state.dir);
}

void LogActorPacketSeenOnce(const PacketView& packet)
{
    static std::map<u16, bool> loggedPacketIds;
    if (!packet.data || loggedPacketIds[packet.packetId]) {
        return;
    }
    loggedPacketIds[packet.packetId] = true;

    DbgLog("[GameMode] actor packet seen id=0x%04X len=%u\n",
        packet.packetId,
        packet.packetLength);
}

void ApplyRuntimeActorState(CGameMode& mode, const RuntimeActorState& state)
{
    const bool isPc = ShouldTreatActorAsPc(state.objectType, state.job);
    CGameActor* actor = EnsureRuntimeActor(
        mode,
        state.gid,
        isPc || ShouldUseSpriteBillboardActor(state.objectType, state.job));
    if (!actor) {
        return;
    }

    if (actor->m_isElementalDeathCorpse) actor->SendMsg(actor, 98, 0, 0, 0);
    actor->m_elementalRemoveAfterTick = 0;
    actor->m_elementalCorpseHoldUntilTick = 0;
    actor->m_isElementalDeathCorpse = false;
    const bool hadResolvedIdentity = actor->m_job != 0 || actor->m_objectType != 0 || actor->m_isPc != 0;
    // The first actor snapshot initializes visibility; it is not a hide transition.
    // Ground effects use actors that spawn invisible and must not emit a hiding flash.
    const int oldEffectState = hadResolvedIdentity ? actor->m_effectState : state.effectState;

    actor->m_speed = state.speed;
    actor->m_job = state.job;
    actor->m_sex = state.sex;
    actor->m_bodyState = state.bodyState;
    actor->m_healthState = state.healthState;
    actor->m_effectState = state.effectState;
    actor->m_pkState = state.pkState;
    actor->m_clevel = static_cast<u16>(state.clevel);
    actor->m_xSize = state.xSize;
    actor->m_ySize = state.ySize;
    actor->m_headType = state.headType;
    actor->m_gdid = state.guildId;
    actor->m_emblemVersion = state.emblemVersion;
    actor->m_charfont = static_cast<u16>(state.charfont);
    actor->m_objectType = state.objectType;
    actor->m_actorType = state.objectType;
    actor->m_isPc = isPc ? 1 : 0;
    actor->m_roty = PacketDirToRotationDegrees(state.dir);

    if (state.hasPosition) {
        if (state.positionIsFixed) {
            ApplyRuntimeActorFixPosition(mode, state.gid, state.tileX, state.tileY);
        } else {
            UpdateRuntimeActorPosition(mode, state.gid, state.tileX, state.tileY);
        }
        mode.m_actorPosList[state.gid] = CellPos{state.tileX, state.tileY};
    }

    const bool localPlayer = IsLocalPlayerActor(mode, state.gid);

    if (localPlayer && IsEffectStatePushCart(state.effectState)) {
        UpdateKnownLocalCartState(true, state.effectState);
    }

    RefreshActorEffectStatePresentation(actor, oldEffectState);
    if (localPlayer && IsEffectStatePushCartChanged(actor->m_effectState, oldEffectState)) {
        InvalidateCartUi();
    }
    if (localPlayer) {
        ApplyPendingLocalCartState(mode);
    }

    if (isPc) {
        mode.m_lastPcGid = state.gid;
    } else {
        mode.m_lastMonGid = state.gid;
    }

    if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
        pcActor->m_honor = state.manner;
        pcActor->m_virtue = state.karma;
        pcActor->m_headDir = state.headDir;
        pcActor->m_head = isPc ? state.hairStyle : 0;
        pcActor->m_headPalette = isPc ? state.hairColor : 0;
        pcActor->m_weapon = isPc ? state.weapon : 0;
        pcActor->m_shield = isPc ? state.shield : 0;
        pcActor->m_accessory = isPc ? state.headBottom : 0;
        pcActor->m_accessory2 = isPc ? state.headTop : 0;
        pcActor->m_accessory3 = isPc ? state.headMid : 0;
        pcActor->m_bodyPalette = isPc ? state.clothColor : 0;
        // These legacy spawn/walk packets omit body style. Preserve the style
        // received through LOOK_BODY2 instead of resetting it during movement.
    }

    if (!hadResolvedIdentity && !isPc && actor->m_objectType == 6) {
        const auto cachedNameIt = mode.m_actorNameListByGID.find(state.gid);
        if (cachedNameIt == mode.m_actorNameListByGID.end() || cachedNameIt->second.name.empty()) {
            SendActorNameRequestIfNeeded(mode, state.gid);
        }
    }

    if (state.state == 1) {
        actor->SendMsg(actor, 28, 0, 0, 0);
        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->InvalidateBillboard();
        }
    } else if (state.state == 2) {
        StartSitStandAnimation(actor, true);
    } else if (actor->m_isSitting != 0) {
        StartSitStandAnimation(actor, false);
    } else if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
        pcActor->InvalidateBillboard();
    }
}

void SeedMoveOnlyRemotePcAppearance(CGameActor* actor)
{
    CPc* pcActor = dynamic_cast<CPc*>(actor);
    if (!actor || !pcActor) {
        return;
    }

    actor->m_isPc = 1;
    actor->m_job = 0;
    actor->m_sex = 0;
    actor->m_bodyState = 0;
    actor->m_healthState = 0;
    actor->m_effectState = 0;
    actor->m_pkState = 0;
    actor->m_clevel = 1;
    actor->m_xSize = 5;
    actor->m_ySize = 5;
    actor->m_headType = 0;
    actor->m_objectType = 0;
    actor->m_actorType = 0;
    actor->m_bodyPalette = 0;

    pcActor->m_honor = 0;
    pcActor->m_virtue = 0;
    pcActor->m_headDir = 0;
    pcActor->m_head = 0;
    pcActor->m_headPalette = 0;
    pcActor->m_weapon = 0;
    pcActor->m_shield = 0;
    pcActor->m_accessory = 0;
    pcActor->m_accessory2 = 0;
    pcActor->m_accessory3 = 0;
}

bool DecodeActorIdleOrSpawnPacket(const PacketView& packet, RuntimeActorState& outState)
{
    if (!packet.data) {
        return false;
    }

    const ro::net::MapReceiveProfile& receiveProfile = ro::net::GetActiveMapReceiveProfile();

    if (packet.packetId == receiveProfile.actorSpawnLegacyNpc) {
        if (packet.packetLength < 42u) {
            LogActorPacketSample("short legacy non-player spawn packet", packet);
            return false;
        }

        outState = {};
        outState.packetId = packet.packetId;
        outState.objectType = packet.data[2];
        outState.gid = ReadLE32(packet.data + 3);
        outState.speed = ReadLE16(packet.data + 7);
        outState.bodyState = ReadLE16(packet.data + 9);
        outState.healthState = ReadLE16(packet.data + 11);
        outState.effectState = ReadLE16(packet.data + 13);
        outState.hairStyle = ReadLE16(packet.data + 15);
        outState.weapon = ReadLE16(packet.data + 17);
        outState.headBottom = ReadLE16(packet.data + 19);
        outState.job = ReadLE16(packet.data + 21);
        outState.shield = ReadLE16(packet.data + 23);
        outState.headTop = ReadLE16(packet.data + 25);
        outState.headMid = ReadLE16(packet.data + 27);
        outState.hairColor = ReadLE16(packet.data + 29);
        outState.clothColor = ReadLE16(packet.data + 31);
        outState.headDir = ReadLE16(packet.data + 33);
        outState.headType = outState.hairStyle;
        outState.karma = packet.data[35];
        outState.pkState = packet.data[35];
        outState.sex = packet.data[36];
        DecodePosDir(packet.data + 37, outState.tileX, outState.tileY, outState.dir);
        outState.hasPosition = true;
        outState.positionIsFixed = true;
        return true;
    }

    if (packet.packetId == receiveProfile.actorSpawnLegacyIdle
        || packet.packetId == receiveProfile.actorSpawnLegacySpawn
        || packet.packetId == receiveProfile.actorSpawnLegacyIdleShifted
        || packet.packetId == receiveProfile.actorSpawnLegacySpawnShifted) {
        const bool isIdle = packet.packetId == receiveProfile.actorSpawnLegacyIdle
            || packet.packetId == receiveProfile.actorSpawnLegacyIdleShifted;
        const size_t minimumLength = isIdle ? 54u : 53u;
        if (packet.packetLength < minimumLength) {
            LogActorPacketSample("short legacy player idle/spawn packet", packet);
            return false;
        }

        auto decodeLegacyCandidate = [&](size_t shift, bool hasObjectType, RuntimeActorState& state) {
            const size_t levelOffset = isIdle ? (52u + shift) : (51u + shift);
            const size_t stateOffset = isIdle ? (51u + shift) : 0u;
            const u16 option = ReadLE16(packet.data + 12 + shift);
            const u16 opt3 = ReadLE16(packet.data + 42 + shift);

            state = {};
            state.packetId = packet.packetId;
            state.objectType = hasObjectType ? packet.data[2] : 0;
            state.gid = ReadLE32(packet.data + 2 + shift);
            state.speed = ReadLE16(packet.data + 6 + shift);
            state.bodyState = ReadLE16(packet.data + 8 + shift);
            state.healthState = ReadLE16(packet.data + 10 + shift);
            state.effectState = ResolveSnapshotEffectState(option, opt3);
            state.job = ReadLE16(packet.data + 14 + shift);
            state.hairStyle = ReadLE16(packet.data + 16 + shift);
            state.weapon = ReadLE16(packet.data + 18 + shift);
            state.headBottom = ReadLE16(packet.data + 20 + shift);
            state.shield = ReadLE16(packet.data + 22 + shift);
            state.headTop = ReadLE16(packet.data + 24 + shift);
            state.headMid = ReadLE16(packet.data + 26 + shift);
            state.hairColor = ReadLE16(packet.data + 28 + shift);
            state.clothColor = ReadLE16(packet.data + 30 + shift);
            state.headDir = ReadLE16(packet.data + 32 + shift);
            state.headType = state.hairStyle;
            state.guildId = static_cast<int>(ReadLE32(packet.data + 34 + shift));
            state.emblemVersion = ReadLE16(packet.data + 38 + shift);
            state.manner = ReadLE16(packet.data + 40 + shift);
            state.karma = packet.data[44 + shift];
            state.pkState = packet.data[44 + shift];
            state.sex = packet.data[45 + shift];
            state.xSize = packet.data[49 + shift];
            state.ySize = packet.data[50 + shift];
            state.state = isIdle ? packet.data[stateOffset] : 0;
            state.clevel = ReadLE16(packet.data + levelOffset);
            DecodePosDir(packet.data + 46 + shift, state.tileX, state.tileY, state.dir);
            state.hasPosition = true;
            state.positionIsFixed = true;
        };

        RuntimeActorState classicState;
        decodeLegacyCandidate(0, false, classicState);

        const bool canUseShiftedLegacyLayout =
            (packet.packetId == receiveProfile.actorSpawnLegacyIdle || packet.packetId == receiveProfile.actorSpawnLegacySpawn) &&
            packet.packetLength >= (minimumLength + 1u) &&
            IsKnownObjectType(packet.data[2]);

        if (!canUseShiftedLegacyLayout) {
            outState = classicState;
            return true;
        }

        RuntimeActorState shiftedState;
        decodeLegacyCandidate(1, true, shiftedState);

        if (ScoreLegacyActorState(shiftedState, true) >= ScoreLegacyActorState(classicState, false)) {
            outState = shiftedState;
        } else {
            outState = classicState;
        }
        return true;
    }

    if (packet.packetId == receiveProfile.actorSpawnVariableSpawn
        || packet.packetId == receiveProfile.actorSpawnVariableIdle
        || packet.packetId == receiveProfile.actorSpawnVariableSpawnRobe
        || packet.packetId == receiveProfile.actorSpawnVariableIdleRobe) {
        const bool hasRobe = packet.packetId == receiveProfile.actorSpawnVariableSpawnRobe
            || packet.packetId == receiveProfile.actorSpawnVariableIdleRobe;
        const bool isIdle = packet.packetId == receiveProfile.actorSpawnVariableIdle
            || packet.packetId == receiveProfile.actorSpawnVariableIdleRobe;
        const size_t minimumLength = hasRobe ? (isIdle ? 65u : 64u) : (isIdle ? 63u : 62u);
        if (packet.packetLength < minimumLength) {
            LogActorPacketSample("short variable player idle/spawn packet", packet);
            return false;
        }

        const size_t guildOffset = hasRobe ? 41u : 39u;
        const size_t emblemOffset = hasRobe ? 45u : 43u;
        const size_t mannerOffset = hasRobe ? 47u : 45u;
        const size_t opt3Offset = hasRobe ? 49u : 47u;
        const size_t karmaOffset = hasRobe ? 53u : 51u;
        const size_t sexOffset = hasRobe ? 54u : 52u;
        const size_t posOffset = hasRobe ? 55u : 53u;
        const size_t xSizeOffset = hasRobe ? 58u : 56u;
        const size_t ySizeOffset = hasRobe ? 59u : 57u;
        const size_t stateOffset = hasRobe ? 60u : 58u;
        const size_t levelOffset = hasRobe ? (isIdle ? 61u : 60u) : (isIdle ? 59u : 58u);

        const u32 option = ReadLE32(packet.data + 15);
        const u32 opt3 = ReadLE32(packet.data + opt3Offset);

        outState = {};
        outState.packetId = packet.packetId;
        outState.objectType = packet.data[4];
        outState.gid = ReadLE32(packet.data + 5);
        outState.speed = ReadLE16(packet.data + 9);
        outState.bodyState = ReadLE16(packet.data + 11);
        outState.healthState = ReadLE16(packet.data + 13);
        outState.effectState = ResolveSnapshotEffectState(option, opt3);
        outState.job = ReadLE16(packet.data + 19);
        outState.hairStyle = ReadLE16(packet.data + 21);
        outState.weapon = ReadLE16(packet.data + 23);
        outState.shield = ReadLE16(packet.data + 25);
        outState.headBottom = ReadLE16(packet.data + 27);
        outState.headTop = ReadLE16(packet.data + 29);
        outState.headMid = ReadLE16(packet.data + 31);
        outState.hairColor = ReadLE16(packet.data + 33);
        outState.clothColor = ReadLE16(packet.data + 35);
        outState.headDir = ReadLE16(packet.data + 37);
        outState.headType = outState.hairStyle;
        outState.guildId = static_cast<int>(ReadLE32(packet.data + guildOffset));
        outState.emblemVersion = ReadLE16(packet.data + emblemOffset);
        outState.manner = ReadLE16(packet.data + mannerOffset);
        outState.karma = packet.data[karmaOffset];
        outState.pkState = packet.data[karmaOffset];
        outState.sex = packet.data[sexOffset];
        outState.clevel = ReadLE16(packet.data + levelOffset);
        outState.state = isIdle ? packet.data[stateOffset] : 0;
        outState.xSize = packet.data[xSizeOffset];
        outState.ySize = packet.data[ySizeOffset];
        DecodePosDir(packet.data + posOffset, outState.tileX, outState.tileY, outState.dir);
        outState.hasPosition = true;
        outState.positionIsFixed = true;
        return true;
    }

    if (packet.packetId != receiveProfile.actorSpawnModernIdle
        && packet.packetId != receiveProfile.actorSpawnModernSpawn
        && packet.packetId != receiveProfile.actorSpawnModernSpawnFont
        && packet.packetId != receiveProfile.actorSpawnModernIdleFont) {
        return false;
    }

    const bool hasFont = packet.packetId == receiveProfile.actorSpawnModernSpawnFont
        || packet.packetId == receiveProfile.actorSpawnModernIdleFont;
    const bool isIdle = packet.packetId == receiveProfile.actorSpawnModernIdle
        || packet.packetId == receiveProfile.actorSpawnModernIdleFont;
    const size_t gidOffset = 2;
    const size_t speedOffset = 6;
    const size_t opt1Offset = 8;
    const size_t opt2Offset = 10;
    const size_t optionOffset = 12;
    const size_t jobOffset = 16;
    const size_t hairStyleOffset = 18;
    const size_t weaponOffset = 20;
    const size_t shieldOffset = 22;
    const size_t headBottomOffset = 24;
    const size_t headTopOffset = 26;
    const size_t headMidOffset = 28;
    const size_t hairColorOffset = 30;
    const size_t clothColorOffset = 32;
    const size_t headDirOffset = 34;
    const size_t guildOffset = 36;
    const size_t emblemOffset = 40;
    const size_t mannerOffset = 42;
    const size_t opt3Offset = 44;
    const size_t karmaOffset = 48;
    const size_t sexOffset = 49;
    const size_t posOffset = 50;
    const size_t xSizeOffset = 53;
    const size_t ySizeOffset = 54;
    const size_t stateOffset = 55;
    const size_t levelOffset = isIdle ? 56 : 55;
    const size_t fontOffset = isIdle ? 58 : 57;

    const size_t minimumLength = hasFont ? (fontOffset + 2) : (levelOffset + 2);
    if (packet.packetLength < minimumLength) {
        LogActorPacketSample("short player idle/spawn packet", packet);
        return false;
    }

    const u32 option = ReadLE32(packet.data + optionOffset);
    const u32 opt3 = ReadLE32(packet.data + opt3Offset);

    outState = {};
    outState.packetId = packet.packetId;
    outState.objectType = 0;
    outState.gid = ReadLE32(packet.data + gidOffset);
    outState.speed = ReadLE16(packet.data + speedOffset);
    outState.bodyState = ReadLE16(packet.data + opt1Offset);
    outState.healthState = ReadLE16(packet.data + opt2Offset);
    outState.effectState = ResolveSnapshotEffectState(option, opt3);
    outState.pkState = packet.data[karmaOffset];
    outState.job = ReadLE16(packet.data + jobOffset);
    outState.hairStyle = ReadLE16(packet.data + hairStyleOffset);
    outState.weapon = ReadLE16(packet.data + weaponOffset);
    outState.shield = ReadLE16(packet.data + shieldOffset);
    outState.headBottom = ReadLE16(packet.data + headBottomOffset);
    outState.headTop = ReadLE16(packet.data + headTopOffset);
    outState.headMid = ReadLE16(packet.data + headMidOffset);
    outState.hairColor = ReadLE16(packet.data + hairColorOffset);
    outState.clothColor = ReadLE16(packet.data + clothColorOffset);
    outState.headDir = ReadLE16(packet.data + headDirOffset);
    outState.headType = outState.hairStyle;
    outState.sex = packet.data[sexOffset];
    outState.guildId = static_cast<int>(ReadLE32(packet.data + guildOffset));
    outState.emblemVersion = ReadLE16(packet.data + emblemOffset);
    outState.manner = ReadLE16(packet.data + mannerOffset);
    outState.karma = packet.data[karmaOffset];
    outState.clevel = ReadLE16(packet.data + levelOffset);
    outState.state = isIdle ? packet.data[stateOffset] : 0;
    outState.charfont = hasFont ? ReadLE16(packet.data + fontOffset) : 0;
    outState.xSize = packet.data[xSizeOffset];
    outState.ySize = packet.data[ySizeOffset];
    DecodePosDir(packet.data + posOffset, outState.tileX, outState.tileY, outState.dir);
    outState.hasPosition = true;
    outState.positionIsFixed = true;
    return true;
}

bool DecodeActorWalkingPacket(const PacketView& packet, RuntimeActorState& outState)
{
    if (!packet.data) {
        return false;
    }

    const ro::net::MapReceiveProfile& receiveProfile = ro::net::GetActiveMapReceiveProfile();

    if (packet.packetId == receiveProfile.actorMoveLegacy || packet.packetId == receiveProfile.actorMoveLegacyShifted) {
        if (packet.packetLength < 60u) {
            LogActorPacketSample("short legacy player walking packet", packet);
            return false;
        }

        auto decodeLegacyMoveCandidate = [&](size_t shift, bool hasObjectType, RuntimeActorState& state) {
            const u16 option = ReadLE16(packet.data + 12 + shift);

            state = {};
            state.packetId = packet.packetId;
            state.objectType = hasObjectType ? packet.data[2] : 0;
            state.gid = ReadLE32(packet.data + 2 + shift);
            state.speed = ReadLE16(packet.data + 6 + shift);
            state.bodyState = ReadLE16(packet.data + 8 + shift);
            state.healthState = ReadLE16(packet.data + 10 + shift);
            state.effectState = option;
            state.job = ReadLE16(packet.data + 14 + shift);
            state.hairStyle = ReadLE16(packet.data + 16 + shift);
            state.weapon = ReadLE16(packet.data + 18 + shift);
            state.headBottom = ReadLE16(packet.data + 20 + shift);
            state.shield = ReadLE16(packet.data + 26 + shift);
            state.headTop = ReadLE16(packet.data + 28 + shift);
            state.headMid = ReadLE16(packet.data + 30 + shift);
            state.hairColor = ReadLE16(packet.data + 32 + shift);
            state.clothColor = ReadLE16(packet.data + 34 + shift);
            state.headDir = ReadLE16(packet.data + 36 + shift);
            state.headType = state.hairStyle;
            state.guildId = static_cast<int>(ReadLE32(packet.data + 38 + shift));
            state.emblemVersion = ReadLE16(packet.data + 42 + shift);
            state.manner = ReadLE16(packet.data + 44 + shift);
            state.karma = packet.data[48 + shift];
            state.pkState = packet.data[48 + shift];
            state.sex = packet.data[49 + shift];
            state.xSize = packet.data[56 + shift];
            state.ySize = packet.data[57 + shift];
            state.clevel = ReadLE16(packet.data + 58 + shift);

            int srcX = 0;
            int srcY = 0;
            int dstX = 0;
            int dstY = 0;
            int srcDir = 0;
            int dstDir = 0;
            DecodeSrcDst(packet.data + 50 + shift, srcX, srcY, dstX, dstY, srcDir, dstDir);
            state.tileX = dstX;
            state.tileY = dstY;
            state.dir = dstDir;
            state.hasPosition = true;
        };

        RuntimeActorState classicState;
        decodeLegacyMoveCandidate(0, false, classicState);

        const bool canUseShiftedLegacyLayout =
            packet.packetId == receiveProfile.actorMoveLegacy &&
            packet.packetLength >= 61u &&
            IsKnownObjectType(packet.data[2]);

        if (!canUseShiftedLegacyLayout) {
            outState = classicState;
            return true;
        }

        RuntimeActorState shiftedState;
        decodeLegacyMoveCandidate(1, true, shiftedState);
        if (ScoreLegacyActorState(shiftedState, true) >= ScoreLegacyActorState(classicState, false)) {
            outState = shiftedState;
        } else {
            outState = classicState;
        }
        return true;
    }

    if (packet.packetId == receiveProfile.actorMoveVariable || packet.packetId == receiveProfile.actorMoveVariableRobe) {
        const bool hasRobe = packet.packetId == receiveProfile.actorMoveVariableRobe;
        const size_t minimumLength = hasRobe ? 71u : 69u;
        if (packet.packetLength < minimumLength) {
            LogActorPacketSample("short variable player walking packet", packet);
            return false;
        }

        const size_t guildOffset = hasRobe ? 45u : 43u;
        const size_t emblemOffset = hasRobe ? 49u : 47u;
        const size_t mannerOffset = hasRobe ? 51u : 49u;
        const size_t opt3Offset = hasRobe ? 53u : 51u;
        const size_t karmaOffset = hasRobe ? 57u : 55u;
        const size_t sexOffset = hasRobe ? 58u : 56u;
        const size_t moveOffset = hasRobe ? 59u : 57u;
        const size_t xSizeOffset = hasRobe ? 65u : 63u;
        const size_t ySizeOffset = hasRobe ? 66u : 64u;
        const size_t levelOffset = hasRobe ? 67u : 65u;

        const u32 option = ReadLE32(packet.data + 15);
        const u32 opt3 = ReadLE32(packet.data + opt3Offset);

        outState = {};
        outState.packetId = packet.packetId;
        outState.objectType = packet.data[4];
        outState.gid = ReadLE32(packet.data + 5);
        outState.speed = ReadLE16(packet.data + 9);
        outState.bodyState = ReadLE16(packet.data + 11);
        outState.healthState = ReadLE16(packet.data + 13);
        outState.effectState = ResolveSnapshotEffectState(option, opt3);
        outState.job = ReadLE16(packet.data + 19);
        outState.hairStyle = ReadLE16(packet.data + 21);
        outState.weapon = ReadLE16(packet.data + 23);
        outState.shield = ReadLE16(packet.data + 25);
        outState.headBottom = ReadLE16(packet.data + 27);
        outState.headTop = ReadLE16(packet.data + 33);
        outState.headMid = ReadLE16(packet.data + 35);
        outState.hairColor = ReadLE16(packet.data + 37);
        outState.clothColor = ReadLE16(packet.data + 39);
        outState.headDir = ReadLE16(packet.data + 41);
        outState.headType = outState.hairStyle;
        outState.guildId = static_cast<int>(ReadLE32(packet.data + guildOffset));
        outState.emblemVersion = ReadLE16(packet.data + emblemOffset);
        outState.manner = ReadLE16(packet.data + mannerOffset);
        outState.karma = packet.data[karmaOffset];
        outState.pkState = packet.data[karmaOffset];
        outState.sex = packet.data[sexOffset];
        outState.xSize = packet.data[xSizeOffset];
        outState.ySize = packet.data[ySizeOffset];
        outState.clevel = ReadLE16(packet.data + levelOffset);

        int srcX = 0;
        int srcY = 0;
        int dstX = 0;
        int dstY = 0;
        int srcDir = 0;
        int dstDir = 0;
        DecodeSrcDst(packet.data + moveOffset, srcX, srcY, dstX, dstY, srcDir, dstDir);
        outState.tileX = dstX;
        outState.tileY = dstY;
        outState.dir = dstDir;
        outState.hasPosition = true;
        return true;
    }

    if (packet.packetId != receiveProfile.actorMoveModern && packet.packetId != receiveProfile.actorMoveModernFont) {
        return false;
    }

    const bool hasFont = packet.packetId == receiveProfile.actorMoveModernFont;
    const size_t minimumLength = hasFont ? 67 : 65;
    if (packet.packetLength < minimumLength) {
        if (packet.packetId == receiveProfile.actorMoveModern || packet.packetId == receiveProfile.actorMoveModernFont) {
            LogActorPacketSample("short player walking packet", packet);
        }
        return false;
    }

    outState = {};
    outState.packetId = packet.packetId;
    outState.objectType = packet.data[2];
    outState.gid = ReadLE32(packet.data + 3);
    outState.speed = ReadLE16(packet.data + 7);
    outState.bodyState = ReadLE16(packet.data + 9);
    outState.healthState = ReadLE16(packet.data + 11);
    const u32 option = ReadLE32(packet.data + 13);
    const u32 opt3 = ReadLE32(packet.data + 49);
    outState.effectState = ResolveSnapshotEffectState(option, opt3);
    outState.job = ReadLE16(packet.data + 17);
    outState.hairStyle = ReadLE16(packet.data + 19);
    outState.weapon = ReadLE16(packet.data + 21);
    outState.shield = ReadLE16(packet.data + 23);
    outState.headBottom = ReadLE16(packet.data + 25);
    outState.headTop = ReadLE16(packet.data + 31);
    outState.headMid = ReadLE16(packet.data + 33);
    outState.hairColor = ReadLE16(packet.data + 35);
    outState.clothColor = ReadLE16(packet.data + 37);
    outState.headDir = ReadLE16(packet.data + 39);
    outState.headType = outState.hairStyle;
    outState.guildId = static_cast<int>(ReadLE32(packet.data + 41));
    outState.emblemVersion = ReadLE16(packet.data + 45);
    outState.manner = ReadLE16(packet.data + 47);
    outState.karma = packet.data[53];
    outState.pkState = packet.data[53];
    outState.sex = packet.data[54];
    outState.xSize = packet.data[61];
    outState.ySize = packet.data[62];
    outState.clevel = ReadLE16(packet.data + 63);
    outState.charfont = hasFont ? ReadLE16(packet.data + 65) : 0;

    int srcX = 0;
    int srcY = 0;
    int dstX = 0;
    int dstY = 0;
    int srcDir = 0;
    int dstDir = 0;
    DecodeSrcDst(packet.data + 55, srcX, srcY, dstX, dstY, srcDir, dstDir);
    outState.tileX = dstX;
    outState.tileY = dstY;
    outState.dir = dstDir;
    outState.hasPosition = true;
    return true;
}

void HandleActorDirection(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 9) {
        return;
    }

    const u32 gid = ReadLE32(packet.data + 2);
    const u16 headDir = ReadLE16(packet.data + 6);
    const u8 dir = packet.data[8] & 7;

    mode.m_aidList[gid] = GetTickCount();

    CGameActor* actor = EnsureRuntimeActor(mode, gid);
    if (!actor) {
        return;
    }

    actor->m_roty = PacketDirToRotationDegrees(dir);
    if (actor->m_isSitting != 0) {
        const int baseAction = (actor->m_isPc != 0) ? 16 : 0;
        const int resolvedAction = baseAction + ((static_cast<int>(dir) + 4) & 7);
        actor->m_baseAction = baseAction;
        actor->m_curAction = resolvedAction;
        actor->m_oldBaseAction = baseAction;
        actor->m_oldMotion = actor->m_curMotion;
    }

    if (CPc* pc = dynamic_cast<CPc*>(actor)) {
        pc->m_headDir = (std::max)(0, (std::min)(static_cast<int>(headDir), 2));
        if (!pc->m_isMoving && (pc->m_isSitting != 0 || pc->m_baseAction == 0 || pc->m_baseAction == 16)) {
            pc->m_curMotion = pc->m_headDir;
            pc->m_oldMotion = pc->m_headDir;
        }
        pc->InvalidateBillboard();
    }

    if (IsLocalPlayerActor(mode, gid)) {
        g_session.SetPlayerPosDir(g_session.m_playerPosX, g_session.m_playerPosY, dir);
    }
}

void HandleCartInfo(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 14) {
        return;
    }

    const u16 count = ReadLE16(packet.data + 2);
    const u16 maxCount = ReadLE16(packet.data + 4);
    const u32 weight = ReadLE32(packet.data + 6);
    const u32 maxWeight = ReadLE32(packet.data + 10);
    UpdateKnownLocalCartState(true);
    ApplyPendingLocalCartState(mode);
    DbgLog("[GameMode] cart info count=%u/%u weight=%u/%u\n",
        static_cast<unsigned int>(count),
        static_cast<unsigned int>(maxCount),
        static_cast<unsigned int>(weight),
        static_cast<unsigned int>(maxWeight));
}

void HandleCartOff(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 2) {
        return;
    }

    UpdateKnownLocalCartState(false);
    ApplyPendingLocalCartState(mode);
    InvalidateCartUi();
    DbgLog("[GameMode] cart cleared\n");
}

void HandleActorStateChange(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data) {
        return;
    }

    if (mode.m_mapLoadingStage != CGameMode::MapLoading_None) {
        mode.m_lastActorBootstrapPacketTick = GetTickCount();
    }

    u32 gid = 0;
    int bodyState = 0;
    int healthState = 0;
    int effectState = 0;
    int pkState = 0;

    if (!ro::net::IsActiveActorStateChangeExtendedPacket(packet.packetId)) {
        if (packet.packetLength < 13) {
            return;
        }

        gid = ReadLE32(packet.data + 2);
        bodyState = ReadLE16(packet.data + 6);
        healthState = ReadLE16(packet.data + 8);
        effectState = ReadLE16(packet.data + 10);
        pkState = packet.data[12];
    } else {
        if (packet.packetLength < 15) {
            return;
        }

        gid = ReadLE32(packet.data + 2);
        bodyState = ReadLE16(packet.data + 6);
        healthState = ReadLE16(packet.data + 8);
        effectState = static_cast<int>(ReadLE32(packet.data + 10));
        pkState = packet.data[14];
    }

    mode.m_aidList[gid] = GetTickCount();

    CGameActor* actor = EnsureRuntimeActor(mode, gid);
    if (!actor) {
        return;
    }

    const int oldEffectState = actor->m_effectState;
    const int oldBodyState = actor->m_bodyState;
    const int oldHealthState = actor->m_healthState;

    actor->m_bodyState = bodyState;
    actor->m_healthState = healthState;
    actor->m_effectState = effectState;
    actor->m_pkState = pkState;
    const auto isStoneCurse = [](int state) {
        return state == kActorBodyStateStoneWait || state == kActorBodyStateStone;
    };
    if (isStoneCurse(bodyState) && !isStoneCurse(oldBodyState)) {
        TryPlayEffectWaveAtPosition(actor->m_pos, "data\\wav\\_stonecurse.wav");
    } else if (bodyState == kActorBodyStateStun && oldBodyState != kActorBodyStateStun) {
        TryPlayEffectWaveAtPosition(actor->m_pos, "data\\wav\\effect\\_stun.wav");
    }
    if (bodyState != oldBodyState) {
        if (bodyState == kActorBodyStateFreeze) {
            TryPlayEffectWaveAtPosition(actor->m_pos, "data\\wav\\effect\\hunter_freezingtrap.wav");
        } else if (oldBodyState == kActorBodyStateFreeze) {
            actor->LaunchEffect(kRagEffectFrostbiteFinish);
        }
    }
    if ((healthState & kActorHealthStateBlindMask) != 0 && (oldHealthState & kActorHealthStateBlindMask) == 0) {
        TryPlayEffectWaveAtPosition(actor->m_pos, "data\\wav\\effect\\_blind.wav");
    }
    if (actor->IsPoisonStatusActive() && (oldHealthState & kActorHealthStatePoisonMask) == 0) {
        TryPlayEffectWaveAtPosition(actor->m_pos, "data\\wav\\effect\\ef_poisonattack.wav");
    }
    const bool localPlayer = IsLocalPlayerActor(mode, gid);
    if (localPlayer) {
        UpdateKnownLocalCartState(IsEffectStatePushCart(effectState), effectState);
    }
    RefreshActorEffectStatePresentation(actor, oldEffectState);
    if (localPlayer && IsEffectStatePushCartChanged(actor->m_effectState, oldEffectState)) {
        InvalidateCartUi();
    }
    if (localPlayer) {
        ApplyPendingLocalCartState(mode);
    }

    if (IsLocalActorId(gid)
        && IsPendingLocalHideSkillRequestActive(timeGetTime())
        && HasEffectStateFlag(actor->m_effectState, g_pendingLocalHideSkillRequest.mask) == g_pendingLocalHideSkillRequest.expectedActive) {
        ClearPendingLocalHideSkillRequest();
    }
}

CGameActor* EnsureRuntimeActor(CGameMode& mode, u32 gid, bool preferPc)
{
    if (IsLocalPlayerActor(mode, gid) && mode.m_world && mode.m_world->m_player) {
        return mode.m_world->m_player;
    }

    const auto it = mode.m_runtimeActors.find(gid);
    if (it != mode.m_runtimeActors.end()) {
        if (preferPc && !dynamic_cast<CPc*>(it->second)) {
            CGameActor* existing = it->second;
            CPc* upgraded = new CPc();
            if (!upgraded) {
                return existing;
            }

            const std::list<CMsgEffect*> preservedMsgEffects = existing->m_msgEffectList;
            CMsgEffect* const preservedBirdEffect = existing->m_birdEffect;
            CMsgEffect* const preservedCartEffect = existing->m_cartEffect;
            CMsgEffect* const preservedLastDamageNumber = existing->m_lastDamageNumberEffect;
            static_cast<CGameActor&>(*upgraded) = *existing;
            upgraded->m_birdEffect = preservedBirdEffect;
            upgraded->m_cartEffect = preservedCartEffect;
            upgraded->m_lastDamageNumberEffect = preservedLastDamageNumber;
            upgraded->m_effectList.clear();
            upgraded->m_castingEffects.clear();
            upgraded->m_beginSpellEffect = nullptr;
            upgraded->m_magicTargetEffect = nullptr;
            upgraded->m_msgEffectList = preservedMsgEffects;
            for (CMsgEffect* effect : upgraded->m_msgEffectList) {
                if (!effect) {
                    continue;
                }

                effect->m_masterActor = upgraded;
                effect->m_removedFromOwner = 0;
                if (effect == upgraded->m_cartEffect) {
                    effect->m_followInitialized = 0;
                    effect->m_followRenderInitialized = 0;
                    effect->m_followLastRenderFrame = 0;
                    effect->m_followRenderTick = 0;
                }
            }
            existing->m_birdEffect = nullptr;
            existing->m_cartEffect = nullptr;
            existing->m_lastDamageNumberEffect = nullptr;
            existing->m_msgEffectList.clear();
            existing->UnRegisterPos();
            delete existing;

            it->second = upgraded;
            upgraded->RegisterPos();
            DbgLog("[GameMode] upgraded runtime actor gid=%u to CPc\n", gid);
            return upgraded;
        }
        return it->second;
    }

    CGameActor* actor = preferPc
        ? static_cast<CGameActor*>(new CPc())
        : static_cast<CGameActor*>(new CGameActor());
    if (!actor) {
        return nullptr;
    }

    InitializeRuntimeActorDefaults(actor, gid);
    mode.m_runtimeActors.emplace(gid, actor);
    if (preferPc) {
        DbgLog("[GameMode] created runtime CPc gid=%u\n", gid);
    }
    return actor;
}

void UpdateRuntimeActorPosition(CGameMode& mode, u32 gid, int tileX, int tileY, int srcX, int srcY)
{
    CGameActor* actor = EnsureRuntimeActor(mode, gid);
    if (!actor) {
        return;
    }

    actor->m_isVisible = !actor->IsHidingOrCloaked();

    const bool traceRemoteMove = actor->m_isPc == 0;
    const u32 clientTickNow = GetTickCount();
    const u32 serverTickNow = g_session.GetServerTime();
    const int prevSrcX = actor->m_moveSrcX;
    const int prevSrcY = actor->m_moveSrcY;
    const int prevDstX = actor->m_moveDestX;
    const int prevDstY = actor->m_moveDestY;
    const u32 prevMoveStart = actor->m_moveStartTime;
    const u32 prevMoveEnd = actor->m_moveEndTime;
    const int prevIsMoving = actor->m_isMoving;
    const vector3d prevPos = actor->m_pos;

    if (actor->m_isMoving) {
        actor->ProcessState();
    }

    actor->UnRegisterPos();
    const bool isLocalPlayer = IsLocalPlayerActor(mode, gid);
    const bool keepInterpolatedMoveStart = isLocalPlayer && actor->m_isMoving;
    actor->m_moveSrcX = srcX >= 0 ? srcX : actor->m_moveDestX;
    actor->m_moveSrcY = srcY >= 0 ? srcY : actor->m_moveDestY;
    actor->m_moveDestX = tileX;
    actor->m_moveDestY = tileY;
    actor->m_lastTlvertX = tileX;
    actor->m_lastTlvertY = tileY;
    actor->m_path.Reset();

    actor->m_moveStartPos = actor->m_pos;
    if (!keepInterpolatedMoveStart && isLocalPlayer && srcX >= 0 && srcY >= 0 && mode.m_world) {
        const float srcWorldX = TileToWorldCoordX(mode.m_world, actor->m_moveSrcX);
        const float srcWorldZ = TileToWorldCoordZ(mode.m_world, actor->m_moveSrcY);
        actor->m_moveStartPos.x = srcWorldX;
        actor->m_moveStartPos.z = srcWorldZ;
        actor->m_moveStartPos.y = ResolveActorHeight(mode.m_world, srcWorldX, srcWorldZ);
    }
    const float worldX = TileToWorldCoordX(mode.m_world, tileX);
    const float worldZ = TileToWorldCoordZ(mode.m_world, tileY);
    actor->m_moveEndPos.x = worldX;
    actor->m_moveEndPos.z = worldZ;
    actor->m_moveEndPos.y = ResolveActorHeight(mode.m_world, worldX, worldZ);
    if (actor->m_moveStartPos.x == 0.0f && actor->m_moveStartPos.y == 0.0f && actor->m_moveStartPos.z == 0.0f) {
        actor->m_moveStartPos = actor->m_moveEndPos;
    }
    actor->m_moveStartTime = g_session.GetServerTime();
    actor->m_moveEndTime = actor->m_moveStartTime;

    if (mode.m_world && mode.m_world->m_attr) {
        g_pathFinder.SetMap(mode.m_world->m_attr);
        const int speed = static_cast<int>(actor->m_speed != 0 ? actor->m_speed : 150u);
        if (g_pathFinder.FindPath(actor->m_moveStartTime,
                actor->m_moveSrcX,
                actor->m_moveSrcY,
                tileX,
                tileY,
                0,
                0,
                speed,
                &actor->m_path)
            && actor->m_path.m_cells.size() >= 2) {
            actor->m_moveEndTime = actor->m_path.m_cells.back().arrivalTime;
        }
    }

    actor->m_isMoving = actor->m_moveEndTime > actor->m_moveStartTime;
    if (actor->m_isMoving) {
        actor->m_isSitting = 0;
        actor->SetState(kGameActorWalkStateId);
        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->m_headDir = 0;
            pcActor->InvalidateBillboard();
        }
    }
    if (!actor->m_isMoving) {
        actor->m_pos = actor->m_moveEndPos;
        actor->SetState(0);
    } else if (isLocalPlayer && actor->m_path.m_cells.size() >= 2) {
        if (!InterpolateRuntimeActorPathPosition(mode.m_world, *actor, g_session.GetServerTime(), &actor->m_pos)) {
            actor->m_pos = actor->m_moveStartPos;
        }
    } else {
        actor->m_pos = actor->m_moveStartPos;
    }
    actor->RegisterPos();

    if (traceRemoteMove) {
        RemoteMoveApplyTrace& trace = g_remoteMoveApplyTraceByGid[gid];
        const u32 clientDelta = trace.lastClientTick != 0 ? (clientTickNow - trace.lastClientTick) : 0;
        const u32 serverDelta = trace.lastServerTick != 0 ? (serverTickNow - trace.lastServerTick) : 0;
        DbgLog("[ActorMove] apply gid=%u pktSrc=%d,%d pktDst=%d,%d prevSrc=%d,%d prevDst=%d,%d prevMove=[%u..%u] prevMoving=%d prevPos=(%.2f,%.2f) serverNow=%u serverDelta=%u clientDelta=%u newMove=[%u..%u] newMoving=%d pathCells=%zu newPos=(%.2f,%.2f)\n",
            gid,
            srcX,
            srcY,
            tileX,
            tileY,
            prevSrcX,
            prevSrcY,
            prevDstX,
            prevDstY,
            static_cast<unsigned int>(prevMoveStart),
            static_cast<unsigned int>(prevMoveEnd),
            prevIsMoving,
            prevPos.x,
            prevPos.z,
            static_cast<unsigned int>(serverTickNow),
            static_cast<unsigned int>(serverDelta),
            static_cast<unsigned int>(clientDelta),
            static_cast<unsigned int>(actor->m_moveStartTime),
            static_cast<unsigned int>(actor->m_moveEndTime),
            actor->m_isMoving,
            actor->m_path.m_cells.size(),
            actor->m_pos.x,
            actor->m_pos.z);
        trace.lastClientTick = clientTickNow;
        trace.lastServerTick = serverTickNow;
    }
}

void ApplyRuntimeActorFixPosition(CGameMode& mode, u32 gid, int tileX, int tileY, bool preserveAction)
{
    CGameActor* actor = EnsureRuntimeActor(mode, gid);
    if (!actor) {
        return;
    }

    actor->m_isVisible = !actor->IsHidingOrCloaked();

    actor->UnRegisterPos();
    actor->m_moveSrcX = tileX;
    actor->m_moveSrcY = tileY;
    actor->m_moveDestX = tileX;
    actor->m_moveDestY = tileY;
    actor->m_lastTlvertX = tileX;
    actor->m_lastTlvertY = tileY;
    actor->m_path.Reset();

    const float worldX = TileToWorldCoordX(mode.m_world, tileX);
    const float worldZ = TileToWorldCoordZ(mode.m_world, tileY);
    actor->m_moveStartPos.x = worldX;
    actor->m_moveStartPos.z = worldZ;
    actor->m_moveStartPos.y = ResolveActorHeight(mode.m_world, worldX, worldZ);
    actor->m_moveEndPos = actor->m_moveStartPos;
    actor->m_moveStartTime = g_session.GetServerTime();
    actor->m_moveEndTime = actor->m_moveStartTime;
    actor->m_isMoving = 0;
    actor->m_pos = actor->m_moveEndPos;
    if (!preserveAction || actor->m_stateId == kGameActorWalkStateId) {
        actor->SetState(0);
    }
    actor->RegisterPos();
}

void RemoveRuntimeActor(CGameMode& mode, u32 gid)
{
    mode.m_companionVitals.erase(gid);
    if (mode.m_ownedElementalGid == gid) mode.m_ownedElementalGid = 0;
    mode.m_actorPosList.erase(gid);
    mode.m_aidList.erase(gid);
    mode.m_actorNameList.erase(gid);
    mode.m_actorNameReqTimer.erase(gid);
    mode.m_actorNameListByGID.erase(gid);
    mode.m_actorNameByGIDReqTimer.erase(gid);

    if (mode.m_lastPcGid == gid) {
        mode.m_lastPcGid = 0;
    }
    if (mode.m_selectedPcTargetGid == gid) {
        mode.m_selectedPcTargetGid = 0;
    }
    if (mode.m_lastMonGid == gid) {
        mode.m_lastMonGid = 0;
    }
    if (mode.m_lastLockOnMonGid == gid) {
        mode.m_lastLockOnMonGid = 0;
    }
    if (mode.m_attackChaseTargetGid == gid) {
        mode.m_attackChaseTargetGid = 0;
    }
    if (mode.m_world && mode.m_world->m_player && mode.m_world->m_player->m_proceedTargetGid == gid) {
        mode.m_world->m_player->m_proceedTargetGid = 0;
    }

    const auto it = mode.m_runtimeActors.find(gid);
    if (it == mode.m_runtimeActors.end()) {
        return;
    }

    if (mode.m_world && mode.m_world->m_player == it->second) {
        mode.m_world->m_player = nullptr;
    }

    if (it->second) {
        CGameActor* actor = it->second;
        if (mode.m_world) {
            mode.m_world->NotifyActorDeleted(actor);
        }
        actor->UnRegisterPos();
        mode.m_deferredActorDeletes.push_back(actor);
    }
    mode.m_runtimeActors.erase(it);
}

ChatEntry BuildChatEntry(const std::string& text, u32 color, u8 channel)
{
    ChatEntry entry{};
    entry.color = color & 0x00FFFFFFu;
    entry.channel = channel;
    entry.text = text;
    return entry;
}

std::string ExtractChatTextWithAid(const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 8) {
        return {};
    }

    std::string text = ExtractPacketString(packet, 8);
    if (!text.empty()) {
        return text;
    }

    // Some older traces suggest chat payloads may occasionally arrive without
    // the actor-id field populated as expected, so keep a legacy fallback.
    return ExtractPacketString(packet, 4);
}

std::string ExtractActorSpeechBubbleText(const std::string& chatText)
{
    if (chatText.empty()) {
        return {};
    }

    const size_t separator = chatText.find(" : ");
    if (separator == std::string::npos) {
        return chatText;
    }

    const size_t bodyOffset = separator + 3;
    if (bodyOffset >= chatText.size()) {
        return chatText;
    }

    return chatText.substr(bodyOffset);
}

u32 ComputeActorChatBubbleUntilTick(const std::string& chatText, u32 now)
{
    const u32 bubbleLengthMs = kActorChatBubbleBaseLifetimeMs
        + static_cast<u32>(chatText.size()) * kActorChatBubblePerCharLifetimeMs;
    const u32 clampedLengthMs = (std::min)(kActorChatBubbleMaxLifetimeMs,
        (std::max)(kActorChatBubbleMinLifetimeMs, bubbleLengthMs));
    return now + clampedLengthMs;
}

CGameActor* ResolveChatSpeakerActor(CGameMode& mode, u32 actorId)
{
    if (actorId == 0) {
        return nullptr;
    }

    if (mode.m_world && mode.m_world->m_player) {
        CGameActor* const player = mode.m_world->m_player;
        if (actorId == player->m_gid || actorId == g_session.m_gid || actorId == g_session.m_aid) {
            return player;
        }
    }

    const auto directIt = mode.m_runtimeActors.find(actorId);
    if (directIt != mode.m_runtimeActors.end() && directIt->second) {
        return directIt->second;
    }

    if (actorId == g_session.m_aid && g_session.m_gid != 0) {
        const auto gidIt = mode.m_runtimeActors.find(g_session.m_gid);
        if (gidIt != mode.m_runtimeActors.end() && gidIt->second) {
            return gidIt->second;
        }
    }

    if (actorId == g_session.m_gid && g_session.m_aid != 0) {
        const auto aidIt = mode.m_runtimeActors.find(g_session.m_aid);
        if (aidIt != mode.m_runtimeActors.end() && aidIt->second) {
            return aidIt->second;
        }
    }

    return nullptr;
}

void ApplyActorChatBubble(CGameMode& mode, u32 actorId, const std::string& chatText)
{
    CGameActor* const actor = ResolveChatSpeakerActor(mode, actorId);
    if (!actor) {
        return;
    }

    const std::string bubbleText = ExtractActorSpeechBubbleText(chatText);
    if (bubbleText.empty()) {
        actor->ClearChatBubbleText();
        return;
    }

    const u32 now = GetTickCount();
    actor->SetChatBubbleText(bubbleText, ComputeActorChatBubbleUntilTick(bubbleText, now));
}

void PropagateChatToUi(const ChatEntry& entry)
{
    if (entry.text.empty()) {
        return;
    }

    g_windowMgr.PushChatEvent(entry.text.c_str(), entry.color, entry.channel, GetTickCount());
}

void RecordChat(CGameMode& mode, const std::string& text, u32 color, u8 channel)
{
    if (text.empty()) {
        return;
    }

    const ChatEntry entry = BuildChatEntry(text, color, channel);
    PropagateChatToUi(entry);

    if (mode.m_lastChat == entry.text) {
        ++mode.m_sameChatRepeatCnt;
    } else {
        mode.m_sameChatRepeatCnt = 0;
    }
    mode.m_lastChat = entry.text;

    int slot = 0;
    if (mode.m_recordChatNum < 11) {
        slot = mode.m_recordChatNum;
        ++mode.m_recordChatNum;
    } else {
        for (int i = 1; i < 11; ++i) {
            mode.m_recordChat[i - 1] = mode.m_recordChat[i];
            mode.m_recordChatTime[i - 1] = mode.m_recordChatTime[i];
        }
        slot = 10;
    }

    mode.m_recordChat[slot] = entry.text;
    mode.m_recordChatTime[slot] = GetTickCount();
}

void HandleNotifyChat(CGameMode& mode, const PacketView& packet)
{
    // Ref: Zc_Notify_Chat (0x008D)
    if (!packet.data || packet.packetLength < 8) {
        return;
    }

    const u32 aid = ReadLE32(packet.data + 4);
    mode.m_aidList[aid] = GetTickCount();
    const std::string text = ExtractChatTextWithAid(packet);
    RecordChat(mode, text, 0x00FFFFFF, kChatChannelNormal);
    ApplyActorChatBubble(mode, aid, text);
}

void HandleNotifyPlayerChat(CGameMode& mode, const PacketView& packet)
{
    // Ref: Zc_Notify_Playerchat (0x008E)
    if (!packet.data || packet.packetLength < 5) {
        return;
    }

    const std::string text = ExtractPacketString(packet, 4);
    RecordChat(mode, text, 0x0000FF00, kChatChannelPlayer);
    // This opcode also carries server notices. Only a named local speech echo
    // belongs above the player; keep every message in the chat log.
    const char* const playerName = g_session.GetPlayerName();
    if (playerName && *playerName) {
        const std::string prefix = std::string(playerName) + " : ";
        if (text.compare(0, prefix.size(), prefix) == 0) {
            ApplyActorChatBubble(mode, g_session.m_aid, text);
        }
    }
}

void HandleNpcChat(CGameMode& mode, const PacketView& packet)
{
    // ZC_NPC_CHAT also carries server notices such as skill ammunition shortages.
    if (!packet.data || packet.packetLength <= 12) {
        return;
    }

    const u32 color = (static_cast<u32>(packet.data[8]) << 16)
        | (static_cast<u32>(packet.data[9]) << 8)
        | static_cast<u32>(packet.data[10]);
    RecordChat(mode, ExtractPacketString(packet, 12), color, kChatChannelSystem);
}

void HandleWhisper(CGameMode& mode, const PacketView& packet)
{
    // Ref: Zc_Whisper (0x0097)
    if (!packet.data || packet.packetLength < 29) {
        return;
    }

    std::string name(reinterpret_cast<const char*>(packet.data + 4), 24);
    const size_t nulPos = name.find('\0');
    if (nulPos != std::string::npos) {
        name.resize(nulPos);
    }

    const std::string msg = StripInlineColorCodes(ExtractPacketString(packet, 28));
    mode.m_lastWhisperName = name;
    mode.m_lastWhisper = msg;

    if (!name.empty() && !msg.empty()) {
        RecordChat(mode, std::string("(From ") + name + ") " + msg, 0x00FFFF00, kChatChannelWhisper);
    } else if (!msg.empty()) {
        RecordChat(mode, msg, 0x00FFFF00, kChatChannelWhisper);
    }
}

void HandleNotifyChatParty(CGameMode& mode, const PacketView& packet)
{
    // Ref: Zc_Notify_Chat_Party (0x0109)
    if (!packet.data || packet.packetLength < 8) {
        return;
    }

    const u32 aid = ReadLE32(packet.data + 4);
    mode.m_aidList[aid] = GetTickCount();

    const std::string msg = ExtractPacketString(packet, 8);
    if (!msg.empty()) {
        RecordChat(mode, msg, 0x00C8C8FF, kChatChannelParty);
    }
}

void HandleNotifyChatGuild(CGameMode& mode, const PacketView& packet)
{
    // ZC_GUILD_CHAT: packet id, length, then a null-terminated message.
    if (!packet.data || packet.packetLength < 5) {
        return;
    }

    const std::string text = ExtractPacketString(packet, 4);
    if (!text.empty()) {
        RecordChat(mode, text, 0x00FFFFFF, kChatChannelGuild);
    }
}

std::string ExtractFixedPacketString(const u8* data, size_t length)
{
    if (!data || length == 0) {
        return {};
    }

    std::string value(reinterpret_cast<const char*>(data), length);
    const size_t nulPos = value.find('\0');
    if (nulPos != std::string::npos) {
        value.resize(nulPos);
    }
    return value;
}

void ApplyCachedPartyHpToVisibleActor(CGameMode& mode, u32 aid, const std::string& characterName)
{
    if (aid == 0 || characterName.empty()) {
        return;
    }

    const FRIEND_INFO* const member = g_session.FindPartyMemberByAid(aid);
    if (!member || member->partyMaxHp <= 0) {
        return;
    }

    auto tryMatchActor = [&](CGameActor* actor) {
        if (!actor || actor->m_isPc == 0 || actor->m_gid == g_session.m_gid || actor->m_gid == g_session.m_aid) {
            return false;
        }

        const auto nameIt = mode.m_actorNameListByGID.find(actor->m_gid);
        if (nameIt == mode.m_actorNameListByGID.end() || nameIt->second.name != characterName) {
            return false;
        }

        actor->SendMsg(actor, 34, member->partyHp, member->partyMaxHp, 0);
        return true;
    };

    if (mode.m_world && mode.m_world->m_player) {
        tryMatchActor(mode.m_world->m_player);
    }
    for (const auto& runtimeEntry : mode.m_runtimeActors) {
        if (tryMatchActor(runtimeEntry.second)) {
            break;
        }
    }
}

void HandlePartyCreateAck(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 3) {
        return;
    }

    const u8 result = packet.data[2];
    switch (result) {
    case 0:
        RecordChat(mode, "Party successfully organized.", 0x0000C000, kChatChannelSystem);
        if (g_session.GetNumParty() == 0 && !mode.m_pendingPartyCreateName.empty()) {
            FRIEND_INFO info{};
            info.isValid = 1;
            info.AID = g_session.m_aid;
            info.characterName = g_session.GetPlayerName();
            info.role = 0;
            info.state = 0;

            g_session.ClearParty();
            g_session.m_partyName = mode.m_pendingPartyCreateName;
            g_session.m_amIPartyMaster = true;
            g_session.m_partyExpShare = mode.m_pendingPartyCreateExpShare != 0;
            g_session.m_itemCollectType = mode.m_pendingPartyCreateItemShare != 0;
            g_session.m_itemDivType = mode.m_pendingPartyCreateItemSharingType != 0;
            g_session.AddMemberToParty(info);
            g_session.RefreshPartyUI();

            DbgLog("[Party] seeded local create state name='%s' aid=%u\n",
                mode.m_pendingPartyCreateName.c_str(),
                static_cast<unsigned int>(g_session.m_aid));
        }
        g_windowMgr.MakeWindow(UIWindowMgr::WID_MESSENGERGROUPWND);
        if (mode.m_hasPendingPartyCreateOptions != 0) {
            const unsigned int optionBits =
                (mode.m_pendingPartyCreateExpShare != 0 ? 0x01u : 0x00u)
                | (mode.m_pendingPartyCreateItemShare != 0 ? 0x02u : 0x00u)
                | (mode.m_pendingPartyCreateItemSharingType != 0 ? 0x04u : 0x00u);
            if (optionBits != 0) {
                mode.SendMsg(CGameMode::GameMsg_RequestPartyChangeOptions, optionBits, 0, 0);
            }
        }
        break;
    case 1:
        RecordChat(mode, "Party name already exists.", 0x00FF4040, kChatChannelSystem);
        break;
    case 2:
        RecordChat(mode, "You are already in a party.", 0x00FF4040, kChatChannelSystem);
        break;
    case 3:
        RecordChat(mode, "Cannot organize a party on this map.", 0x00FF4040, kChatChannelSystem);
        break;
    default:
        break;
    }

    mode.m_hasPendingPartyCreateOptions = 0;
    mode.m_pendingPartyCreateExpShare = 0;
    mode.m_pendingPartyCreateItemShare = 0;
    mode.m_pendingPartyCreateItemSharingType = 0;
    mode.m_pendingPartyCreateName.clear();
}

void HandlePartyInviteAck(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 27) {
        return;
    }

    if (!ro::net::IsActivePartyInviteAckPacket(packet.packetId)) {
        return;
    }

    const std::string nick = ExtractFixedPacketString(packet.data + 2, 24);
    const int result = ro::net::IsActiveExtendedPartyInviteAckPacket(packet.packetId)
        ? static_cast<int>(ReadLE32(packet.data + 26))
        : static_cast<int>(packet.data[26]);

    switch (result) {
    case 0:
        RecordChat(mode, "Character is already in a party.", 0x00FF4040, kChatChannelSystem);
        break;
    case 1:
        RecordChat(mode,
            nick.empty() ? "Character rejected the party invitation." : nick + " rejected the party invitation.",
            0x00FF4040,
            kChatChannelSystem);
        break;
    case 2:
        RecordChat(mode,
            nick.empty() ? "Character accepted the party invitation." : nick + " accepted the party invitation.",
            0x0000C000,
            kChatChannelSystem);
        break;
    case 3:
        RecordChat(mode, "Party is full.", 0x00FF4040, kChatChannelSystem);
        break;
    case 4:
        RecordChat(mode, "A character from the same account already joined the party.", 0x00FF4040, kChatChannelSystem);
        break;
    case 5:
        RecordChat(mode, "The character blocked party invitations.", 0x00FF4040, kChatChannelSystem);
        break;
    case 7:
        RecordChat(mode, "Character is not online or does not exist.", 0x00FF4040, kChatChannelSystem);
        break;
    case 8:
        RecordChat(mode, "Cannot invite this character to the party right now.", 0x00FF4040, kChatChannelSystem);
        break;
    case 9:
        RecordChat(mode, "This map prohibits party joining.", 0x00FF4040, kChatChannelSystem);
        break;
    default:
        break;
    }
}

void HandlePartyInviteRequest(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 30) {
        return;
    }

    if (!ro::net::IsActivePartyInviteRequestPacket(packet.packetId)) {
        return;
    }

    const u32 partyId = ReadLE32(packet.data + 2);
    if (partyId == 0) {
        return;
    }

    auto* inviteWnd = static_cast<UIJoinPartyAcceptWnd*>(g_windowMgr.MakeWindow(UIWindowMgr::WID_JOINPARTYACCEPTWND));
    if (!inviteWnd) {
        return;
    }

    inviteWnd->OpenInvite(partyId, ExtractFixedPacketString(packet.data + 6, 24).c_str());
}

void HandlePartyList(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 28) {
        return;
    }

    std::map<u32, std::pair<int, int>> cachedPartyHpByAid;
    for (const FRIEND_INFO& existing : g_session.GetPartyList()) {
        if (existing.AID != 0 && existing.partyMaxHp > 0) {
            cachedPartyHpByAid[existing.AID] = std::make_pair(existing.partyHp, existing.partyMaxHp);
        }
    }

    g_session.ClearParty();
    g_session.m_partyName = ExtractFixedPacketString(packet.data + 4, 24);

    const int entryCount = (packet.packetLength - 28) / 46;
    for (int index = 0; index < entryCount; ++index) {
        const u8* entry = packet.data + 28 + index * 46;
        FRIEND_INFO info{};
        info.isValid = 1;
        info.AID = ReadLE32(entry + 0);
        info.characterName = ExtractFixedPacketString(entry + 4, 24);
        info.mapName = ExtractFixedPacketString(entry + 28, 16);
        info.role = static_cast<int>(entry[44]);
        info.state = static_cast<int>(entry[45]);
        const auto cachedHpIt = cachedPartyHpByAid.find(info.AID);
        if (cachedHpIt != cachedPartyHpByAid.end()) {
            info.partyHp = cachedHpIt->second.first;
            info.partyMaxHp = cachedHpIt->second.second;
        }
        g_session.AddMemberToParty(info);
        if (info.AID == g_session.m_aid && info.role == 0) {
            g_session.m_amIPartyMaster = true;
        }
        ApplyCachedPartyHpToVisibleActor(mode, info.AID, info.characterName);
    }

    g_session.RefreshPartyUI();
}

void HandlePartyMemberAdded(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || !ro::net::IsActivePartyMemberAddedPacket(packet.packetId) || packet.packetLength < 79) {
        return;
    }

    FRIEND_INFO info{};
    info.isValid = 1;
    info.AID = ReadLE32(packet.data + 2);
    info.role = static_cast<int>(ReadLE32(packet.data + 6));
    info.state = static_cast<int>(packet.data[14]);
    g_session.m_partyName = ExtractFixedPacketString(packet.data + 15, 24);
    info.characterName = ExtractFixedPacketString(packet.data + 39, 24);
    info.mapName = ExtractFixedPacketString(packet.data + 63, 16);
    if (const FRIEND_INFO* const existing = g_session.FindPartyMemberByAid(info.AID)) {
        info.partyHp = existing->partyHp;
        info.partyMaxHp = existing->partyMaxHp;
    }
    if (ro::net::IsActivePartyMemberAddedExtendedPacket(packet.packetId) && packet.packetLength >= 81) {
        g_session.m_itemCollectType = packet.data[79] != 0;
        g_session.m_itemDivType = packet.data[80] != 0;
    }
    g_session.AddMemberToParty(info);
    if (info.AID == g_session.m_aid && info.role == 0) {
        g_session.m_amIPartyMaster = true;
    }
    ApplyCachedPartyHpToVisibleActor(mode, info.AID, info.characterName);
    g_session.RefreshPartyUI();
}

void HandlePartyOptionChanged(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 expOption = ReadLE32(packet.data + 2);
    if (expOption == 2) {
        RecordChat(mode, "Cannot change EXP sharing right now.", 0x00FF4040, kChatChannelSystem);
    } else {
        g_session.m_partyExpShare = expOption != 0;
    }

    if (packet.packetLength >= 8) {
        g_session.m_itemCollectType = packet.data[6] != 0;
        g_session.m_itemDivType = packet.data[7] != 0;
    }

    g_session.RefreshPartyUI();
}

void HandlePartyMemberRemoved(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 31) {
        return;
    }

    const std::string characterName = ExtractFixedPacketString(packet.data + 6, 24);
    if (characterName.empty()) {
        return;
    }

    const u8 result = packet.data[30];
    if (result == 2) {
        RecordChat(mode, "Cannot leave the party on this map.", 0x00FF4040, kChatChannelSystem);
        return;
    }
    if (result == 3) {
        RecordChat(mode, "Cannot expel a party member on this map.", 0x00FF4040, kChatChannelSystem);
        return;
    }

    g_session.DeleteMemberFromParty(characterName.c_str());
    if (characterName == g_session.GetPlayerName() || (result & 0x10u) != 0) {
        g_session.ClearParty();
        if ((result & 0x10u) != 0) {
            RecordChat(mode, "Party has been disbanded.", 0x0000C000, kChatChannelSystem);
        }
    }
    g_session.RefreshPartyUI();
}

void HandlePartyHpUpdate(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data) {
        return;
    }

    const u32 aid = ReadLE32(packet.data + 2);
    int hp = 0;
    int maxHp = 0;
    if (ro::net::IsActivePartyHpUpdateExtendedPacket(packet.packetId)) {
        if (packet.packetLength < 14) {
            return;
        }
        hp = static_cast<int>(ReadLE32(packet.data + 6));
        maxHp = static_cast<int>(ReadLE32(packet.data + 10));
    } else {
        if (packet.packetLength < 10) {
            return;
        }
        hp = static_cast<int>(ReadLE16(packet.data + 6));
        maxHp = static_cast<int>(ReadLE16(packet.data + 8));
    }

    if (aid == 0 || !g_session.SetPartyMemberHp(aid, hp, maxHp)) {
        return;
    }

    const FRIEND_INFO* const member = g_session.FindPartyMemberByAid(aid);
    if (!member || member->characterName.empty()) {
        return;
    }
    ApplyCachedPartyHpToVisibleActor(mode, aid, member->characterName);
}

void HandleFriendsList(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 4) {
        return;
    }

    g_session.ClearFriend();
    const int entryCount = (packet.packetLength - 4) / 32;
    for (int index = 0; index < entryCount; ++index) {
        const u8* entry = packet.data + 4 + index * 32;
        FRIEND_INFO info{};
        info.isValid = 1;
        info.AID = ReadLE32(entry + 0);
        info.GID = ReadLE32(entry + 4);
        info.characterName = ExtractFixedPacketString(entry + 8, 24);
        info.state = 1;
        g_session.AddFriendToList(info);
    }
    g_session.RefreshFriendUI();
}

void HandleFriendState(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 11) {
        return;
    }

    if (g_session.SetFriendState(ReadLE32(packet.data + 2), ReadLE32(packet.data + 6), packet.data[10])) {
        g_session.RefreshFriendUI();
    }
}

void HandleFriendAdd(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 36) {
        return;
    }

    if (ReadLE16(packet.data + 2) != 0) {
        return;
    }

    FRIEND_INFO info{};
    info.isValid = 1;
    info.AID = ReadLE32(packet.data + 4);
    info.GID = ReadLE32(packet.data + 8);
    info.characterName = ExtractFixedPacketString(packet.data + 12, 24);
    info.state = 0;
    g_session.AddFriendToList(info);
    g_session.RefreshFriendUI();
}

void HandleFriendDelete(CGameMode&, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 10) {
        return;
    }

    if (g_session.DeleteFriendFromList(ReadLE32(packet.data + 6))) {
        g_session.RefreshFriendUI();
    }
}

void HandleFriendRequest(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 34) {
        return;
    }

    const std::string friendName = ExtractFixedPacketString(packet.data + 10, 24);
    if (!friendName.empty()) {
        RecordChat(mode, std::string("Friend request from ") + friendName + ".", 0x00FFFF00, kChatChannelSystem);
    }
}

void HandleBattlefieldChat(CGameMode& mode, const PacketView& packet)
{
    // Ref: Zc_Battlefield_Chat (0x02DC)
    if (!packet.data || packet.packetLength < 32) {
        return;
    }

    const u32 aid = ReadLE32(packet.data + 4);
    mode.m_aidList[aid] = GetTickCount();

    const std::string msg = ExtractPacketString(packet, 32);
    if (!msg.empty()) {
        RecordChat(mode, msg, 0x009B07FF, kChatChannelBattlefield);
    }
}

void HandleAckWhisper(CGameMode& mode, const PacketView& packet)
{
    // Ref: Zc_Ack_Whisper (0x0098)
    if (!packet.data || packet.packetLength < 3) {
        return;
    }

    const u8 status = packet.data[2];
    if (status == 0) {
        if (!mode.m_lastWhisper.empty()) {
            RecordChat(mode, std::string("(To ") + mode.m_lastWhisperName + ") " + mode.m_lastWhisper,
                0x00FFFF00, kChatChannelWhisper);
        }
    } else {
        RecordChat(mode, "Whisper delivery failed.", 0x00FF0000, kChatChannelSystem);
    }
}

void HandleBroadcast(CGameMode& mode, const PacketView& packet)
{
    // Ref: Zc_Broadcast (0x009A), Zc_Broadcast2 (0x01C3)
    if (!packet.data || packet.packetLength < 5) {
        return;
    }

    const BroadcastPayload payload = ParseBroadcastPayload(packet);
    if (payload.text.empty()) {
        return;
    }

    mode.m_broadCastTick = GetTickCount();
    RecordChat(mode, payload.text, payload.color, kChatChannelBroadcast);
}

void ReturnToLoginMode()
{
    CRagConnection::instance()->Disconnect();
    g_modeMgr.Switch(0, "");
}

} // namespace

void ApplyPendingLocalCartState(CGameMode& mode)
{
    if (!mode.m_world || !mode.m_world->m_player) {
        return;
    }

    ApplyLocalCartStateToActor(mode.m_world->m_player);
}

void PrimeLocalCartStateFromEffectState(int effectState)
{
    UpdateKnownLocalCartState(IsEffectStatePushCart(effectState), effectState);
}

bool IsKnownLocalCartActive()
{
    return g_localCartInfoKnown && (g_localCartEffectStateMask & kEffectStatePushCartMask) != 0;
}

void SetPendingDisconnectAction(PendingDisconnectAction action)
{
    g_pendingDisconnectAction = action;
}

PendingDisconnectAction GetPendingDisconnectAction()
{
    return g_pendingDisconnectAction;
}

void ClearPendingDisconnectAction()
{
    g_pendingDisconnectAction = PendingDisconnectAction::None;
}

namespace {

void HandleBanDisconnect(CGameMode&, const PacketView& packet)
{
    // Ref: Sc_Notify_Ban (0x0081)
    if (!packet.data || packet.packetLength < 3) {
        return;
    }
    ReturnToLoginMode();
}

void HandleDisconnectCharacterAck(CGameMode&, const PacketView& packet)
{
    // Ref: Zc_Ack_Disconnect_Character flow (0x00B3)
    if (!packet.data || packet.packetLength < 3) {
        return;
    }

    const bool accepted = (packet.data[2] == 1);
    const PendingDisconnectAction pendingAction = GetPendingDisconnectAction();
    ClearPendingDisconnectAction();

    if (accepted) {
        if (pendingAction == PendingDisconnectAction::ReturnToCharSelect) {
            g_session.m_pendingReturnToCharSelect = 1;
        } else {
            g_session.m_pendingReturnToCharSelect = 0;
        }
        ReturnToLoginMode();
    } else {
        g_session.m_pendingReturnToCharSelect = 0;
        g_modeMgr.FinishScreenTransition();
    }
}

void HandleLoginAccept(CGameMode&, const PacketView& packet)
{
    // AC_ACCEPT_LOGIN (0x0069)
    // [0..1] type, [2..3] len, [4..7] authCode, [8..11] aid, [38] sex
    if (!packet.data || packet.packetLength < 39) {
        return;
    }

    g_session.m_authCode = ReadLE32(packet.data + 4);
    g_session.m_aid      = ReadLE32(packet.data + 8);
    g_session.m_sex      = packet.data[38];
}

void HandleLoginRefuse(CGameMode&, const PacketView&)
{
    // AC_REFUSE_LOGIN (0x006A)
    g_session.m_authCode = 0;
    g_session.m_aid = 0;
}

void HandleMapChange(CGameMode& mode, const PacketView& packet)
{
    MapChangeInfo info;
    if (!ParseMapChangePacket(packet, info)) {
        return;
    }

    DbgLog("[GameMode] map change packet=0x%04X map='%s' pos=%d,%d serverMove=%d\n",
        packet.packetId, info.mapName.c_str(), info.x, info.y, info.hasServerMove ? 1 : 0);

    const bool sameMapAlreadyLoaded = !info.hasServerMove && IsSameMapAlreadyLoaded(mode, info);
    if (sameMapAlreadyLoaded) {
        g_modeMgr.BeginScreenTransition([&mode, info] {
            ApplyMapChangeSessionState(info);
            PrepareSameMapWarpReuse(mode);
            const bool sentLoadAck = SendLoadEndAckPacket();
            mode.m_sentLoadEndAck = sentLoadAck ? 1 : 0;
            mode.m_mapLoadingStartTick = GetTickCount();
            mode.m_mapLoadingAckTick = mode.m_mapLoadingStartTick;
            mode.m_lastActorBootstrapPacketTick = mode.m_mapLoadingStartTick;
            mode.m_mapLoadingStage = CGameMode::MapLoading_AwaitActors;
            DbgLog("[GameMode] reused loaded map='%s' pos=%d,%d sentLoadAck=%d\n",
                g_session.m_curMap,
                info.x,
                info.y,
                sentLoadAck ? 1 : 0);
        });
        return;
    }

    ApplyMapChangeSessionState(info);
    char worldName[40] = {};
    std::snprintf(worldName, sizeof(worldName), "%s.rsw", g_session.m_curMap);
    g_modeMgr.Switch(1, worldName, true);
    g_modeMgr.PresentLoadingScreen("Loading new map...", 0.01f);

    if (!ReconnectForServerMove(info)) {
        ReturnToLoginMode();
        return;
    }
}

void HandleAcceptEnter(CGameMode&, const PacketView& packet)
{
    // Ref: Zc_Accept_Enter (packet type 0x0073)
    // [2..5] server time, [6..8] packed x/y/dir
    if (!packet.data || packet.packetLength < 9) {
        return;
    }

    g_session.SetServerTime(ReadLE32(packet.data + 2));

    const int posX = (packet.data[7] >> 6) | (4 * packet.data[6]);
    const int posY = (packet.data[8] >> 4) | (16 * (packet.data[7] & 0x3F));
    const int dir  = packet.data[8] & 0x0F;
    g_session.SetPlayerPosDir(posX, posY, dir);

    char worldName[40] = {};
    std::snprintf(worldName, sizeof(worldName), "%s.rsw", g_session.m_curMap);
    g_modeMgr.Switch(1, worldName);
}

void HandleAcceptEnter2(CGameMode&, const PacketView& packet)
{
    // Ref: Zc_Accept_Enter2 (packet type 0x02EB)
    // Same core layout as 0x0073 (+ additional fields).
    if (!packet.data || packet.packetLength < 9) {
        return;
    }

    g_session.SetServerTime(ReadLE32(packet.data + 2));

    const int posX = (packet.data[7] >> 6) | (4 * packet.data[6]);
    const int posY = (packet.data[8] >> 4) | (16 * (packet.data[7] & 0x3F));
    const int dir  = packet.data[8] & 0x0F;
    g_session.SetPlayerPosDir(posX, posY, dir);

    char worldName[40] = {};
    std::snprintf(worldName, sizeof(worldName), "%s.rsw", g_session.m_curMap);
    g_modeMgr.Switch(1, worldName);
}

void HandleActorSpawnSkeleton(CGameMode& mode, const PacketView& packet)
{
    LogActorPacketSeenOnce(packet);
    if (mode.m_mapLoadingStage != CGameMode::MapLoading_None) {
        mode.m_lastActorBootstrapPacketTick = GetTickCount();
    }

    RuntimeActorState actorState;
    if (DecodeActorIdleOrSpawnPacket(packet, actorState)) {
        LogDecodedActorOnce(actorState, ShouldTreatActorAsPc(actorState.objectType, actorState.job));
        mode.m_aidList[actorState.gid] = GetTickCount();
        ApplyRuntimeActorState(mode, actorState);
        return;
    }

    if (ro::net::IsActiveLegacyActorSpawnPacket(packet.packetId)) {
        LogActorPacketSample("legacy actor spawn fallback", packet);
    }

    // Skeleton parse for older actor-entry packets.
    if (!packet.data || packet.packetLength < 6) {
        return;
    }

    const u32 gid = ReadLE32(packet.data + 2);
    mode.m_lastPcGid = gid;
    mode.m_aidList[gid] = GetTickCount();

    if (packet.packetLength >= 12) {
        int sx = 0, sy = 0, dx = 0, dy = 0, sdir = 0, ddir = 0;
        DecodeSrcDst(packet.data + 6, sx, sy, dx, dy, sdir, ddir);
        mode.m_actorPosList[gid] = CellPos{dx, dy};
        ApplyRuntimeActorFixPosition(mode, gid, dx, dy);
    }
}

void HandleActorMoveSkeleton(CGameMode& mode, const PacketView& packet)
{
    LogActorPacketSeenOnce(packet);
    if (mode.m_mapLoadingStage != CGameMode::MapLoading_None) {
        mode.m_lastActorBootstrapPacketTick = GetTickCount();
    }

    RuntimeActorState actorState;
    if (DecodeActorWalkingPacket(packet, actorState)) {
        LogDecodedActorOnce(actorState, ShouldTreatActorAsPc(actorState.objectType, actorState.job));
        mode.m_aidList[actorState.gid] = GetTickCount();
        ApplyRuntimeActorState(mode, actorState);
        return;
    }

    if (ro::net::IsActiveLegacyActorMovePacket(packet.packetId)) {
        LogActorPacketSample("legacy actor move fallback", packet);
    }

    if (!packet.data || packet.packetLength < 12) {
        return;
    }

    const u32 gid = ReadLE32(packet.data + 2);
    int sx = 0, sy = 0, dx = 0, dy = 0, sdir = 0, ddir = 0;
    DecodeSrcDst(packet.data + 6, sx, sy, dx, dy, sdir, ddir);

    UpdateRuntimeActorPosition(mode, gid, dx, dy, sx, sy);
    mode.m_lastPcGid = gid;
    mode.m_aidList[gid] = GetTickCount();
    mode.m_actorPosList[gid] = CellPos{dx, dy};
    if (IsLocalPlayerActor(mode, gid)) {
        g_session.SetPlayerPosDir(dx, dy, ddir & 7);
        mode.m_attackChaseSourceCellX = dx;
        mode.m_attackChaseSourceCellY = dy;
    }
}

void HandleActorMoveUpdate(CGameMode& mode, const PacketView& packet)
{
    LogActorPacketSeenOnce(packet);
    if (mode.m_mapLoadingStage != CGameMode::MapLoading_None) {
        mode.m_lastActorBootstrapPacketTick = GetTickCount();
    }

    // Ref switch case 134 (0x86): movement update with server time and packed src/dst.
    if (!packet.data || packet.packetLength < 12) {
        return;
    }

    const u32 gid = ReadLE32(packet.data + 2);
    int sx = 0, sy = 0, dx = 0, dy = 0, cellX = 0, cellY = 0;
    DecodePos2MoveData(packet.data + 6, sx, sy, dx, dy, cellX, cellY);

    // eAthena uses 0x0086 for any visible walking object. Keep a billboard-capable
    // shell for move-only actors, but only seed player appearance when the id falls
    // inside the account-id range used for PCs.
    const bool likelyPlayer = IsLikelyPlayerGid(gid);
    CGameActor* actor = EnsureRuntimeActor(mode, gid, true);
    static u32 s_loggedMoveUpdateCount = 0;
    if (s_loggedMoveUpdateCount < 24) {
        ++s_loggedMoveUpdateCount;
        DbgLog("[GameMode] move update gid=%u likelyPlayer=%d src=%d,%d dst=%d,%d dir=%d actor=%p pc=%d job=%d\n",
            gid,
            likelyPlayer ? 1 : 0,
            sx,
            sy,
            dx,
            dy,
            -1,
            static_cast<void*>(actor),
            actor && actor->m_isPc ? 1 : 0,
            actor ? actor->m_job : -1);
    }
    if (likelyPlayer && actor && actor->m_isPc == 0 && actor->m_job == 0) {
        SeedMoveOnlyRemotePcAppearance(actor);
    }
    if (actor) {
        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->InvalidateBillboard();
        }
    }

    UpdateRuntimeActorPosition(mode, gid, dx, dy, sx, sy);
    mode.m_lastPcGid = gid;
    mode.m_aidList[gid] = GetTickCount();
    mode.m_actorPosList[gid] = CellPos{dx, dy};

    if (IsLocalPlayerActor(mode, gid)) {
        g_session.SetPlayerPosDir(dx, dy, g_session.m_playerDir);
        mode.m_attackChaseSourceCellX = dx;
        mode.m_attackChaseSourceCellY = dy;
    }
}

void HandleSelfMoveAck(CGameMode& mode, const PacketView& packet)
{
    // Classic eAthena self walk acknowledgment (0x0087): start tick + packed src/dst.
    if (!packet.data || packet.packetLength < 12 || g_session.m_gid == 0) {
        return;
    }

    g_session.SetServerTime(ReadLE32(packet.data + 2));

    int sx = 0, sy = 0, dx = 0, dy = 0, cellX = 0, cellY = 0;
    DecodePos2MoveData(packet.data + 6, sx, sy, dx, dy, cellX, cellY);

    UpdateRuntimeActorPosition(mode, g_session.m_gid, dx, dy, sx, sy);
    mode.m_lastPcGid = g_session.m_gid;
    mode.m_aidList[g_session.m_gid] = GetTickCount();
    mode.m_actorPosList[g_session.m_gid] = CellPos{dx, dy};
    g_session.SetPlayerPosDir(dx, dy, g_session.m_playerDir);
    mode.m_attackChaseSourceCellX = dx;
    mode.m_attackChaseSourceCellY = dy;
    if (mode.m_world && mode.m_world->m_player) {
        mode.m_world->m_player->m_isWaitingMoveAck = 0;
    }
}

void HandleActorSetPosition(CGameMode& mode, const PacketView& packet)
{
    LogActorPacketSeenOnce(packet);
    if (mode.m_mapLoadingStage != CGameMode::MapLoading_None) {
        mode.m_lastActorBootstrapPacketTick = GetTickCount();
    }

    if (!ro::net::IsActiveActorSetPositionPacket(packet.packetId)) {
        return;
    }

    // ZC_STOPMOVE (0x0088) and ZC_HIGHJUMP (0x01FF) carry an authoritative cell.
    if (!packet.data || packet.packetLength < 10) {
        return;
    }

    // A disguise sends a separate stop to the local player using a negated ID.
    const u32 packetGid = ReadLE32(packet.data + 2);
    const u32 gid = IsLocalActorId(0u - packetGid) ? g_session.m_gid : packetGid;
    const int x = static_cast<s16>(ReadLE16(packet.data + 6));
    const int y = static_cast<s16>(ReadLE16(packet.data + 8));

    mode.m_lastPcGid = gid;
    mode.m_aidList[gid] = GetTickCount();
    mode.m_actorPosList[gid] = CellPos{x, y};
    if (IsLocalPlayerActor(mode, gid)) {
        mode.CancelGroundMove();
        g_session.SetPlayerPosDir(x, y, g_session.m_playerDir);
        mode.m_attackChaseSourceCellX = x;
        mode.m_attackChaseSourceCellY = y;
    }
    ApplyRuntimeActorFixPosition(mode, gid, x, y, true);
}

void HandleActorVanish(CGameMode& mode, const PacketView& packet)
{
    LogActorPacketSeenOnce(packet);
    if (mode.m_mapLoadingStage != CGameMode::MapLoading_None) {
        mode.m_lastActorBootstrapPacketTick = GetTickCount();
    }

    // Ref switch case 128 (0x80): actor vanish/disappear.
    if (!packet.data || packet.packetLength < 7) {
        return;
    }

    const u32 gid = ReadLE32(packet.data + 2);
    const u8 reason = packet.data[6];
    bool retainElemental = false;
    if (CGameActor* actor = FindRuntimeActorForVanish(mode, gid); actor && reason == 0) {
        if (actor->m_isElementalDeathCorpse) {
            retainElemental = true;
        } else if (const auto vitals = mode.m_companionVitals.find(gid);
            vitals != mode.m_companionVitals.end() && actor->m_objectType == 10) {
            if (IsElementalOwnerDead(mode, vitals->second.ownerAid)) {
                BeginElementalDeathCorpse(mode, *actor, gid);
            } else if (actor->m_elementalRemoveAfterTick == 0) {
                // The server removes the elemental before announcing its summoner's death.
                actor->m_elementalRemoveAfterTick = GetTickCount() + kElementalRemovalGraceMs;
                DbgLog("[GameMode] defer elemental removal gid=%u owner=%u until=%u\n",
                    gid, vitals->second.ownerAid, actor->m_elementalRemoveAfterTick);
            }
            retainElemental = true;
        }
    }
    if (!retainElemental) {
        mode.m_companionVitals.erase(gid);
        if (mode.m_ownedElementalGid == gid) mode.m_ownedElementalGid = 0;
    }
    DbgLog("[GameMode] vanish gid=%u reason=%u\n", gid, static_cast<unsigned int>(reason));
    if (const auto groundItemIt = mode.m_groundItemList.find(gid); groundItemIt != mode.m_groundItemList.end()) {
        DbgLog("[GroundItem] vanish overlaps item obj=%u item=%u amount=%u reason=%u\n",
            gid,
            groundItemIt->second.itemId,
            static_cast<unsigned int>(groundItemIt->second.amount),
            static_cast<unsigned int>(reason));
    }
    mode.m_actorPosList.erase(gid);
    mode.m_aidList.erase(gid);

    if (!retainElemental) {
        if (reason == 0) {
            DbgLog("[GameMode] remove vanish gid=%u reason=0\n", gid);
            RemoveRuntimeActor(mode, gid);
        } else if (reason == 1) {
            if (CGameActor* actor = FindRuntimeActorForVanish(mode, gid)) {
                BeginActorDeath(mode, *actor, gid);
                if (IsLocalPlayerActor(mode, gid)) {
                    mode.m_isOnQuest = 1;
                    mode.m_isPlayerDead = 1;
                }

                DbgLog("[GameMode] death vanish gid=%u self=%d despawnAt=%u\n",
                    gid,
                    IsLocalPlayerActor(mode, gid) ? 1 : 0,
                    static_cast<unsigned int>(actor->m_vanishTime));
            } else {
                RemoveRuntimeActor(mode, gid);
            }
        } else {
            RemoveRuntimeActor(mode, gid);
        }
    }
    if (reason == 1) BeginSummonerElementalDeaths(mode, gid);

    if (mode.m_lastPcGid == gid) {
        mode.m_lastPcGid = 0;
    }
    if (mode.m_selectedPcTargetGid == gid) {
        mode.m_selectedPcTargetGid = 0;
    }
    if (mode.m_lastMonGid == gid) {
        mode.m_lastMonGid = 0;
    }
    if (mode.m_lastLockOnMonGid == gid) {
        mode.m_lastLockOnMonGid = 0;
    }
}

} // namespace

void CleanupPendingActorDespawns(CGameMode& mode)
{
    const u32 now = GetTickCount();
    std::vector<u32> expiredActors;
    expiredActors.reserve(mode.m_runtimeActors.size());

    for (const auto& entry : mode.m_runtimeActors) {
        const u32 gid = entry.first;
        CGameActor* actor = entry.second;
        if (!actor) {
            continue;
        }

        if (actor->m_elementalRemoveAfterTick != 0 && !actor->m_isElementalDeathCorpse) {
            const auto vitals = mode.m_companionVitals.find(gid);
            if (vitals != mode.m_companionVitals.end() && IsElementalOwnerDead(mode, vitals->second.ownerAid)) {
                BeginElementalDeathCorpse(mode, *actor, gid);
            } else {
                if (static_cast<s32>(now - actor->m_elementalRemoveAfterTick) >= 0) expiredActors.push_back(gid);
                continue;
            }
        }

        if (actor->m_willBeDead == 1 && actor->m_vanishTime == 0) {
            if (actor->m_isElementalDeathCorpse) {
                if (!actor->m_isMotionFinished && actor->m_actRes) continue;
                if (actor->m_elementalCorpseHoldUntilTick == 0) {
                    actor->m_elementalCorpseHoldUntilTick = now + kElementalCorpseHoldMs;
                    DbgLog("[GameMode] elemental corpse hold gid=%u fadeAt=%u\n",
                        gid, actor->m_elementalCorpseHoldUntilTick);
                }
            }
            const u32 deathFadeStart = actor->m_isElementalDeathCorpse
                ? actor->m_elementalCorpseHoldUntilTick : actor->m_stateStartTick + kDeathCorpseHoldMs;
            if (now >= deathFadeStart) {
                actor->m_vanishTime = now + kDeathFadeDurationMs;
                actor->m_willBeDead = 2;
                if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
                    pcActor->InvalidateBillboard();
                }
                DbgLog("[GameMode] begin death fade gid=%u vanishAt=%u\n",
                    gid,
                    static_cast<unsigned int>(actor->m_vanishTime));
            }
            continue;
        }

        if (actor->m_vanishTime == 0 || actor->m_vanishTime > now) {
            continue;
        }

        expiredActors.push_back(gid);
    }

    for (u32 gid : expiredActors) {
        DbgLog("[GameMode] despawn expired dead actor gid=%u\n", gid);
        RemoveRuntimeActor(mode, gid);
    }
}

namespace {

void HandleActorFont(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 8) {
        return;
    }

    const u32 gid = ReadLE32(packet.data + 2);
    const u16 fontId = ReadLE16(packet.data + 6);

    mode.m_aidList[gid] = GetTickCount();
    if (CGameActor* actor = EnsureRuntimeActor(mode, gid)) {
        actor->m_charfont = fontId;
    }
}

void HandleActorSpriteChange(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 11) {
        return;
    }

    const u32 gid = ReadLE32(packet.data + 2);
    const u8 type = packet.data[6];
    const u32 value = ReadLE32(packet.data + 7);
    if (gid == 0) {
        return;
    }

    mode.m_aidList[gid] = GetTickCount();

    CGameActor* actor = EnsureRuntimeActor(mode, gid, IsLikelyPlayerGid(gid));
    if (!actor) {
        return;
    }

    bool billboardDirty = false;
    switch (type) {
    case kLookBase:
        actor->m_job = static_cast<int>(value);
        actor->m_isPc = ShouldTreatActorAsPc(actor->m_objectType, actor->m_job) ? 1 : 0;
        billboardDirty = true;
        break;
    case kLookHair:
        actor->m_headType = static_cast<int>(value);
        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->m_head = static_cast<int>(value);
        }
        billboardDirty = true;
        break;
    case kLookWeapon:
        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->m_weapon = static_cast<int>(value & 0xFFFFu);
            pcActor->m_shield = static_cast<int>((value >> 16) & 0xFFFFu);
        }
        billboardDirty = true;
        break;
    case kLookHeadBottom:
        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->m_accessory = static_cast<int>(value);
        }
        billboardDirty = true;
        break;
    case kLookHeadTop:
        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->m_accessory2 = static_cast<int>(value);
        }
        billboardDirty = true;
        break;
    case kLookHeadMid:
        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->m_accessory3 = static_cast<int>(value);
        }
        billboardDirty = true;
        break;
    case kLookHairColor:
        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->m_headPalette = static_cast<int>(value);
        }
        billboardDirty = true;
        break;
    case kLookClothesColor:
        actor->m_bodyPalette = static_cast<int>(value);
        billboardDirty = true;
        break;
    case kLookShield:
        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->m_shield = static_cast<int>(value);
        }
        billboardDirty = true;
        break;
    case kLookRobe:
        billboardDirty = true;
        break;
    case kLookBodyStyle:
        actor->m_bodyStyle = static_cast<int>(value & 0xFFFFu);
        actor->m_actRes = nullptr;
        actor->m_sprRes = nullptr;
        billboardDirty = true;
        break;
    default:
        return;
    }

    if (billboardDirty) {
        if (gid == g_session.m_gid || gid == g_session.m_aid) {
            CHARACTER_INFO* info = g_session.GetMutableSelectedCharacterInfo();
            switch (type) {
            case kLookBase:
                g_session.m_playerJob = static_cast<int>(value);
                if (info) {
                    info->job = static_cast<s16>(value & 0xFFFFu);
                }
                break;
            case kLookHair:
                g_session.m_playerHead = static_cast<int>(value);
                if (info) {
                    info->head = static_cast<s16>(value & 0xFFFFu);
                }
                break;
            case kLookWeapon:
                g_session.m_playerWeapon = static_cast<int>(value & 0xFFFFu);
                g_session.m_playerShield = static_cast<int>((value >> 16) & 0xFFFFu);
                if (info) {
                    info->weapon = static_cast<s16>(g_session.m_playerWeapon & 0xFFFF);
                    info->shield = static_cast<s16>(g_session.m_playerShield & 0xFFFF);
                }
                break;
            case kLookHeadBottom:
                g_session.m_playerAccessory = static_cast<int>(value);
                if (info) {
                    info->accessory = static_cast<s16>(value & 0xFFFFu);
                }
                break;
            case kLookHeadTop:
                g_session.m_playerAccessory2 = static_cast<int>(value);
                if (info) {
                    info->accessory2 = static_cast<s16>(value & 0xFFFFu);
                }
                break;
            case kLookHeadMid:
                g_session.m_playerAccessory3 = static_cast<int>(value);
                if (info) {
                    info->accessory3 = static_cast<s16>(value & 0xFFFFu);
                }
                break;
            case kLookHairColor:
                g_session.m_playerHeadPalette = static_cast<int>(value);
                if (info) {
                    info->headpalette = static_cast<s16>(value & 0xFFFFu);
                }
                break;
            case kLookClothesColor:
                g_session.m_playerBodyPalette = static_cast<int>(value);
                if (info) {
                    info->bodypalette = static_cast<s16>(value & 0xFFFFu);
                }
                break;
            case kLookBodyStyle:
                g_session.m_playerBodyStyle = actor->m_bodyStyle;
                if (info) {
                    g_session.SetCharacterBodyStyle(info->GID, actor->m_bodyStyle);
                }
                break;
            case kLookShield:
                g_session.m_playerShield = static_cast<int>(value);
                if (info) {
                    info->shield = static_cast<s16>(value & 0xFFFFu);
                }
                break;
            default:
                break;
            }
        }

        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            pcActor->InvalidateBillboard();
        }

        DbgLog("[GameMode] sprite change gid=%u type=%u value=%u job=%d pc=%d\n",
            gid,
            static_cast<unsigned int>(type),
            static_cast<unsigned int>(value),
            actor->m_job,
            actor->m_isPc);
    }
}

void HandleActorNameAck(CGameMode& mode, const PacketView& packet)
{
    if (!packet.data || packet.packetLength < 30) {
        return;
    }

    const u32 gid = ReadLE32(packet.data + 2);
    std::string name = ExtractFixedPacketString(packet, 6, 24);
    if (gid == 0 || name.empty()) {
        return;
    }

    if (CGameActor* actor = EnsureRuntimeActor(mode, gid)) {
        if (!actor->m_isPc && actor->m_objectType == 6) {
            name = SanitizeNpcDisplayName(std::move(name));
        }
    }

    if (name.empty()) {
        return;
    }

    auto updateEntry = [&](NamePair& entry) {
        entry.name = name;
        entry.nick.clear();
        entry.partyName.clear();
        entry.guildName.clear();
        entry.guildTitle.clear();

        if (ro::net::IsActiveActorNameAckFullPacket(packet.packetId) && packet.packetLength >= 102) {
            entry.partyName = ExtractFixedPacketString(packet, 30, 24);
            entry.guildName = ExtractFixedPacketString(packet, 54, 24);
            entry.guildTitle = ExtractFixedPacketString(packet, 78, 24);
        }
    };

    updateEntry(mode.m_actorNameListByGID[gid]);
    updateEntry(mode.m_actorNameList[gid]);

    const NamePair& entry = mode.m_actorNameListByGID[gid];
    mode.m_actorNameByGIDReqTimer.erase(gid);

    DbgLog("[GameMode] name ack gid=%u name='%s' party='%s' guild='%s' title='%s'\n",
        gid,
        entry.name.c_str(),
        entry.partyName.c_str(),
        entry.guildName.c_str(),
        entry.guildTitle.c_str());

    for (const FRIEND_INFO& member : g_session.GetPartyList()) {
        if (member.characterName == entry.name && member.partyMaxHp > 0) {
            ApplyCachedPartyHpToVisibleActor(mode, member.AID, member.characterName);
            break;
        }
    }
}

} // namespace

bool TryReadPacket(const u8* stream, int availableBytes, PacketView& outPacket, int& consumedBytes)
{
    consumedBytes = 0;
    outPacket = {};

    if (!stream || availableBytes < 2) {
        return false;
    }

    const u16 packetId = ReadLE16(stream);
    const s16 knownSize = ro::net::GetPacketSize(packetId);

    if (knownSize == 0) {
        return false;
    }

    int packetSize = knownSize;
    if (knownSize == ro::net::kVariablePacketSize) {
        if (availableBytes < 4) {
            return false;
        }
        packetSize = ReadLE16(stream + 2);
        if (packetSize < 4 || packetSize > 0x7FFF) {
            return false;
        }
    }

    if (availableBytes < packetSize) {
        return false;
    }

    outPacket.packetId = packetId;
    outPacket.packetLength = static_cast<u16>(packetSize);
    outPacket.data = stream;
    consumedBytes = packetSize;
    return true;
}

void DecodeSrcDst(const u8* src, int& srcX, int& srcY, int& dstX, int& dstY, int& srcDir, int& dstDir)
{
    if (!src) {
        srcX = srcY = dstX = dstY = srcDir = dstDir = 0;
        return;
    }

    // Movement packets pack coordinates/directions into 6 bytes.
    srcX   = (static_cast<int>(src[0]) << 2) | (src[1] >> 6);
    srcY   = ((src[1] & 0x3F) << 4) | (src[2] >> 4);
    dstX   = ((src[2] & 0x0F) << 6) | (src[3] >> 2);
    dstY   = ((src[3] & 0x03) << 8) | src[4];
    srcDir = (src[5] >> 4) & 0x0F;
    dstDir = src[5] & 0x0F;
}

void CGameModePacketRouter::Register(u16 packetId, Handler handler)
{
    if (!handler) {
        m_handlers.erase(packetId);
        return;
    }
    m_handlers[packetId] = std::move(handler);
}

bool CGameModePacketRouter::Dispatch(CGameMode& gameMode, const PacketView& packet) const
{
    const auto it = m_handlers.find(packet.packetId);
    if (it == m_handlers.end()) {
        return false;
    }

    it->second(gameMode, packet);
    return true;
}

void CGameModePacketRouter::Clear()
{
    m_handlers.clear();
}

void RegisterDefaultGameModePacketHandlers(CGameModePacketRouter& router)
{
    router.Clear();
    router.Register(kActorDamageAudioPacket, HandleActorActionNotify);
    router.Register(kSkillDamageAudioPacket, HandleSkillDamageNotify);
    const ro::net::MapReceiveProfile& receiveProfile = ro::net::GetActiveMapReceiveProfile();

    // Character enter/map-ready chain.
    RegisterHandlerIfValid(router, receiveProfile.acceptEnterLegacy, HandleAcceptEnter);
    RegisterHandlerIfValid(router, receiveProfile.notifyTime, HandleNotifyTime);
    RegisterHandlerIfValid(router, receiveProfile.acceptEnterModern, HandleAcceptEnter2);

    // Login/session bootstrap.
    router.Register(0x0069, HandleLoginAccept);
    router.Register(0x006A, HandleLoginRefuse);

    // Map-change skeleton hooks.
    RegisterHandlerIfValid(router, receiveProfile.mapChangeBasic, HandleMapChange);
    RegisterHandlerIfValid(router, receiveProfile.mapChangeServerMove, HandleMapChange);

    // Actor spawn/move skeleton hooks.
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnLegacyIdle, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnLegacySpawn, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnLegacyAlt, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnLegacyNpc, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnLegacyIdleShifted, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnLegacySpawnShifted, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorMoveLegacyShifted, HandleActorMoveSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorMoveLegacy, HandleActorMoveSkeleton);
    router.Register(0x0080, HandleActorVanish);
    router.Register(0x0086, HandleActorMoveUpdate);
    router.Register(0x0087, HandleSelfMoveAck);
    RegisterHandlerIfValid(router, receiveProfile.actorActionNotifyBasic, HandleActorActionNotify);
    RegisterHandlerIfValid(router, receiveProfile.actorSetPositionBasic, HandleActorSetPosition);
    RegisterHandlerIfValid(router, receiveProfile.actorSetPositionHighJump, HandleActorSetPosition);
    router.Register(0x009C, HandleActorDirection);
    router.Register(0x010E, HandlePlayerSkillUpdate);
    router.Register(0x010F, HandlePlayerSkillList);
    router.Register(0x0110, HandleSkillFailAck);
    router.Register(0x011C, HandleSkillWarpChoices);
    router.Register(0x011E, HandleSkillMenuResult);
    router.Register(0x0189, HandleSkillMenuResult);
    router.Register(0x018F, HandleSkillMenuResult);
    router.Register(0x018C, HandleSkillSenseResult);
    router.Register(0x018D, HandleSkillProductionChoices);
    router.Register(0x01AD, HandleSkillProductionChoices);
    router.Register(0x025A, HandleSkillProductionChoices);
    router.Register(0x01CD, HandleSkillSelectChoices);
    router.Register(0x0442, HandleSkillSelectChoices);
    router.Register(0x01FC, HandleSkillRepairChoices);
    router.Register(0x01FE, HandleSkillRepairResult);
    router.Register(0x0111, HandlePlayerSkillAdd);
    router.Register(0x0235, HandleHomunSkillList);
    router.Register(0x0239, HandleHomunSkillUpdate);
    router.Register(0x029D, HandleMercSkillList);
    router.Register(0x029E, HandleMercSkillUpdate);
    RegisterHandlerIfValid(router, receiveProfile.skillDamageNotifyBasic, HandleSkillDamageNotify);
    RegisterHandlerIfValid(router, receiveProfile.skillDamagePositionNotify, HandleSkillDamagePositionNotify);
    RegisterHandlerIfValid(router, receiveProfile.groundSkillNotify, HandleGroundSkillNotify);
    RegisterHandlerIfValid(router, receiveProfile.actorStateChangeBasic, HandleActorStateChange);
    RegisterHandlerIfValid(router, receiveProfile.skillNoDamageNotify, HandleSkillNoDamageNotify);
    router.Register(0x0139, HandleAttackFailureForDistance);
    router.Register(0x013A, HandleAttackRange);
    router.Register(0x013B, HandleActionFailure);
    RegisterHandlerIfValid(router, receiveProfile.actorStateChangeExtended, HandleActorStateChange);
    router.Register(0x0121, HandleCartInfo);
    router.Register(0x012B, HandleCartOff);

    // Chat/system text pathways.
    router.Register(0x008D, HandleNotifyChat);
    router.Register(0x008E, HandleNotifyPlayerChat);
    router.Register(0x02C1, HandleNpcChat);
    router.Register(0x0109, HandleNotifyChatParty);
    router.Register(0x017F, HandleNotifyChatGuild);
    router.Register(0x0097, HandleWhisper);
    router.Register(0x0098, HandleAckWhisper);
    RegisterHandlerIfValid(router, receiveProfile.broadcastBasic, HandleBroadcast);
    router.Register(0x00B4, HandleNpcDialogText);
    router.Register(0x00B5, HandleNpcDialogNext);
    router.Register(0x00B6, HandleNpcDialogClose);
    router.Register(0x00B7, HandleNpcDialogMenu);
    router.Register(0x00C4, HandleNpcShopDealType);
    router.Register(0x00C6, HandleNpcShopBuyList);
    router.Register(0x00C7, HandleNpcShopSellList);
    router.Register(0x00CA, HandleNpcShopBuyResult);
    router.Register(0x00CB, HandleNpcShopSellResult);
    router.Register(0x0142, HandleNpcDialogNumberInput);
    router.Register(0x01D4, HandleNpcDialogStringInput);
    RegisterHandlerIfValid(router, receiveProfile.broadcastColored, HandleBroadcast);
    router.Register(0x02DC, HandleBattlefieldChat);
    RegisterHandlerIfValid(router, receiveProfile.actorNameAckBasic, HandleActorNameAck);
    RegisterHandlerIfValid(router, receiveProfile.actorNameAckParty, HandleActorNameAck);
    RegisterHandlerIfValid(router, receiveProfile.actorNameAckFull, HandleActorNameAck);

    RegisterHandlerIfValid(router, receiveProfile.groundItemEntryExisting, HandleGroundItemEntry);
    RegisterHandlerIfValid(router, receiveProfile.groundItemEntryDropped, HandleGroundItemEntry);
    RegisterHandlerIfValid(router, receiveProfile.itemPickupAckBasic, HandleItemPickupAck);
    RegisterHandlerIfValid(router, receiveProfile.itemPickupAckExtended, HandleItemPickupAck);
    router.Register(0x00A1, HandleGroundItemDisappear);
    RegisterHandlerIfValid(router, receiveProfile.normalInventoryListBasic, HandleNormalInventoryList);
    RegisterHandlerIfValid(router, receiveProfile.normalInventoryListCardSlots, HandleNormalInventoryList);
    RegisterHandlerIfValid(router, receiveProfile.normalInventoryListTimed, HandleNormalInventoryList);
    RegisterHandlerIfValid(router, receiveProfile.equipInventoryListBasic, HandleEquipInventoryList);
    RegisterHandlerIfValid(router, receiveProfile.equipInventoryListTimed, HandleEquipInventoryList);
    RegisterHandlerIfValid(router, receiveProfile.equipInventoryListTimedOwned, HandleEquipInventoryList);
    RegisterHandlerIfValid(router, receiveProfile.normalStorageListBasic, HandleNormalStorageList);
    RegisterHandlerIfValid(router, receiveProfile.normalStorageListCardSlots, HandleNormalStorageList);
    RegisterHandlerIfValid(router, receiveProfile.normalStorageListTimed, HandleNormalStorageList);
    RegisterHandlerIfValid(router, receiveProfile.equipStorageListBasic, HandleEquipStorageList);
    RegisterHandlerIfValid(router, receiveProfile.equipStorageListTimedOwned, HandleEquipStorageList);
    router.Register(0x00AA, HandleEquipItemAck);
    router.Register(0x013C, HandleAmmoEquip);
    RegisterHandlerIfValid(router, receiveProfile.itemRemoveBasic, HandleItemRemove);
    router.Register(0x00AC, HandleUnequipItemAck);
    RegisterHandlerIfValid(router, receiveProfile.useItemAckBasic, HandleUseItemAck);
    router.Register(0x0147, HandleAutoRunSkill);
    router.Register(0x081D, HandleElementalInfo);
    router.Register(0x081E, HandleElementalStatus);
    router.Register(0x7F12, HandleFriendlyActorVitals);
    router.Register(0x017B, HandleItemCompositionList);
    router.Register(0x0177, HandleItemIdentifyList);
    router.Register(0x017D, HandleItemCompositionAck);
    router.Register(0x0179, HandleItemIdentifyAck);
    router.Register(0x00F2, HandleStorageStatus);
    RegisterHandlerIfValid(router, receiveProfile.storageItemAddedBasic, HandleStorageItemAdded);
    router.Register(0x00F6, HandleStorageItemRemoved);
    router.Register(0x00F8, HandleStorageClose);
    RegisterHandlerIfValid(router, receiveProfile.partyInviteAckBasic, HandlePartyInviteAck);
    RegisterHandlerIfValid(router, receiveProfile.partyInviteRequestBasic, HandlePartyInviteRequest);
    router.Register(0x00FA, HandlePartyCreateAck);
    router.Register(0x00FB, HandlePartyList);
    RegisterHandlerIfValid(router, receiveProfile.useItemAckExtended, HandleUseItemAck2);
    RegisterHandlerIfValid(router, receiveProfile.storageItemAddedTyped, HandleStorageItemAdded);
    router.Register(0x01F8, HandleIgnorePacket);
    router.Register(0x023A, HandleStoragePasswordRequest);
    router.Register(0x023C, HandleStoragePasswordResult);
    RegisterHandlerIfValid(router, receiveProfile.itemRemoveExtended, HandleItemRemove);
    router.Register(0x0100, HandleIgnorePacket);

    // Quit/return-to-login transitions.
    router.Register(0x0081, HandleBanDisconnect);
    router.Register(0x00B3, HandleDisconnectCharacterAck);

    // Common server-side status/config packets that are safe to ignore for now,
    // but must stay in sync so later actor packets are framed correctly.
    router.Register(0x00B0, HandleSelfStatusParam);
    router.Register(0x00B1, HandleSelfStatusParam);
    router.Register(0x00BC, HandleStatusChangeAck);
    router.Register(0x00BD, HandleInitialStatusSummary);
    router.Register(0x00BE, HandleStatusPointCostUpdate);
    router.Register(0x00C0, HandleActorEmotion);
    router.Register(0x0101, HandlePartyOptionChanged);
    router.Register(0x013D, HandleRecovery);
    router.Register(0x013E, HandleSkillCastAck);
    router.Register(0x01B0, HandleIgnorePacket);
    RegisterHandlerIfValid(router, receiveProfile.partyHpUpdateBasic, HandlePartyHpUpdate);
    router.Register(0x0107, HandleIgnorePacket); // party minimap position (account id); framing only
    RegisterHandlerIfValid(router, receiveProfile.partyMemberAddedBasic, HandlePartyMemberAdded);
    router.Register(0x0105, HandlePartyMemberRemoved);
    RegisterHandlerIfValid(router, receiveProfile.partyMemberAddedExtended, HandlePartyMemberAdded);
    RegisterHandlerIfValid(router, receiveProfile.skillUnitSetBasic, HandleSkillUnitSet);
    router.Register(0x0120, HandleSkillUnitDisappear);
    router.Register(0x0131, HandleIgnorePacket);
    router.Register(0x0132, HandleIgnorePacket);
    router.Register(0x0141, HandleSelfStatInfo);
    router.Register(0x0148, HandleActorResurrection);
    RegisterHandlerIfValid(router, receiveProfile.notifyEffectBasic, HandleNotifyEffect);
    RegisterHandlerIfValid(router, receiveProfile.soundEffectNotify, HandleSoundEffectNotify);
    router.Register(0x01B9, HandleSkillCastCancel);
    router.Register(0x0192, HandleIgnorePacket);
    RegisterHandlerIfValid(router, receiveProfile.skillUnitSetExtended, HandleSkillUnitSet);
    router.Register(0x01CF, HandleDevotionList);
    router.Register(0x01D0, HandleIgnorePacket);
        router.Register(0x0199, HandleIgnorePacket); // map property state; keep framing aligned until consumed
    router.Register(0x01D6, HandleIgnorePacket); // map type / mapflags hint; framing only for now
    router.Register(0x01D7, HandleActorSpriteChange);
    RegisterHandlerIfValid(router, receiveProfile.skillDamageNotifyExtended, HandleSkillDamageNotify);
    router.Register(0x01E1, HandleIgnorePacket);
    RegisterHandlerIfValid(router, receiveProfile.notifyEffectDirect, HandleNotifyEffect2);
    router.Register(0x0201, HandleFriendsList);
    router.Register(0x0206, HandleFriendState);
    router.Register(0x0207, HandleFriendRequest);
    router.Register(0x0209, HandleFriendAdd);
    router.Register(0x020A, HandleFriendDelete);
    router.Register(0x0214, HandleStatusSummary);
    RegisterHandlerIfValid(router, receiveProfile.partyInviteAckExtended, HandlePartyInviteAck);
    router.Register(0x02D9, HandleIgnorePacket); // config state; 0x02DA notify already routes separately
    router.Register(0x02DD, HandleIgnorePacket);
    RegisterHandlerIfValid(router, receiveProfile.partyHpUpdateExtended, HandlePartyHpUpdate);
    router.Register(0x0283, HandleIgnorePacket);
    RegisterHandlerIfValid(router, receiveProfile.partyInviteRequestExtended, HandlePartyInviteRequest);
    router.Register(0x02C9, HandleIgnorePacket);
    router.Register(0x02B1, HandleIgnorePacket);
    router.Register(0x02B2, HandleIgnorePacket);
    router.Register(0x02B9, HandleShortcutKeyList);
    router.Register(0x02D2, HandleIgnorePacket);
    router.Register(0x02D3, HandleIgnorePacket);
    router.Register(0x02D5, HandleIgnorePacket);
    router.Register(0x02D7, HandleIgnorePacket);
    router.Register(0x02DA, HandleIgnorePacket);
    RegisterHandlerIfValid(router, receiveProfile.actorActionNotifyExtended, HandleActorActionNotify);
    router.Register(0x02E7, HandleIgnorePacket);
    router.Register(0x02E9, HandleIgnorePacket);
    router.Register(0x0196, HandlePacket0196);
    router.Register(0x043F, HandlePacket043F);
    router.Register(0x0814, HandleIgnorePacket);
    router.Register(0x0816, HandleIgnorePacket);

    // Newer actor entry packet family from Ref switch (v4 set).
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnModernIdle, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnModernSpawn, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorMoveModern, HandleActorMoveSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorMoveModernFont, HandleActorMoveSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnModernSpawnFont, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnModernIdleFont, HandleActorSpawnSkeleton);
    router.Register(0x02EF, HandleActorFont);
    RegisterHandlerIfValid(router, receiveProfile.actorMoveVariable, HandleActorMoveSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnVariableSpawn, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnVariableIdle, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorMoveVariableRobe, HandleActorMoveSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnVariableIdleRobe, HandleActorSpawnSkeleton);
    RegisterHandlerIfValid(router, receiveProfile.actorSpawnVariableSpawnRobe, HandleActorSpawnSkeleton);
}

void NoteLocalHideSkillRequest(u16 skillId, u32 targetGid)
{
    RecordLocalHideSkillRequest(skillId, targetGid);
}
