#pragma once
#include "Types.h"
#include "res/Sprite.h"
#include "res/ActRes.h"
#include "Granny.h"
#include "audio/CombatHitAudio.h"
#include <array>
#include <cstddef>
#include <deque>
#include <string>
#include <vector>
#include <list>
#include <memory>
#include <optional>
#include <set>

// Forward declarations
class CGameObject;
class CGameActor;
class CRagEffect;
class CMsgEffect;
class UIBalloonText;
class UIChatRoomTitle;
class UIMerchantShopTitle;
class UIRechargeGage;
class UIPcGage;
class C3dActor;
class CTexture;

constexpr int kTotalDamageNumberKind = 22;
// The local server maps STATUS_FRENZY to the wire status EFST_BERSERK.
constexpr int kStatusTypeFrenzy = 107;
// STATUS_BLOODSPORT uses EFST_AURABLADE on the wire.
constexpr int kStatusTypeBloodsport = 103;
// STATUS_ENERGYCOAT uses EFST_ENERGYCOAT on the wire.
constexpr int kStatusTypeEnergyCoat = 31;
// STATUS_MILLENIUMSHIELDS uses EFST_KINGS_GRACE on the wire.
constexpr int kStatusTypeMilleniumShields = 723;
constexpr int kStatusTypeDarkClaw = 730; // EFST_DARKCROW
constexpr int kStatusTypeVenomImpress = 328; // EFST_VENOMIMPRESS
constexpr int kStatusTypeHallucinationWalk = 334; // EFST_HALLUCINATIONWALK
constexpr int kStatusTypeCamouflage = 360; // EFST_CAMOUFLAGE
constexpr int kStatusTypeSphere1 = 363; // EFST_SUMMON1
constexpr int kStatusTypeSphere2 = 364; // EFST_SUMMON2
constexpr int kStatusTypeSphere3 = 365; // EFST_SUMMON3
constexpr int kStatusTypeSphere4 = 366; // EFST_SUMMON4
constexpr u16 kSkillIdHiding = 51;
constexpr u16 kSkillIdCloaking = 135;
constexpr u16 kSkillIdAcousticRythm = 307;
constexpr u16 kSkillIdBattleDrums = 309;
constexpr u16 kSkillIdImpressiveRiff = 320;
constexpr u16 kSkillIdMagicStrings = 321;
constexpr int kSkillIdSummonElementalSpheres = 2222;
constexpr int kSkillIdSummonElemental = 2460;

struct ACTOR_COLOR {
    u8 a, r, g, b;
};

struct ActorPresentationFlash {
    u32 startTick = 0;
    u32 peakMs = 0;
    u32 endMs = 0;
    u32 startColor = 0xFFFFFF;
    u32 peakColor = 0xFFFFFF;
    float haloAlpha = 0.0f;
    float haloRadius = 0.0f;
};

struct ActorAdditiveFlash {
    u32 startTick = 0;
    u32 durationMs = 0;
    u32 color = 0;
    u32 peakMs = 0;
    float opacity = 1.0f;
    float haloRadius = 0.0f;
};

struct COLOR {
    union {
        struct { u8 b, g, r, a; } s;
        u32 color;
    } u;
};

struct RENDER_INFO_RECT {
    float left, top, right, bottom, oow;
};

// struct matrix is in Types.h

struct PathCell {
    int x = 0;
    int y = 0;
    unsigned int arrivalTime = 0;
};

struct CPathInfo {
    std::vector<PathCell> m_cells;

    void Reset() { m_cells.clear(); }
    unsigned int GetTotalExpectedMovingTime() const {
        return m_cells.empty() ? 0u : m_cells.back().arrivalTime;
    }
};

struct DamageTotalUpdate {
    u32 delayMs = 0;
    int value = 0;
};

struct WBA {
    u32 gid = 0;
    u32 time = 0;
    int message = 0;
    int attackedMotionTime = 0;
    int damage = 0;
    u32 damageColor = 0;
    int damageKind = 0;
    bool showDamageNumber = true;
    bool causesFlinch = false;
    CombatHitAudio hitAudio;
    bool playHitSound = false;
    int elementalHitEffectId = -1;
};

struct SkillAttackMotionTiming {
    u32 intervalMs = 0;
    std::vector<u32> startTicks;
};

struct HitTimedMeleeCast {
    u32 targetGid = 0;
    std::optional<u32> lastMotionTick;
};
struct _MSG2AI { u8 gap[32]; };
struct PROCEEDTYPE { int type; };

constexpr int kGameActorWalkStateId = 1;
constexpr int kGameActorAttackStateId = 2;
constexpr int kGameActorDeathStateId = 3;
constexpr int kGameActorPickupStateId = 5;
constexpr int kGameActorSkillStateId = 7;
constexpr int kGameActorCastingStateId = 8;
constexpr int kGameActorCastingLoopStateId = 13;
constexpr int kGameActorDanceStateId = 16;
constexpr int kGameActorSingStateId = 17;
constexpr int kGameActorInstrumentPerformanceStateId = 18;

// Server opt1/body states.
constexpr int kActorBodyStateStone = 1;
constexpr int kActorBodyStateFreeze = 2;
constexpr int kActorBodyStateStun = 3;
constexpr int kActorBodyStateStoneWait = 6;
constexpr int kActorBodyStateImprison = 8;

// Server opt2/health state flags.
constexpr int kActorHealthStatePoisonMask = 0x0001;
constexpr int kActorHealthStateBlindMask = 0x0010;

// Server option bits used by actor snapshots and state-change packets.
constexpr int kEffectStateHidingMask = 0x0002;
constexpr int kEffectStateCloakingMask = 0x0004;
constexpr int kEffectStateInvisibleMask = 0x0040;
constexpr int kEffectStateHiddenMask = kEffectStateHidingMask | kEffectStateCloakingMask | kEffectStateInvisibleMask;

//===========================================================================
// Actor Hierarchy
//===========================================================================

class CGameObject {
public:
    CGameObject() {}
    virtual ~CGameObject() {}
    virtual u8   OnProcess() { return 1; }
    virtual void OnActorDeleted(const CGameActor* actor) {}
    virtual void SendMsg(CGameObject* src, int msg, msgparam_t par1, msgparam_t par2, msgparam_t par3) {}
    virtual void Render(matrix* m) {}
    virtual int  Get8Dir(float rot);
};

class CRenderObject : public CGameObject {
public:
    CRenderObject();

    vector3d m_pos;
    std::string m_bodyPaletteName;
    int m_baseAction;
    int m_curAction;
    int m_curMotion;
    int m_oldBaseAction;
    int m_oldMotion;
    int m_bodyPalette;
    float m_roty;
    float m_zoom;
    float m_shadowZoom;
    float m_motionSpeed;
    float m_lastPixelRatio;
    float m_loopCountOfmotionFinish;
    float m_modifyFactorOfmotionSpeed;
    float m_modifyFactorOfmotionSpeed2;
    int m_motionType;
    int m_stateId;
    int m_oldstateId;
    int m_sprShift;
    int m_sprAngle;
    int m_offsetOow;
    u32 m_colorOfSingleColor;
    u32 m_singleColorStartTick;
    u32 m_stateStartTick;
    ACTOR_COLOR m_oldColor;
    ACTOR_COLOR m_curColor;
    union {
        u32 m_sprArgb;
        COLOR m_sprColor;
    } m_u28;
    u8 m_isLieOnGround;
    u8 m_isMotionFinished;
    u8 m_isMotionFreezed;
    u8 m_isSingleColor;
    u8 m_isVisible;
    u8 m_isVisibleBody;
    u8 m_alwaysTopLayer;
    u8 m_isSprArgbFixed;
    u8 m_shadowOn;
    u8 m_shouldAddPickInfo;
    int m_isPc;
    int m_lastTlvertX;
    int m_lastTlvertY;
    u8 m_forceAct;
    u8 m_forceMot;
    u8 m_forceAct2[5];
    u8 m_forceMot2[5];
    u8 m_forceMaxMot;
    u8 m_forceAnimSpeed;
    u8 m_forceFinishedAct;
    u8 m_forceFinishedMot;
    u8 m_forceStartMot;
    int m_isForceState;
    int m_isForceAnimLoop;
    int m_isForceAnimation;
    int m_isForceAnimFinish;
    int m_isForceState2;
    int m_isForceState3;
    u32 m_forceStateCnt;
    u32 m_forceStateEndTick;
    int m_BodyLight;
    char m_BeZero;
    char m_BodyFlag;
    u8 m_BodySin, m_BodySin2, m_BodySin3, m_BodySin4, m_BodySin5;
    u16 m_BodyTime;
    u8 m_BodyTime2, m_BodyTime3;
    u16 m_FlyMove;
    u8 m_FlyNow;
    char m_camp;
    u16 m_charfont;
    u8 m_BodyAni, m_BodyAct, m_BodyAniFrame;
    CSprRes* m_sprRes;
    CActRes* m_actRes;
    // Transient draw state; never changes shared sprite textures or their cache keys.
    ActorPresentationFlash m_presentationFlash;
    ActorAdditiveFlash m_additiveFlash;

    virtual void SetRenderInfo(RENDER_INFO_RECT* rect, float f1, float f2);
    virtual void SetTlvert(float x, float y);
    virtual void SetAction(int act, int mot, int type);
    virtual void ProcessMotion();
};

class CAbleToMakeEffect : public CRenderObject {
public:
    CAbleToMakeEffect();
    virtual ~CAbleToMakeEffect();

    CRagEffect* LaunchEffect(int effectId, vector3d deltaPos = vector3d{ 0.0f, 0.0f, 0.0f }, float fRot = 0.0f);
    CRagEffect* LaunchCastingEffect(int effectId, int castTimeMs);
    void CancelCastingEffects();
    void DetachEffects();
    void RemoveEffectById(int effectId);

    int m_efId;
    int m_Sk_Level;
    int m_isLoop;
    std::list<CRagEffect*> m_effectList;
    std::list<CRagEffect*> m_castingEffects;
    CRagEffect* m_beginSpellEffect;
    CRagEffect* m_magicTargetEffect;
};

class CGameActor : public CAbleToMakeEffect {
public:
    CGameActor();
    virtual ~CGameActor();

    void PlayEmotion(u8 emotionType);
    void RenderEmotion(float screenX, float headTopY, u32 now);
    void RenderStunStars(float screenX, float headTopY, u32 now) const;
    void SetChatBubbleText(const std::string& text, u32 untilTick);
    void ClearChatBubbleText();
    bool HasActiveChatBubble(u32 now) const;
    const std::string& GetChatBubbleText() const { return m_chatBubbleText; }
    void ResetSkillPresentationForCast(int skillId);
    bool BeginSkillPresentation(int skillId, const std::string& name, u32 now, bool oncePerCast = false,
        const std::string& shout = std::string());
    void NoteElementalSummonRequest(int level);
    int ConsumeElementalSummonRequestLevel();
    bool HasActiveSkillName(u32 now) const;
    const std::string& GetSkillNameText() const { return m_skillNameText; }
    bool IsFreezeStatusActive() const;
    bool IsPoisonStatusActive() const;
    bool IsBlindStatusActive() const;
    bool IsMagicCellStatusActive() const;
    bool IsStatusAnimationFrozen() const;
    u32 GetBodyStateSpriteTint() const;

    int m_moveDestX, m_moveDestY;
    int m_moveSrcX, m_moveSrcY;
    u32 m_speed;
    int m_isCounter, m_isTrickDead, m_isPlayHitWave, m_isAsuraAttack;
    char* m_emblemWnd;
    char* m_WordDisplayWnd;
    char m_hitWaveName[128];
    u32 m_colorEndTick;
    u16 m_clevel, m_MaxHp, m_Hp, m_MaxSp, m_Sp;
    int m_Exp;
    u16 m_Str, m_Int, m_Dex, m_Vit, m_Luk, m_Agi;
    vector3d m_accel;
    CPathInfo m_path;
    u32 m_moveStartTime;
    u8 m_isNeverAnimation;
    int m_pathStartCell;
    float m_dist;
    u32 m_lastProcessStateTime, m_lastServerTime, m_chatTick, m_targetGid;
    float m_attackMotion;
    int m_isBladeStop;
    u32 m_gid;
    int m_job, m_sex;
    int m_bodyStyle;
    UIBalloonText* m_balloon;
    UIChatRoomTitle* m_chatTitle;
    UIMerchantShopTitle* m_merchantShopTitle;
    UIRechargeGage* m_skillRechargeGage = nullptr;
    u32 m_freezeEndTick, m_petEmotionStartTick, m_skillRechargeEndTick = 0, m_skillRechargeStartTick = 0;
    int m_skillMotionPoseDurationMs = 0; // Skill pose or performance, timed from m_stateStartTick.
    int m_chatWidth, m_chatHeight, m_nameWidth, m_xSize, m_ySize, m_headType;
    std::list<WBA> m_willBeAttackList, m_willBeAttackedList;
    int m_willBeDead, m_is99;
    char m_99;
    int m_bodyState, m_effectState, m_healthState, m_pkState;
    int m_isSitting;
    u32 m_effectLaunchCnt, m_vanishTime;
    u32 m_elementalRemoveAfterTick = 0;
    u32 m_elementalCorpseHoldUntilTick = 0;
    bool m_isElementalDeathCorpse = false;
    u32 m_hideFadeStartTick, m_hideFadeEndTick;
    int m_actorType, m_bIsMemberAndVisible, m_gdid, m_emblemVersion;
    void* m_homunAI; // CMercenaryAI
    void* m_merAI;   // CMercenaryAI
    u8 m_objectType;
    _MSG2AI m_homunMsg, m_homunResMsg, m_merMsg, m_merResMsg;
    CMsgEffect* m_birdEffect;
    CMsgEffect* m_cartEffect;
    CMsgEffect* m_lastDamageNumberEffect;
    u32 m_nextWhiteDamageNumberTick = 0;
    bool m_hasNextWhiteDamageNumberTick = false;
    std::list<CMsgEffect*> m_msgEffectList;
    vector3d m_moveStartPos;
    vector3d m_moveEndPos;
    u32 m_moveEndTime;
    int m_isMoving;
    std::string m_chatBubbleText;
    std::string m_skillNameText;
    int m_lastPresentedSkillId = 0;
    std::set<int> m_presentedCastSkillIds;
    bool m_windmillPoemSelfEffectPlayed = false;
    u16 m_castingSkillId = 0;
    HitTimedMeleeCast m_hundredSpearCast;
    HitTimedMeleeCast m_sonicBlowCast;
    HitTimedMeleeCast m_crossImpactCast;
    u16 m_localCastCompletionSkillId = 0;
    u32 m_localCastCompletionTick = 0;
    int m_pendingElementalSummonLevel = 0;
    u32 m_pendingElementalSummonTick = 0;
    u16 m_spellFistCastSkillId = 0;
    u32 m_spellFistEffectUntilTick = 0;
    int m_spellFistAttackElement = -1; // Retained for the separate empowered-hit packets.
    u32 m_vigorEffectSuppressUntilTick = 0;
    u32 m_parryCastAckUntilTick = 0;
    u32 m_autoGuardCastAckUntilTick = 0;
    bool m_pendingElementalTransfusionSpRecovery = false;
    bool m_camouflageStatusActive = false;
    bool m_frenzyStatusActive = false;
    u32 m_frenzyStatusStartTick = 0;
    u32 m_frenzyStatusDurationMs = 0;
    bool m_bloodsportStatusActive = false;
    u32 m_bloodsportStatusStartTick = 0;
    u32 m_bloodsportStatusDurationMs = 0;
    bool m_energyCoatStatusActive = false;
    u32 m_energyCoatStatusStartTick = 0;
    u32 m_energyCoatStatusDurationMs = 0;
    bool m_milleniumShieldsStatusActive = false;
    u32 m_milleniumShieldsStatusStartTick = 0;
    u32 m_milleniumShieldsStatusDurationMs = 0;
    std::array<bool, 4> m_sphereStatusActive{};
    std::array<int, 4> m_sphereStatusElements{};
    int m_elementalSphereCastLevel = 5;
    u32 m_lastSkillPresentationTick = 0;
    u32 m_skillNameUntilTick = 0;

    virtual u8   ProcessState();
    void ProcessStatusEffects();
    virtual void SendMsg(CGameObject* src, int msg, msgparam_t par1, msgparam_t par2, msgparam_t par3) override;
    virtual int  Get8Dir(float rot) override;
    virtual void SetState(int state);
    void StopWalking();
    void PlaySkillMotion(int motionType, int durationMs, bool casting);
    void StartRepeatedSkillAttackMotion(u16 skillId, u32 targetGid, const vector3d& targetPos, int count,
        int resumeRange, bool requiresRange, SkillAttackMotionTiming timing);
    void CancelRepeatedSkillAttackMotion();
    bool YieldRepeatedSkillAttackMotion(u16 skillId);
    virtual void ProcessWillBeAttacked();
    virtual void SetModifyFactorOfmotionSpeed(int attackMT);
    virtual int GetAttackMotion();
    virtual void RegisterPos();
    virtual void UnRegisterPos();
    bool IsHidingOrCloaked() const { return (m_effectState & (kEffectStateHidingMask | kEffectStateCloakingMask)) != 0; }
    void StartHideFade(u32 durationMs);
    void CancelHideFade();
    bool IsHideFadeActive(u32 now) const;
    u32 GetHideFadeAlpha(u32 now) const;
    void SetFrenzyStatus(bool active, u32 remainingMs);
    bool IsFrenzyStatusActive(u32 now) const;
    void SetBloodsportStatus(bool active, u32 remainingMs);
    bool IsBloodsportStatusActive(u32 now) const;
    void SetEnergyCoatStatus(bool active, u32 remainingMs);
    bool IsEnergyCoatStatusActive(u32 now) const;
    void SetHallucinationWalkStatus(bool active, u32 remainingMs);
    bool IsHallucinationWalkStatusActive(u32 now) const;
    void SetMilleniumShieldsStatus(bool active, u32 remainingMs);
    bool IsMilleniumShieldsStatusActive(u32 now) const;
    static int FindLoopingStatusEffectIndex(int statusType);
    void SetLoopingStatusEffect(int statusIndex, bool active, u32 remainingMs);
    static int FindSongStatusIndex(int statusType);
    void SetSongStatus(int songIndex, bool active, u32 remainingMs, bool showOnset);
    void SetElementalSphereCastLevel(int level);
    void SetSphereStatus(int sphereIndex, bool active, int element = 0);
    bool IsSphereStatusActive(int sphereIndex) const;
    int GetSpherePresentationEffectId(int sphereIndex) const;
    void BeginRollingCutterCast();
    void CancelRollingCutterCast();
    void FinishRollingCutterCast();
    int GetRollingCutterSpinStep(u32 now) const;
    void SetRollingCutterStatus(bool active, int count = 0);
    void QueueWillBeAttacked(const WBA& hitInfo);
    // Skill sequences supply their own hit spacing instead of joining the normal-attack queue.
    u32 QueueDamageNumber(CGameActor* sourceActor, int value, u32 colorArgb, int kind,
        u32 delayMs = 0, bool serializeWhiteNumbers = true);
    void QueueDamageTotal(CGameActor* sourceActor, std::vector<DamageTotalUpdate> updates,
        bool showCriticalDecoration = false);
    void DeleteMatchingEffect(CMsgEffect* effect);
    void DeleteTotalNumber(int kind, const CMsgEffect* keepEffect = nullptr);
    void ProcessSkillRechargeGageOverlay(int screenCenterX, int screenTopY);
    void DestroySkillRechargeGage();

private:
    void AdvanceRepeatedSkillAttackMotion();

    struct RepeatedSkillAttackMotion {
        enum class Phase { Ready, Playing, Walking, OtherAction };
        u16 skillId = 0;
        u32 targetGid = 0;
        vector3d targetPos{};
        int remaining = 0;
        u32 swingMs = 0;
        int resumeRange = 0;
        bool requiresRange = false;
        Phase phase = Phase::Ready;
        SkillAttackMotionTiming timing;
    };
    RepeatedSkillAttackMotion m_repeatedSkillAttack;

    int m_emotionAction = -1;
    u32 m_emotionStartTick = 0;
    int m_emotionMotionCount = 0;
    double m_emotionFrameDurationMs = 0.0;

    struct SongStatusTiming {
        u32 startTick = 0;
        u32 durationMs = 0;
    };
    std::array<SongStatusTiming, 4> m_songStatuses{};

    struct StatusEffectTiming {
        bool active = false;
        u32 startTick = 0;
        u32 durationMs = 0;
    };
    std::array<StatusEffectTiming, 2> m_loopingStatusEffects{};
    StatusEffectTiming m_hallucinationWalkStatus;
    int m_rollingCutterCount = 0;
    int m_rollingCutterCountBeforeCast = 0;
    std::optional<u32> m_rollingCutterSpinStartTick;
};

class CMsgEffect : public CGameObject {
public:
    CMsgEffect();
    ~CMsgEffect() override;

    u8 OnProcess() override;
    void OnActorDeleted(const CGameActor* actor) override;
    void SetStartDelayMs(u32 milliseconds);
    void SetDamageTotalUpdates(std::vector<DamageTotalUpdate> updates, bool showCriticalDecoration);
    void SendMsg(CGameObject* sender, int msg, msgparam_t par1, msgparam_t par2, msgparam_t par3) override;
    void Render(matrix* viewMatrix) override;

    int m_msgEffectType;
    int m_digit;
    int m_numberValue;
    int m_sprShift;
    int m_spriteActionIndex;
    int m_spriteMotionIndex;
    int m_lastProcessedSpriteMotionIndex;
    int m_alpha;
    u32 m_masterGid;
    u32 m_colorArgb;
    u32 m_stateStartTick;
    u32 m_startDelayMs;
    vector3d m_pos;
    vector3d m_orgPos;
    vector3d m_destPos;
    vector3d m_destPos2;
    vector3d m_followRenderPos;
    float m_zoom;
    float m_orgZoom;
    float m_followTravelDistance;
    u32 m_followLastRenderFrame;
    u32 m_followRenderTick;
    std::string m_customSpritePath;
    std::string m_customActPath;
    CGameActor* m_masterActor;
    u8 m_isVisible;
    u8 m_isDisappear;
    u8 m_removedFromOwner;
    u8 m_followInitialized;
    u8 m_followRenderInitialized;
    u8 m_followRenderAfterOwner;

private:
    std::vector<DamageTotalUpdate> m_damageTotalUpdates;
    std::size_t m_nextDamageTotalUpdate = 0;
    bool m_showCriticalDamageTotalDecoration = false;
};

void SetRuntimeActorCameraLongitude(float longitude);
// Call after actors are destroyed and before shutting down the render device.
void ClearSharedActorBillboardCaches();

struct ActorBillboardAnimation {
    bool enabled = false;
    bool sharpPixels = false;
    int sharpness = 4;
    ActMotionSample body;
    std::array<ActMotionSample, 3> accessories{};

    bool operator==(const ActorBillboardAnimation& other) const {
        return enabled == other.enabled && sharpPixels == other.sharpPixels
            && sharpness == other.sharpness && body == other.body && accessories == other.accessories;
    }
    bool operator<(const ActorBillboardAnimation& other) const {
        if (enabled != other.enabled) return enabled < other.enabled;
        if (sharpPixels != other.sharpPixels) return sharpPixels < other.sharpPixels;
        if (sharpness != other.sharpness) return sharpness < other.sharpness;
        if (body != other.body) return body < other.body;
        return accessories < other.accessories;
    }
};

class CGrannyPc : public CGameActor {
public:
    std::string m_imfName;
    int m_honor;
    int m_virtue;
    int m_headDir;
    int m_head;
    int m_headPalette;
    int m_weapon;
    int m_accessory;
    int m_accessory2;
    int m_accessory3;
    int m_shield;
    int m_shoe;
    int m_renderWithoutLayer;
    std::string m_headPaletteName;
    void* m_gage; // UIPcGage
    int m_pk_rank;
    int m_pk_total;
    C3dGrannyModelRes* m_GrannyActorRes;
    C3dGrannyModelRes* m_GrannyPartRes[10];
    granny_model_instance* m_Instance;
    void* m_rp[30]; // RPMesh
    void* m_rpPart[10][30];
    granny_pnt332_vertex* m_matVer[30];
    granny_pnt332_vertex* m_matVerPart[10][30];
    u32 m_fAniCnt[4]; // granny_system_clock
    u32 m_fLastAniCnt[4];
    float m_GameClock;
    int m_curAction;
    int m_baseAction;
    float m_fCurRot;
    u8 m_RenderAlpha;
    u32 m_nVertCol;
    int m_nLastActAnimation;
    int m_curFrame;
    char m_strJobFn[260];
    int m_nRenderType;
    void* m_pCellTex; // CTexture
    granny_control* m_Control[20];
    u8 m_isFirstProcess;
    int m_nUpdateAniFlag;
    void* m_pTex[10][30];
    void* m_pFaceArr[10][30];
    int m_nIndexNo[10][30];
    matrix m_matPose[30];
    char m_strJobSymbol[3];
    char m_strPartSymbol[8][30];
    char m_strBoneSymbol[3];
    void* m_pWorldPose; // granny_world_pose
    void* m_shadowTex; // CTexture
    std::vector<vector3d> m_shadowDotList;
    HairInfo m_hair;

    CGrannyPc();
    virtual ~CGrannyPc();
    virtual void SetAction(int act, int mot, int type) override;
    virtual void Render();
};

struct ActorBillboardGeometry {
    int width;
    int height;
    int anchorX;
    int anchorY;
    tagRECT opaqueBounds;
};

struct HallucinationWalkAfterimage {
    vector3d position;
    ActorBillboardGeometry geometry;
    std::shared_ptr<CTexture> texture;
    u32 tick;
};

struct HallucinationWalkTrail {
    vector3d lastPosition;
    std::optional<HallucinationWalkAfterimage> pending;
    std::deque<HallucinationWalkAfterimage> copies;
};

class CPc : public CGameActor {
public:
    CPc();
    virtual ~CPc();
    virtual void SetState(int state) override;
    virtual void SetModifyFactorOfmotionSpeed(int attackMT) override;

    void InvalidateBillboard();
    bool EnsureBillboardTexture(float cameraLongitude);
    std::shared_ptr<CTexture> RetainBillboardTexture();
    void WarmupCommonBillboardCache();

    std::string m_imfName;
    int m_honor, m_virtue, m_headDir, m_head, m_headPalette, m_weapon;
    int m_accessory, m_accessory2, m_accessory3, m_shield, m_shoe, m_shoe_count;
    vector3d shoe_pos;
    int m_renderWithoutLayer;
    std::string m_headPaletteName;
    UIPcGage* m_gage;
    int m_pk_rank, m_pk_total;
    std::vector<CSprRes*> m_sprResList;
    std::vector<CActRes*> m_actResList;
    CTexture* m_billboardTexture;
    std::shared_ptr<CTexture> m_sharedBillboardTexture;
    std::unique_ptr<HallucinationWalkTrail> m_hallucinationWalkTrail;
    int m_billboardTextureOwned;
    // Logical sprite pixels; the texture can contain a 2x raster of this surface.
    int m_billboardTextureWidth;
    int m_billboardTextureHeight;
    int m_billboardAnchorX;
    int m_billboardAnchorY;
    tagRECT m_billboardOpaqueBounds;
    int m_cachedBillboardBodyAction;
    int m_cachedBillboardHeadMotion;
    int m_cachedBillboardJob;
    int m_cachedBillboardHead;
    int m_cachedBillboardSex;
    int m_cachedBillboardBodyPalette;
    int m_cachedBillboardBodyStyle;
    int m_cachedBillboardHeadPalette;
    int m_cachedBillboardWeapon;
    int m_cachedBillboardShield;
    int m_cachedBillboardAccessory;
    int m_cachedBillboardAccessory2;
    int m_cachedBillboardAccessory3;
    std::array<int, 3> m_cachedBillboardAccessoryMotions;
    ActorBillboardAnimation m_cachedBillboardAnimation;
    u32 m_accessoryAnimationStartTick;
    int m_cachedNonPcResourceJob;
    CActRes* m_cachedNonPcActRes;
    CSprRes* m_cachedNonPcSprRes;
};

class CPlayer : public CPc {
public:
    CPlayer();
    virtual ~CPlayer();

    void ProcessPreMove();

    int m_destCellX, m_destCellZ;
    u32 m_attackReqTime, m_preMoveStartTick;
    PROCEEDTYPE m_proceedType;
    int m_preMoveOn, m_attackMode, m_isAttackRequest, m_isWaitingMoveAck, m_isPreengageStateOfMove;
    u32 m_proceedTargetGid, m_totalAttackReqCnt, m_tickOfMoveForAttack, m_moveReqTick, m_standTick;
    int m_skillId, m_skillAttackRange, m_skillUseLevel, m_gSkillDx, m_gSkillDy, m_preengageXOfMove, m_preengageYOfMove;
    CRagEffect* m_statusEffect;
};

class CSkill : public CGameActor {
public:
    u32 m_launchCnt, m_SkillStartTime, m_aid;
    C3dActor* m_3dactor;
    CRagEffect* m_LoopEffect;
    int m_effectId;
};

class CItem : public CRenderObject {
public:
    CItem();
    ~CItem() override;

    u8 OnProcess() override;
    void Render(matrix* viewMatrix) override;
    int Get8Dir(float rot) override;

    bool EnsureBillboardTexture();
    void InvalidateBillboard();
    void TriggerDropAnimation();

    std::string m_itemName;
    std::string m_resourceName;
    u32 m_aid;
    u32 m_itemId;
    u16 m_amount;
    u16 m_tileX;
    u16 m_tileY;
    u8 m_identified;
    u8 m_subX;
    u8 m_subY;
    int m_isJumping;
    float m_sfallingSpeed, m_sPosY;
    CTexture* m_billboardTexture;
    int m_billboardTextureOwned;
    int m_billboardTextureWidth;
    int m_billboardTextureHeight;
    int m_billboardAnchorX;
    int m_billboardAnchorY;
    tagRECT m_billboardOpaqueBounds;
    int m_cachedBillboardMotion;
};
