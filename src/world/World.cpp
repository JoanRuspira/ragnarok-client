#include "World.h"
#include "world/MsgEffect.h"
#include "world/3dActor.h"
#include "world/RagEffect.h"
#include "DebugLog.h"
#include "render/Prim.h"
#include "render/Renderer.h"
#include "render/DC.h"
#include "render3d/Device.h"
#include "render3d/RenderDevice.h"
#include "render3d/GraphicsSettings.h"
#include "core/File.h"
#include "res/ActRes.h"
#include "res/GndRes.h"
#include "res/ModelRes.h"
#include "res/Res.h"
#include "res/Sprite.h"
#include "res/Texture.h"
#include "res/WorldRes.h"
#include "session/Session.h"
#include "main/WinMain.h"
#include "ui/UIPcGage.h"

#include <mmsystem.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <deque>
#include <map>
#include <string>
#include <vector>

CWorld g_world;

namespace {
double WorldNowMs()
{
    static LARGE_INTEGER freq = [] {
        LARGE_INTEGER value{};
        QueryPerformanceFrequency(&value);
        return value;
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * 1000.0 / static_cast<double>(freq.QuadPart);
}

constexpr int kSceneGraphMaxLevel = 2;
constexpr float kNearPlane = 10.0f;
constexpr float kGroundSubmitNearPlane = 80.0f;
constexpr float kAttrTileDepthBias = 0.0010f;
constexpr float kPlayerBillboardWorldHeightScale = 2.0f;
constexpr float kActorBillboardScaleAnchorY = 110.0f;
constexpr float kPlayerBillboardDepthWorldBiasScale = 0.35f;
constexpr float kPlayerBillboardDepthWorldBiasMin = 0.75f;
constexpr float kPlayerBillboardDepthWorldBiasMax = 3.0f;
constexpr float kPlayerBillboardDepthHeightBiasFactor = 0.45f;
constexpr float kPlayerBillboardTopDepthForwardBiasScale = 0.85f;
constexpr int kActorLabelBaseYOffset = 4;
constexpr int kPlayerLabelBaseYOffset = 22;
constexpr int kActorSpeechBubbleHeadGapPx = 26;
constexpr int kActorSpeechBubbleMinOffsetPx = 88;
constexpr int kActorSpeechBubbleMaxOffsetPx = 164;
constexpr float kGroundItemScreenScale = 1.6f;
constexpr unsigned short kGroundQuadIndices[6] = { 0, 1, 2, 0, 2, 3 };
constexpr bool kSubmitGroundSideFaces = true;
constexpr bool kDebugGroundFlatColors = false;
constexpr bool kDebugGroundCanonicalUvs = false;
constexpr bool kDebugGroundTestTexture = false;
constexpr bool kRejectOversizedGroundFaces = false;
constexpr bool kUseGroundLightmaps = true;
constexpr bool kLogGnd = false;
constexpr bool kLogGround = false;
constexpr unsigned int kGroundLightmapUpscaleFactor = 2u;
constexpr int kLightmapEdge = 8;
constexpr int kLightmapAtlasEdge = 256;
constexpr float kPortalBaseHeightOffset = 0.05f;
constexpr int kPortalAuraParticleCount = 36;
constexpr int kPortalWindParticleCount = 24;
constexpr int kPortalRingSegments = 32;
constexpr float kPortalGroundDepthBias = 0.0002f;
constexpr float kFixedEffectBaseHeightOffset = 0.0f;
constexpr float kBackgroundObjectCullNearZ = kNearPlane;
constexpr float kBackgroundObjectCullFarZ = 6000.0f;
constexpr float kBackgroundObjectCullPadding = 32.0f;
constexpr float kBackgroundTinyPropCullNearZ = 250.0f;
constexpr float kBackgroundTinyPropCullFarZ = 900.0f;
constexpr float kBackgroundTinyPropMinProjectedRadiusNear = 18.0f;
constexpr float kBackgroundTinyPropMinProjectedRadiusFar = 36.0f;
constexpr float kBackgroundSmallPropCullNearZ = 600.0f;
constexpr float kBackgroundSmallPropCullFarZ = 1400.0f;
constexpr float kBackgroundSmallPropMinProjectedRadiusNear = 10.0f;
constexpr float kBackgroundSmallPropMinProjectedRadiusFar = 18.0f;
constexpr float kBackgroundMediumPropCullNearZ = 900.0f;
constexpr float kBackgroundMediumPropCullFarZ = 1800.0f;
constexpr float kBackgroundMediumPropMinProjectedRadiusNear = 6.0f;
constexpr float kBackgroundMediumPropMinProjectedRadiusFar = 12.0f;
constexpr u32 kBackgroundAnimNearInterval = 1;
constexpr u32 kBackgroundAnimMidInterval = 2;
constexpr u32 kBackgroundAnimFarInterval = 4;
constexpr u32 kBackgroundAnimVeryFarInterval = 8;
constexpr float kSkyboxActorScale = 30.0f;
constexpr float kSkyboxCameraHeightOffset = 1200.0f;
constexpr float kSkyboxAnimSpeed = 0.033333335f;
constexpr float kBackgroundAnimNearDistance = 30.0f;
constexpr float kBackgroundAnimMidDistance = 60.0f;
constexpr float kBackgroundAnimFarDistance = 120.0f;
constexpr u32 kWaterDefaultColor = 0x90FFFFFFu;
constexpr float kWaterTexUvScale = 0.25f;
constexpr u32 kWaterAnimationTicksPerSecond = 60;
constexpr int kLightmapsPerAtlasRow = kLightmapAtlasEdge / kLightmapEdge;
constexpr int kLightmapsPerAtlas = kLightmapsPerAtlasRow * kLightmapsPerAtlasRow;
constexpr float kGroundCullWidthFactor = 6.0f;
constexpr float kGroundCullHeightFactor = 6.0f;
constexpr int kGroundCullMarginTiles = 14;
constexpr int kJobWarpNpc = 0x2D;
constexpr int kJobWarpPortal = 0x80;
constexpr int kJobPreWarpPortal = 0x81;
constexpr unsigned int kActorShadowOpacity = 150u;
constexpr float kActorShadowSizeScale = 1.2f;
constexpr float kActorBillboardDepthBias = 0.0005f;
constexpr float kEnemyHoverStickyPadding = 24.0f;

enum class PortalVisualStyle {
    Ready,
    WarpZone,
    Portal,
};

bool ContainsIgnoreCaseAscii(const char* text, const char* needle)
{
    if (!text || !needle || !*needle) {
        return false;
    }

    const size_t needleLength = std::strlen(needle);
    for (const char* cursor = text; *cursor; ++cursor) {
        size_t matchLength = 0;
        while (matchLength < needleLength) {
            const unsigned char textCh = static_cast<unsigned char>(cursor[matchLength]);
            if (!textCh) {
                return false;
            }

            const unsigned char needleCh = static_cast<unsigned char>(needle[matchLength]);
            const unsigned char foldedText = static_cast<unsigned char>(std::tolower(textCh));
            const unsigned char foldedNeedle = static_cast<unsigned char>(std::tolower(needleCh));
            if (foldedText != foldedNeedle) {
                break;
            }

            ++matchLength;
        }

        if (matchLength == needleLength) {
            return true;
        }
    }

    return false;
}

bool IsMonsterLikeHoverActor(const CGameActor* actor)
{
    if (!actor || actor->m_isPc != 0) {
        return false;
    }

    const int job = actor->m_job;
    return job >= 1000 && (job < 6001 || job > 6047);
}

bool IsUntargetableDeadHoverActor(const CGameActor* actor)
{
    if (!actor || actor->m_isPc != 0) {
        return false;
    }

    return actor->m_stateId == kGameActorDeathStateId;
}

float ComputePointToRectDistanceSq(float x, float y, float left, float top, float right, float bottom)
{
    const float dx = x < left ? (left - x) : (x > right ? (x - right) : 0.0f);
    const float dy = y < top ? (top - y) : (y > bottom ? (y - bottom) : 0.0f);
    return dx * dx + dy * dy;
}

vector3d NormalizeVec3(const vector3d& value);
vector3d ScaleVec3(const vector3d& value, float scale);
vector3d AddVec3(const vector3d& a, const vector3d& b);
vector3d CrossVec3(const vector3d& a, const vector3d& b);
bool ProjectPoint(const CRenderer& renderer, const matrix& viewMatrix, const vector3d& point, tlvertex3d* outVertex);
void SubmitScreenSpaceBillboard(const tlvertex3d& anchor,
    CTexture* texture,
    float centerOffsetX,
    float centerOffsetY,
    float width,
    float height,
    unsigned int color,
    D3DBLEND destBlend,
    float alphaSortKey,
    int renderFlags = 1,
    bool useFaceBlend = false);
bool GetGroundItemScreenRect(const matrix& viewMatrix,
    const CItem& item,
    RECT* outRect,
    int* outCenterX,
    int* outTopY,
    int* outLabelY,
    float* outDepth)
{
    if (outRect) {
        std::memset(outRect, 0, sizeof(*outRect));
    }
    if (outCenterX) {
        *outCenterX = 0;
    }
    if (outTopY) {
        *outTopY = 0;
    }
    if (outLabelY) {
        *outLabelY = 0;
    }
    if (outDepth) {
        *outDepth = 1.0f;
    }

    if (!item.m_isVisible) {
        return false;
    }

    CItem* mutableItem = const_cast<CItem*>(&item);
    if (!mutableItem->EnsureBillboardTexture()
        || item.m_billboardTextureWidth <= 0
        || item.m_billboardTextureHeight <= 0) {
        return false;
    }

    tlvertex3d projectedBase{};
    if (!ProjectPoint(g_renderer, viewMatrix, item.m_pos, &projectedBase)) {
        return false;
    }

    const float scaledAnchorX = static_cast<float>(item.m_billboardAnchorX) * kGroundItemScreenScale;
    const float scaledAnchorY = static_cast<float>(item.m_billboardAnchorY) * kGroundItemScreenScale;
    const float scaledWidth = static_cast<float>(item.m_billboardTextureWidth) * kGroundItemScreenScale;
    const float scaledHeight = static_cast<float>(item.m_billboardTextureHeight) * kGroundItemScreenScale;
    const float left = projectedBase.x - scaledAnchorX;
    const float top = projectedBase.y - scaledAnchorY;
    const float right = left + scaledWidth;
    const float bottom = top + scaledHeight;
    if (!std::isfinite(left) || !std::isfinite(top) || !std::isfinite(right) || !std::isfinite(bottom)) {
        return false;
    }

    if (outRect) {
        outRect->left = static_cast<LONG>(std::lround(left));
        outRect->top = static_cast<LONG>(std::lround(top));
        outRect->right = static_cast<LONG>(std::lround(right));
        outRect->bottom = static_cast<LONG>(std::lround(bottom));
    }
    if (outCenterX) {
        *outCenterX = static_cast<int>(std::lround((left + right) * 0.5f));
    }
    if (outTopY) {
        *outTopY = static_cast<int>(std::lround(top));
    }
    if (outLabelY) {
        *outLabelY = static_cast<int>(std::lround(top));
    }
    if (outDepth) {
        *outDepth = projectedBase.z;
    }
    return true;
}
float GroundCoordX(int x, int width, float zoom);
float GroundCoordZ(int y, int height, float zoom);

bool IsPortalLikeEffect(const C3dWorldRes::effectSrcInfo& effect)
{
    return effect.type == 80
        || effect.type == 81
        || ContainsIgnoreCaseAscii(effect.name, "portal")
        || ContainsIgnoreCaseAscii(effect.name, "warp");
}

bool IsPortalActorJob(int job)
{
    return job == kJobWarpNpc
        || job == kJobWarpPortal
        || job == kJobPreWarpPortal;
}

float ResolveFixedEffectRadius(const C3dWorldRes::effectSrcInfo& effect)
{
    const float paramRadius = (std::max)(std::fabs(effect.param[0]), std::fabs(effect.param[1]));
    if (IsPortalLikeEffect(effect) && paramRadius > 0.0f) {
        return (std::max)(4.0f, paramRadius * 0.4f);
    }

    if (paramRadius > 0.0f) {
        return (std::max)(0.9f, paramRadius * 0.05f);
    }

    return IsPortalLikeEffect(effect) ? 6.0f : 3.5f;
}

float ResolveFixedEffectHeight(const C3dWorldRes::effectSrcInfo& effect)
{
    if (effect.type == 44) {
        return 6.0f;
    }

    if (IsPortalLikeEffect(effect)) {
        return 4.0f;
    }

    return 2.5f;
}

COLORREF ResolveFixedEffectColor(const C3dWorldRes::effectSrcInfo& effect)
{
    if (IsPortalLikeEffect(effect)) {
        return RGB(86, 196, 255);
    }

    switch (effect.type % 4) {
    case 0: return RGB(255, 196, 86);
    case 1: return RGB(140, 226, 255);
    case 2: return RGB(196, 132, 255);
    default: return RGB(255, 142, 112);
    }
}

unsigned int PackPortalColor(unsigned int alpha, COLORREF color)
{
    return (alpha << 24)
        | (static_cast<unsigned int>(GetRValue(color)) << 16)
        | (static_cast<unsigned int>(GetGValue(color)) << 8)
        | static_cast<unsigned int>(GetBValue(color));
}

float WrapUnit(float value)
{
    value = std::fmod(value, 1.0f);
    if (value < 0.0f) {
        value += 1.0f;
    }
    return value;
}

CTexture* GetPortalParticleTexture(bool cloudTexture)
{
    static CTexture* glowTexture = nullptr;
    static CTexture* cloud = nullptr;

    CTexture*& texture = cloudTexture ? cloud : glowTexture;
    if (texture) {
        return texture;
    }

    constexpr int kTextureSize = 64;
    std::vector<unsigned int> pixels(static_cast<size_t>(kTextureSize) * static_cast<size_t>(kTextureSize), 0u);
    for (int y = 0; y < kTextureSize; ++y) {
        for (int x = 0; x < kTextureSize; ++x) {
            const float fx = (static_cast<float>(x) + 0.5f) / static_cast<float>(kTextureSize) * 2.0f - 1.0f;
            const float fy = (static_cast<float>(y) + 0.5f) / static_cast<float>(kTextureSize) * 2.0f - 1.0f;
            const float radius = std::sqrt(fx * fx + fy * fy);
            const float angle = std::atan2(fy, fx);

            float alpha = 0.0f;
            if (cloudTexture) {
                const float swirl = 0.5f + 0.5f * std::sin(angle * 3.0f + radius * 10.0f);
                const float plume = (std::max)(0.0f, 1.0f - radius);
                alpha = plume * plume * (0.45f + 0.55f * swirl);
            } else {
                const float core = (std::max)(0.0f, 1.0f - radius);
                const float ring = (std::max)(0.0f, 1.0f - std::fabs(radius - 0.58f) * 3.0f);
                alpha = (std::max)(core * core * core, ring * 0.85f);
            }

            const unsigned int alphaByte = static_cast<unsigned int>((std::min)(255.0f, alpha * 255.0f));
            pixels[static_cast<size_t>(y) * static_cast<size_t>(kTextureSize) + static_cast<size_t>(x)]
                = (alphaByte << 24)
                | (alphaByte << 16)
                | (alphaByte << 8)
                | alphaByte;
        }
    }

    texture = g_texMgr.CreateTexture(kTextureSize, kTextureSize, pixels.data(), PF_A8R8G8B8, false);
    return texture;
}

CTexture* GetPortalAuraTexture()
{
    static CTexture* auraTexture = nullptr;
    if (auraTexture) {
        return auraTexture;
    }

    constexpr int kTextureSize = 64;
    std::vector<unsigned int> pixels(static_cast<size_t>(kTextureSize) * static_cast<size_t>(kTextureSize), 0u);
    for (int y = 0; y < kTextureSize; ++y) {
        for (int x = 0; x < kTextureSize; ++x) {
            const float fx = (static_cast<float>(x) + 0.5f) / static_cast<float>(kTextureSize) * 2.0f - 1.0f;
            const float fy = (static_cast<float>(y) + 0.5f) / static_cast<float>(kTextureSize) * 2.0f - 1.0f;
            const float radius = std::sqrt(fx * fx + fy * fy);
            const float angle = std::atan2(fy, fx);
            const float streak = 0.5f + 0.5f * std::sin(angle * 6.0f + radius * 14.0f);
            const float core = (std::max)(0.0f, 1.0f - radius);
            const float alpha = core * core * (0.35f + 0.65f * streak);
            const unsigned int alphaByte = static_cast<unsigned int>((std::min)(255.0f, alpha * 255.0f));
            pixels[static_cast<size_t>(y) * static_cast<size_t>(kTextureSize) + static_cast<size_t>(x)]
                = (alphaByte << 24)
                | (alphaByte << 16)
                | (alphaByte << 8)
                | alphaByte;
        }
    }

    auraTexture = g_texMgr.CreateTexture(kTextureSize, kTextureSize, pixels.data(), PF_A8R8G8B8, false);
    return auraTexture;
}

CTexture* GetPortalRingTexture()
{
    static CTexture* ringTexture = nullptr;
    if (ringTexture) {
        return ringTexture;
    }

    constexpr int kTextureSize = 128;
    std::vector<unsigned int> pixels(static_cast<size_t>(kTextureSize) * static_cast<size_t>(kTextureSize), 0u);
    for (int y = 0; y < kTextureSize; ++y) {
        for (int x = 0; x < kTextureSize; ++x) {
            const float fx = (static_cast<float>(x) + 0.5f) / static_cast<float>(kTextureSize) * 2.0f - 1.0f;
            const float fy = (static_cast<float>(y) + 0.5f) / static_cast<float>(kTextureSize) * 2.0f - 1.0f;
            const float radius = std::sqrt(fx * fx + fy * fy);
            const float angle = std::atan2(fy, fx);
            const float ring = (std::max)(0.0f, 1.0f - std::fabs(radius - 0.68f) * 10.0f);
            const float innerGlow = (std::max)(0.0f, 1.0f - std::fabs(radius - 0.48f) * 8.0f) * 0.35f;
            const float streak = 0.55f + 0.45f * std::sin(angle * 8.0f + radius * 18.0f);
            const float alpha = (ring + innerGlow) * streak;
            const unsigned int alphaByte = static_cast<unsigned int>((std::min)(255.0f, alpha * 255.0f));
            pixels[static_cast<size_t>(y) * static_cast<size_t>(kTextureSize) + static_cast<size_t>(x)]
                = (alphaByte << 24)
                | (alphaByte << 16)
                | (alphaByte << 8)
                | alphaByte;
        }
    }

    ringTexture = g_texMgr.CreateTexture(kTextureSize, kTextureSize, pixels.data(), PF_A8R8G8B8, false);
    return ringTexture;
}

CTexture* GetEffectTexture(const char* path)
{
    if (!path || !*path) {
        return nullptr;
    }

    static std::map<std::string, CTexture*> cache;
    static std::map<std::string, bool> loggedMissing;
    const std::string key(path);
    const auto it = cache.find(key);
    if (it != cache.end()) {
        return it->second;
    }

    CTexture* texture = g_texMgr.GetTexture(path, false);
    if (texture == &CTexMgr::s_dummy_texture) {
        texture = nullptr;
    }
    if (!texture && !loggedMissing[key]) {
        DbgLog("[World] missing effect texture '%s'\n", path);
        loggedMissing[key] = true;
    }
    cache.emplace(key, texture);
    return texture;
}

CTexture* GetAngelWingTexture()
{
    return GetEffectTexture("data\\texture\\effect\\wing003.bmp");
}

CTexture* GetJobLevelTexture()
{
    return GetEffectTexture("data\\texture\\effect\\explosive_1_128.bmp");
}

void SetDebugTextureName(CTexture* texture, const char* name)
{
    if (!texture || !name || name[0] == '\0') {
        return;
    }

    std::strncpy(texture->m_texName, name, sizeof(texture->m_texName) - 1);
    texture->m_texName[sizeof(texture->m_texName) - 1] = '\0';
}

CTexture* CreateProceduralArrowProjectileTexture()
{
    constexpr int kWidth = 64;
    constexpr int kHeight = 16;
    std::vector<unsigned int> pixels(static_cast<size_t>(kWidth) * static_cast<size_t>(kHeight), 0u);
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            float alpha = 0.0f;
            const float fy = static_cast<float>(y - kHeight / 2);
            if (x >= 8 && x < 44 && std::fabs(fy) <= 1.5f) {
                alpha = 0.85f;
            }
            if (x >= 42) {
                const float tip = static_cast<float>(x - 42) / 21.0f;
                const float maxOffset = 6.0f * (1.0f - tip);
                if (std::fabs(fy) <= maxOffset) {
                    alpha = 1.0f;
                }
            }
            if (x < 12 && std::fabs(fy) <= 3.0f) {
                alpha = (std::max)(alpha, 0.55f);
            }
            if (alpha <= 0.0f) {
                continue;
            }
            const unsigned int a = static_cast<unsigned int>(alpha * 255.0f);
            const unsigned int color = (a << 24) | 0x00F2E3C4u;
            pixels[static_cast<size_t>(y) * static_cast<size_t>(kWidth) + static_cast<size_t>(x)] = color;
        }
    }

    CTexture* texture = g_texMgr.CreateTexture(kWidth, kHeight, pixels.data(), PF_A8R8G8B8, false);
    SetDebugTextureName(texture, "__projectile_arrow__");
    return texture;
}

CTexture* CreateProceduralStoneProjectileTexture()
{
    constexpr int kSize = 32;
    std::vector<unsigned int> pixels(static_cast<size_t>(kSize) * static_cast<size_t>(kSize), 0u);
    const float center = (static_cast<float>(kSize) - 1.0f) * 0.5f;
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const float dx = static_cast<float>(x) - center;
            const float dy = static_cast<float>(y) - center;
            const float radius = std::sqrt(dx * dx + dy * dy);
            if (radius > 11.5f) {
                continue;
            }
            const float edge = (std::max)(0.0f, 1.0f - (radius / 11.5f));
            const unsigned int alpha = static_cast<unsigned int>((0.35f + edge * 0.65f) * 255.0f);
            const unsigned int shade = static_cast<unsigned int>(150.0f + edge * 70.0f);
            const unsigned int pixel = (alpha << 24) | (shade << 16) | (shade << 8) | (shade - 10);
            pixels[static_cast<size_t>(y) * static_cast<size_t>(kSize) + static_cast<size_t>(x)] = pixel;
        }
    }

    CTexture* texture = g_texMgr.CreateTexture(kSize, kSize, pixels.data(), PF_A8R8G8B8, false);
    SetDebugTextureName(texture, "__projectile_stone__");
    return texture;
}

CTexture* GetArrowProjectileTexture()
{
    static CTexture* texture = nullptr;
    static bool resolved = false;
    if (resolved) {
        return texture;
    }

    resolved = true;
    texture = CreateProceduralArrowProjectileTexture();
    if (!texture) {
        const char* candidates[] = {
            "data\\texture\\effect\\icearrow.tga",
            "data\\texture\\effect\\throw.bmp",
            "data\\texture\\effect\\spear.bmp",
            "data\\texture\\effect\\line.bmp",
        };
        for (const char* candidate : candidates) {
            texture = GetEffectTexture(candidate);
            if (texture) {
                break;
            }
        }
    }
    return texture;
}

CTexture* GetStoneProjectileTexture()
{
    static CTexture* texture = nullptr;
    static bool resolved = false;
    if (resolved) {
        return texture;
    }

    resolved = true;
    texture = CreateProceduralStoneProjectileTexture();
    if (!texture) {
        const char* candidates[] = {
            "data\\texture\\effect\\stone.tga",
            "data\\texture\\effect\\stone.bmp",
            "data\\texture\\effect\\stone64.bmp",
            "data\\texture\\effect\\throw.bmp",
        };
        for (const char* candidate : candidates) {
            texture = GetEffectTexture(candidate);
            if (texture) {
                break;
            }
        }
    }
    return texture;
}

CTexture* GetActorShadowTexture(CWorld& world)
{
    if (world.m_actorShadowTexture) {
        return world.m_actorShadowTexture;
    }

    // Share one soft contact mask; apply opacity once through vertex color.
    constexpr int size = 64;
    std::array<unsigned int, size * size> pixels{};
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) * 2.0f / size - 1.0f;
            const float v = (static_cast<float>(y) + 0.5f) * 2.0f / size - 1.0f;
            const float falloff = (std::max)(0.0f, 1.0f - u * u - v * v);
            const unsigned int alpha = static_cast<unsigned int>(falloff * 255.0f + 0.5f);
            pixels[static_cast<size_t>(y) * size + x] = alpha << 24;
        }
    }

    CTexture* texture = new CTexture();
    if (!texture->Create(size, size, PF_A8R8G8B8, false)) {
        delete texture;
        return nullptr;
    }
    std::strcpy(texture->m_texName, "__actor_contact_shadow__");
    if (!GetRenderDevice().UpdateTextureResource(texture, 0, 0, size, size,
            pixels.data(), true, size * static_cast<int>(sizeof(unsigned int)))) {
        delete texture;
        return nullptr;
    }
    world.m_actorShadowTexture = texture;
    return texture;
}

float ResolveActorShadowWidth(CWorld& world, const CPc& actor)
{
    if (actor.m_isPc != 0) {
        return 40.0f; // Hair, headgear and swinging weapons do not change the footprint.
    }
    const int job = actor.m_cachedBillboardJob;
    const auto cached = world.m_actorShadowWidths.find(job);
    if (cached != world.m_actorShadowWidths.end()) {
        return cached->second;
    }

    float width = 32.0f;
    const CActRes* act = actor.m_cachedNonPcActRes;
    const CSprRes* spr = actor.m_cachedNonPcSprRes;
    if (act && spr) {
        // Measure idle poses once per appearance, rather than resizing on
        // each walk/attack frame or camera direction change.
        for (size_t action = 0; action < (std::min)(size_t{8}, act->actions.size()); ++action) {
            for (const CMotion& motion : act->actions[action].motions) {
                float left = 0.0f;
                float right = 0.0f;
                for (const CSprClip& clip : motion.sprClips) {
                    if (clip.sprIndex < 0 || clip.a == 0) {
                        continue;
                    }
                    const SprImg* image = spr->GetSprite(clip.clipType, clip.sprIndex);
                    if (!image || !std::isfinite(clip.zoomX) || !std::isfinite(clip.zoomY)) {
                        continue;
                    }
                    const float radians = static_cast<float>(clip.angle) * 3.14159265f / 180.0f;
                    const float extent = 0.5f * (std::fabs(image->width * clip.zoomX * std::cos(radians))
                        + std::fabs(image->height * clip.zoomY * std::sin(radians)));
                    left = (std::min)(left, static_cast<float>(clip.x) - extent);
                    right = (std::max)(right, static_cast<float>(clip.x) + extent);
                }
                width = (std::max)(width, (right - left) * 0.85f + 8.0f);
            }
        }
    }
    width = (std::min)(96.0f, width);
    world.m_actorShadowWidths[job] = width;
    return width;
}

bool SampleActorShadowGround(const CWorld& world, vector3d* point, bool clipToMapBoundary)
{
    if (!point || !std::isfinite(point->x) || !std::isfinite(point->z)) {
        return false;
    }
    const C3dGround* ground = world.m_ground;
    if (ground && ground->m_zoom > 0.0f) {
        float localX = point->x / ground->m_zoom + ground->m_width * 0.5f;
        float localZ = point->z / ground->m_zoom + ground->m_height * 0.5f;
        if (localX < 0.0f || localZ < 0.0f || localX >= ground->m_width || localZ >= ground->m_height) {
            if (!clipToMapBoundary || ground->m_width <= 0 || ground->m_height <= 0) {
                return false;
            }
            // Clip the footprint at the map edge instead of dropping the whole
            // shadow when an outer corner falls beyond the rendered ground.
            localX = (std::max)(0.0f, (std::min)(localX,
                std::nextafter(static_cast<float>(ground->m_width), 0.0f)));
            localZ = (std::max)(0.0f, (std::min)(localZ,
                std::nextafter(static_cast<float>(ground->m_height), 0.0f)));
            point->x = (localX - ground->m_width * 0.5f) * ground->m_zoom;
            point->z = (localZ - ground->m_height * 0.5f) * ground->m_zoom;
        }
        const int x = static_cast<int>(localX);
        const int z = static_cast<int>(localZ);
        const CGroundCell* cell = ground->GetCell(x, z);
        if (!cell || cell->topSurfaceId < 0) {
            return false;
        }
        const float u = localX - x;
        const float v = localZ - z;
        // Match the visible GND triangles; the separate walk-grid height can
        // differ enough to bury a shadow beneath the rendered surface.
        point->y = u + v <= 1.0f
            ? cell->h[0] + u * (cell->h[1] - cell->h[0]) + v * (cell->h[2] - cell->h[0])
            : cell->h[3] + (1.0f - u) * (cell->h[2] - cell->h[3]) + (1.0f - v) * (cell->h[1] - cell->h[3]);
    } else if (world.m_attr) {
        point->y = world.m_attr->GetHeight(point->x, point->z);
    }
    return std::isfinite(point->y);
}

float DepthFromOow(float oow)
{
    if (oow <= 0.0f || !std::isfinite(oow)) {
        return 1.0f;
    }
    const float clipZ = 1.0f / oow;
    const float depth = (1500.0f / (1500.0f - kNearPlane)) * (clipZ - kNearPlane) * oow;
    return (std::min)(1.0f, (std::max)(0.0f, depth));
}

void SubmitScreenSpacePerspectiveSprite(float left,
    float top,
    float right,
    float bottom,
    float oowBottom,
    float oowTop,
    float angleDegrees,
    CTexture* texture,
    unsigned int color,
    D3DBLEND destBlend,
    int renderFlags)
{
    if (!texture || right <= left || bottom <= top || oowBottom <= 0.0f || oowTop <= 0.0f) {
        return;
    }

    RPFace* face = g_renderer.BorrowNullRP();
    if (!face) {
        return;
    }

    face->primType = D3DPT_TRIANGLESTRIP;
    face->verts = face->m_verts;
    face->numVerts = 4;
    face->indices = nullptr;
    face->numIndices = 0;
    face->tex = texture;
    face->mtPreset = 0;
    face->cullMode = D3DCULL_NONE;
    face->srcAlphaMode = D3DBLEND_SRCALPHA;
    face->destAlphaMode = destBlend;
    face->alphaSortKey = (std::min)(oowBottom, oowTop);

    if (std::fabs(angleDegrees) <= 0.001f) {
        face->m_verts[0].x = left + 0.5f;
        face->m_verts[0].y = top + 0.5f;
        face->m_verts[1].x = right + 0.5f;
        face->m_verts[1].y = top + 0.5f;
        face->m_verts[2].x = left + 0.5f;
        face->m_verts[2].y = bottom + 0.5f;
        face->m_verts[3].x = right + 0.5f;
        face->m_verts[3].y = bottom + 0.5f;
    } else {
        const float radians = angleDegrees * (3.14159265f / 180.0f);
        const float cs = std::cos(radians);
        const float sn = std::sin(radians);
        const float halfWidth = (right - left) * 0.5f;
        const float halfHeight = (bottom - top) * 0.5f;
        const float centerX = left + halfWidth;
        const float centerY = top + halfHeight;

        const float x1cs = -halfWidth * cs;
        const float x1sn = -halfWidth * sn;
        const float x2cs = halfWidth * cs;
        const float x2sn = halfWidth * sn;
        const float ysn = -sn * halfHeight;
        const float ycs = cs * halfHeight;
        const float negYcs = -ycs;

        face->m_verts[0].x = x1cs - ysn + centerX + 0.5f;
        face->m_verts[0].y = negYcs + x1sn + centerY + 0.5f;
        face->m_verts[1].x = x2cs - ysn + centerX + 0.5f;
        face->m_verts[1].y = negYcs + x2sn + centerY + 0.5f;
        face->m_verts[2].x = x1cs + sn * halfHeight + centerX + 0.5f;
        face->m_verts[2].y = ycs + x1sn + centerY + 0.5f;
        face->m_verts[3].x = x2cs + sn * halfHeight + centerX + 0.5f;
        face->m_verts[3].y = ycs + x2sn + centerY + 0.5f;
    }

    face->m_verts[0].z = DepthFromOow(oowTop);
    face->m_verts[0].oow = oowTop;
    face->m_verts[0].tu = 0.0f;
    face->m_verts[0].tv = 0.0f;
    face->m_verts[0].color = color;
    face->m_verts[0].specular = 0xFF000000u;

    face->m_verts[1].z = DepthFromOow(oowTop);
    face->m_verts[1].oow = oowTop;
    face->m_verts[1].tu = 1.0f;
    face->m_verts[1].tv = 0.0f;
    face->m_verts[1].color = color;
    face->m_verts[1].specular = 0xFF000000u;

    face->m_verts[2].z = DepthFromOow(oowBottom);
    face->m_verts[2].oow = oowBottom;
    face->m_verts[2].tu = 0.0f;
    face->m_verts[2].tv = 1.0f;
    face->m_verts[2].color = color;
    face->m_verts[2].specular = 0xFF000000u;

    face->m_verts[3].z = DepthFromOow(oowBottom);
    face->m_verts[3].oow = oowBottom;
    face->m_verts[3].tu = 1.0f;
    face->m_verts[3].tv = 1.0f;
    face->m_verts[3].color = color;
    face->m_verts[3].specular = 0xFF000000u;

    g_renderer.AddRP(face, renderFlags);
}

void SubmitScreenSpaceRotatedQuad(const tlvertex3d& anchor,
    CTexture* texture,
    float dirX,
    float dirY,
    float length,
    float width,
    unsigned int color,
    D3DBLEND destBlend,
    float alphaSortKey,
    int renderFlags = 1,
    bool useFaceBlend = false)
{
    if (!texture || length <= 0.0f || width <= 0.0f) {
        return;
    }

    const float dirLenSq = dirX * dirX + dirY * dirY;
    if (!std::isfinite(dirLenSq) || dirLenSq <= 1.0e-6f) {
        SubmitScreenSpaceBillboard(anchor,
            texture,
            0.0f,
            0.0f,
            length,
            width,
            color,
            destBlend,
            alphaSortKey,
            renderFlags,
            useFaceBlend);
        return;
    }

    const float invDirLen = 1.0f / std::sqrt(dirLenSq);
    const float axisX = dirX * invDirLen;
    const float axisY = dirY * invDirLen;
    const float perpX = -axisY;
    const float perpY = axisX;
    const float halfLength = length * 0.5f;
    const float halfWidth = width * 0.5f;

    RPFace* face = g_renderer.BorrowNullRP();
    if (!face) {
        return;
    }

    face->primType = D3DPT_TRIANGLESTRIP;
    face->verts = face->m_verts;
    face->numVerts = 4;
    face->indices = nullptr;
    face->numIndices = 0;
    face->tex = texture;
    face->mtPreset = 0;
    face->cullMode = D3DCULL_NONE;
    face->srcAlphaMode = D3DBLEND_SRCALPHA;
    face->destAlphaMode = destBlend;
    face->alphaSortKey = alphaSortKey;

    const float centerX = anchor.x;
    const float centerY = anchor.y;
    const float alongX = axisX * halfLength;
    const float alongY = axisY * halfLength;
    const float acrossX = perpX * halfWidth;
    const float acrossY = perpY * halfWidth;

    face->m_verts[0] = { centerX - alongX - acrossX, centerY - alongY - acrossY, anchor.z, anchor.oow, color, 0xFF000000u, 0.0f, 0.0f };
    face->m_verts[1] = { centerX + alongX - acrossX, centerY + alongY - acrossY, anchor.z, anchor.oow, color, 0xFF000000u, 1.0f, 0.0f };
    face->m_verts[2] = { centerX - alongX + acrossX, centerY - alongY + acrossY, anchor.z, anchor.oow, color, 0xFF000000u, 0.0f, 1.0f };
    face->m_verts[3] = { centerX + alongX + acrossX, centerY + alongY + acrossY, anchor.z, anchor.oow, color, 0xFF000000u, 1.0f, 1.0f };

    g_renderer.AddRP(face, renderFlags, useFaceBlend);
}

void RenderActorShadow(CWorld& world, const CWorld::BillboardScreenEntry& entry,
    const matrix& viewMatrix, float zoom)
{
    const CPc* actor = entry.actor;
    static unsigned int shadowTraceCount = 0;
    const bool traceShadow = actor && actor == world.m_player && shadowTraceCount < 4u;
    if (traceShadow) {
        ++shadowTraceCount;
    }
    auto logSkippedShadow = [&](const char* reason, int vertex = -1) {
        if (traceShadow) {
            DbgLog("[ActorShadow] skipped gid=%u reason=%s vertex=%d visible=%d body=%d shadow=%u pos=(%.2f,%.2f,%.2f) zoom=%.2f\n",
                actor->m_gid, reason, vertex, actor->m_isVisible, actor->m_isVisibleBody,
                static_cast<unsigned int>(actor->m_shadowOn),
                actor->m_pos.x, actor->m_pos.y, actor->m_pos.z, zoom);
        }
    };
    if (!actor || !actor->m_isVisible || !actor->m_isVisibleBody || actor->m_shadowOn == 0
        || !std::isfinite(zoom) || zoom <= 0.0f) {
        logSkippedShadow("visibility-or-scale");
        return;
    }

    unsigned int visibility = 255u;
    const u32 now = timeGetTime();
    if (actor->IsHideFadeActive(now)) {
        visibility = actor->GetHideFadeAlpha(now);
    }
    if (actor->m_vanishTime != 0) {
        if (now > actor->m_vanishTime) {
            logSkippedShadow("vanished");
            return;
        }
        visibility = (std::min)(visibility, (std::min)(255u, (actor->m_vanishTime - now) >> 1));
    }
    const unsigned int alpha = kActorShadowOpacity * visibility / 255u;
    if (alpha == 0u) {
        logSkippedShadow("transparent");
        return;
    }

    const float shadowZoom = std::isfinite(actor->m_shadowZoom) && actor->m_shadowZoom > 0.0f
        ? actor->m_shadowZoom : 1.0f;
    const float radius = ResolveActorShadowWidth(world, *actor) * 0.5f * shadowZoom * kActorShadowSizeScale
        * zoom * kPlayerBillboardWorldHeightScale / kActorBillboardScaleAnchorY;
    if (!std::isfinite(radius) || radius <= 0.0f) {
        logSkippedShadow("invalid-radius");
        return;
    }

    // Sample the contact point and corners, then submit the same non-indexed
    // quad primitive used by character billboards.
    const vector2d offsets[5] = {
        { 0.0f, 0.0f }, { -1.0f, -1.0f }, { 1.0f, -1.0f },
        { 1.0f, 1.0f }, { -1.0f, 1.0f }
    };
    tlvertex3d vertices[5]{};
    float contactDepth = 1.0f;
    for (int i = 0; i < 5; ++i) {
        vector3d point{ actor->m_pos.x + offsets[i].x * radius, actor->m_pos.y,
            actor->m_pos.z + offsets[i].y * radius };
        if (!SampleActorShadowGround(world, &point, i != 0)) {
            logSkippedShadow("ground-sample", i);
            return;
        }
        if (!ProjectPoint(g_renderer, viewMatrix, point, &vertices[i])) {
            logSkippedShadow("projection", i);
            return;
        }
        if (i == 0) {
            contactDepth = vertices[i].z;
        }
        // Billboards already move actor depth forward to remain visible over
        // floors and props. Put the shadow at least as far forward as that
        // contact depth; the separate pass still draws it beneath the sprite.
        vertices[i].z = (std::max)(0.0f,
            (std::min)(vertices[i].z, entry.baseZ) - kActorBillboardDepthBias);
        vertices[i].color = alpha << 24;
        vertices[i].specular = 0xFF000000u;
        vertices[i].tu = (point.x - actor->m_pos.x) / (2.0f * radius) + 0.5f;
        vertices[i].tv = (point.z - actor->m_pos.z) / (2.0f * radius) + 0.5f;
    }

    CTexture* texture = GetActorShadowTexture(world);
    RPFace* face = texture ? g_renderer.BorrowNullRP() : nullptr;
    if (!face) {
        logSkippedShadow(texture ? "face-allocation" : "texture-upload");
        return;
    }
    face->primType = D3DPT_TRIANGLESTRIP;
    face->verts = face->m_verts;
    face->numVerts = 4;
    face->indices = nullptr;
    face->numIndices = 0;
    face->tex = texture;
    face->mtPreset = 0;
    face->cullMode = D3DCULL_NONE;
    face->srcAlphaMode = D3DBLEND_SRCALPHA;
    face->destAlphaMode = D3DBLEND_INVSRCALPHA;
    face->alphaSortKey = 0.0f;
    face->m_verts[0] = vertices[1];
    face->m_verts[1] = vertices[2];
    face->m_verts[2] = vertices[4];
    face->m_verts[3] = vertices[3];
    g_renderer.AddGroundShadowRP(face);
    if (traceShadow) {
        DbgLog("[ActorShadow] queued gid=%u radius=%.2f alpha=%u groundDepth=%.6f actorDepth=%.6f shadowDepth=%.6f texture='%s'\n",
            actor->m_gid, radius, alpha, contactDepth, entry.baseZ,
            face->m_verts[0].z, texture->m_texName);
    }
}

void SubmitTexturedBillboard(const vector3d& center,
    const matrix& viewMatrix,
    CTexture* texture,
    float width,
    float height,
    unsigned int color,
    D3DBLEND destBlend,
    float alphaSortKey,
    float depthBias,
    int renderFlags = 1)
{
    if (!texture || width <= 0.0f || height <= 0.0f) {
        return;
    }

    vector3d renderUp = NormalizeVec3(ScaleVec3(g_renderer.m_eyeUp, -1.0f));
    vector3d renderRight = NormalizeVec3(g_renderer.m_eyeRight);
    if (std::fabs(renderUp.x) < 0.0001f && std::fabs(renderUp.y) < 0.0001f && std::fabs(renderUp.z) < 0.0001f) {
        renderUp = vector3d{ 0.0f, -1.0f, 0.0f };
    }
    if (std::fabs(renderRight.x) < 0.0001f && std::fabs(renderRight.y) < 0.0001f && std::fabs(renderRight.z) < 0.0001f) {
        renderRight = vector3d{ 1.0f, 0.0f, 0.0f };
    }

    tlvertex3d baseVert{};
    if (!ProjectPoint(g_renderer, viewMatrix, center, &baseVert)) {
        return;
    }

    const float halfWidth = width * 0.5f;
    const float halfHeight = height * 0.5f;
    const vector3d worldVerts[4] = {
        AddVec3(AddVec3(center, ScaleVec3(renderUp, halfHeight)), ScaleVec3(renderRight, -halfWidth)),
        AddVec3(AddVec3(center, ScaleVec3(renderUp, halfHeight)), ScaleVec3(renderRight, halfWidth)),
        AddVec3(AddVec3(center, ScaleVec3(renderUp, -halfHeight)), ScaleVec3(renderRight, -halfWidth)),
        AddVec3(AddVec3(center, ScaleVec3(renderUp, -halfHeight)), ScaleVec3(renderRight, halfWidth)),
    };

    RPFace* face = g_renderer.BorrowNullRP();
    if (!face) {
        return;
    }

    face->primType = D3DPT_TRIANGLESTRIP;
    face->verts = face->m_verts;
    face->numVerts = 4;
    face->indices = nullptr;
    face->numIndices = 0;
    face->tex = texture;
    face->mtPreset = 0;
    face->cullMode = D3DCULL_NONE;
    face->srcAlphaMode = D3DBLEND_SRCALPHA;
    face->destAlphaMode = destBlend;
    face->alphaSortKey = alphaSortKey;

    for (int index = 0; index < 4; ++index) {
        if (!ProjectPoint(g_renderer, viewMatrix, worldVerts[index], &face->m_verts[index])) {
            return;
        }
        if (depthBias > 0.0f) {
            face->m_verts[index].z = (std::max)(0.0f, baseVert.z - depthBias);
        } else {
            face->m_verts[index].oow = baseVert.oow;
        }
        face->m_verts[index].color = color;
        face->m_verts[index].specular = 0xFF000000u;
    }

    face->m_verts[0].tu = 0.0f;
    face->m_verts[0].tv = 0.0f;
    face->m_verts[1].tu = 1.0f;
    face->m_verts[1].tv = 0.0f;
    face->m_verts[2].tu = 0.0f;
    face->m_verts[2].tv = 1.0f;
    face->m_verts[3].tu = 1.0f;
    face->m_verts[3].tv = 1.0f;

    g_renderer.AddRP(face, renderFlags);
}

void SubmitScreenSpaceBillboard(const tlvertex3d& anchor,
    CTexture* texture,
    float centerOffsetX,
    float centerOffsetY,
    float width,
    float height,
    unsigned int color,
    D3DBLEND destBlend,
    float alphaSortKey,
    int renderFlags,
    bool useFaceBlend)
{
    if (!texture || width <= 0.0f || height <= 0.0f) {
        return;
    }

    RPFace* face = g_renderer.BorrowNullRP();
    if (!face) {
        return;
    }

    const float centerX = anchor.x + centerOffsetX;
    const float centerY = anchor.y + centerOffsetY;
    const float halfWidth = width * 0.5f;
    const float halfHeight = height * 0.5f;

    face->primType = D3DPT_TRIANGLESTRIP;
    face->verts = face->m_verts;
    face->numVerts = 4;
    face->indices = nullptr;
    face->numIndices = 0;
    face->tex = texture;
    face->mtPreset = 0;
    face->cullMode = D3DCULL_NONE;
    face->srcAlphaMode = D3DBLEND_SRCALPHA;
    face->destAlphaMode = destBlend;
    face->alphaSortKey = alphaSortKey;

    face->m_verts[0] = { centerX - halfWidth, centerY - halfHeight, anchor.z, anchor.oow, color, 0xFF000000u, 0.0f, 0.0f };
    face->m_verts[1] = { centerX + halfWidth, centerY - halfHeight, anchor.z, anchor.oow, color, 0xFF000000u, 1.0f, 0.0f };
    face->m_verts[2] = { centerX - halfWidth, centerY + halfHeight, anchor.z, anchor.oow, color, 0xFF000000u, 0.0f, 1.0f };
    face->m_verts[3] = { centerX + halfWidth, centerY + halfHeight, anchor.z, anchor.oow, color, 0xFF000000u, 1.0f, 1.0f };

    g_renderer.AddRP(face, renderFlags, useFaceBlend);
}

void RenderPortalGroundDisc(const vector3d& center,
    const matrix& viewMatrix,
    CTexture* texture,
    COLORREF tintColor,
    float radius,
    unsigned int alpha,
    float alphaSortKey,
    float depthBias,
    int renderFlags = 1)
{
    if (!texture || radius <= 0.0f) {
        return;
    }

    const vector3d quad[4] = {
        vector3d{ center.x - radius, center.y, center.z - radius },
        vector3d{ center.x + radius, center.y, center.z - radius },
        vector3d{ center.x - radius, center.y, center.z + radius },
        vector3d{ center.x + radius, center.y, center.z + radius },
    };

    RPFace* face = g_renderer.BorrowNullRP();
    if (!face) {
        return;
    }

    face->primType = D3DPT_TRIANGLESTRIP;
    face->verts = face->m_verts;
    face->numVerts = 4;
    face->indices = nullptr;
    face->numIndices = 0;
    face->tex = texture;
    face->mtPreset = 0;
    face->cullMode = D3DCULL_NONE;
    face->srcAlphaMode = D3DBLEND_SRCALPHA;
    face->destAlphaMode = D3DBLEND_ONE;
    face->alphaSortKey = alphaSortKey;

    for (int index = 0; index < 4; ++index) {
        if (!ProjectPoint(g_renderer, viewMatrix, quad[index], &face->m_verts[index])) {
            return;
        }
        if (depthBias > 0.0f) {
            face->m_verts[index].z = (std::max)(0.0f, face->m_verts[index].z - depthBias);
        }
        face->m_verts[index].color = PackPortalColor(alpha, tintColor);
        face->m_verts[index].specular = 0xFF000000u;
    }

    face->m_verts[0].tu = 0.0f;
    face->m_verts[0].tv = 0.0f;
    face->m_verts[1].tu = 1.0f;
    face->m_verts[1].tv = 0.0f;
    face->m_verts[2].tu = 0.0f;
    face->m_verts[2].tv = 1.0f;
    face->m_verts[3].tu = 1.0f;
    face->m_verts[3].tv = 1.0f;

    g_renderer.AddRP(face, renderFlags);
}

void RenderPortalParticleRibbon(const vector3d& center,
    const matrix& viewMatrix,
    CTexture* texture,
    COLORREF tintColor,
    unsigned int maxAlpha,
    int particleCount,
    float orbitRadius,
    float maxHeight,
    float baseAngleDegrees,
    float sweepDegrees,
    float angularSpeedDegrees,
    float cycleSeconds,
    float timeSeconds,
    float phaseOffset,
    float sizeStart,
    float sizeEnd,
    float alphaSortBase,
    float depthBias,
    bool easeInOut,
    float radialJitter,
    int renderFlags = 1)
{
    if (!texture || particleCount <= 0 || cycleSeconds <= 0.0f) {
        return;
    }

    for (int particleIndex = 0; particleIndex < particleCount; ++particleIndex) {
        const float seed = (static_cast<float>(particleIndex) + 0.5f) / static_cast<float>(particleCount);
        const float life = WrapUnit(timeSeconds / cycleSeconds + seed + phaseOffset * 0.071f);
        float fade = std::sin(life * 3.14159265f);
        if (easeInOut) {
            fade *= fade;
        }
        if (fade <= 0.02f) {
            continue;
        }

        const float angleDegrees = baseAngleDegrees
            + sweepDegrees * life
            + angularSpeedDegrees * timeSeconds
            + static_cast<float>((particleIndex * 37) % 360) * 0.15f;
        const float angleRadians = angleDegrees * (3.14159265f / 180.0f);
        const float radiusPulse = orbitRadius
            * (0.92f + 0.08f * std::sin(timeSeconds * 2.6f + static_cast<float>(particleIndex) * 0.61f))
            + radialJitter * std::sin(timeSeconds * 3.1f + static_cast<float>(particleIndex) * 1.17f);
        const float height = maxHeight * life;
        const vector3d particleCenter = {
            center.x + std::cos(angleRadians) * radiusPulse,
            center.y - height,
            center.z + std::sin(angleRadians) * radiusPulse
        };
        const float size = sizeStart + (sizeEnd - sizeStart) * life;
        const unsigned int alpha = static_cast<unsigned int>((std::min)(255.0f, static_cast<float>(maxAlpha) * fade));
        SubmitTexturedBillboard(particleCenter,
            viewMatrix,
            texture,
            size,
            size,
            PackPortalColor(alpha, tintColor),
            D3DBLEND_ONE,
            alphaSortBase + 0.00001f * static_cast<float>(particleIndex),
            depthBias,
            renderFlags);
    }
}

void RenderPortalRingPulse(const vector3d& center,
    const matrix& viewMatrix,
    COLORREF tintColor,
    float baseRadius,
    float maxExpansion,
    float cycleSeconds,
    float timeSeconds,
    float cycleOffset,
    unsigned int peakAlpha,
    float alphaSortKey,
    float depthBias,
    int renderFlags = 1)
{
    const float life = WrapUnit(timeSeconds / cycleSeconds + cycleOffset);
    float fade = 0.0f;
    if (life < 0.15f) {
        fade = life / 0.15f;
    } else {
        fade = 1.0f - (life - 0.15f) / 0.85f;
    }
    fade = (std::max)(0.0f, fade);
    if (fade <= 0.01f) {
        return;
    }

    vector3d pulseCenter = center;
    pulseCenter.y -= life * 0.08f;
    RenderPortalGroundDisc(pulseCenter,
        viewMatrix,
        GetPortalRingTexture(),
        tintColor,
        baseRadius + maxExpansion * life,
        static_cast<unsigned int>((std::min)(255.0f, static_cast<float>(peakAlpha) * fade)),
        alphaSortKey,
        depthBias,
        renderFlags);
}

void RenderPortalEffectAtPosition(const vector3d& sourcePos,
    const matrix& viewMatrix,
    COLORREF ringColor,
    float radius,
    float bandHeight,
    float timeSeconds,
    float phaseOffset,
    bool snapToGround,
    PortalVisualStyle style)
{
    auto submitQuad = [&](const vector3d (&quad)[4],
                          unsigned int color0,
                          unsigned int color1,
                          D3DBLEND destBlend,
                          float alphaSortKey,
                          float depthBias,
                          int renderFlags) {
        RPFace* face = g_renderer.BorrowNullRP();
        if (!face) {
            return;
        }

        face->primType = D3DPT_TRIANGLESTRIP;
        face->verts = face->m_verts;
        face->numVerts = 4;
        face->indices = nullptr;
        face->numIndices = 0;
        face->tex = nullptr;
        face->mtPreset = 0;
        face->cullMode = D3DCULL_NONE;
        face->srcAlphaMode = D3DBLEND_SRCALPHA;
        face->destAlphaMode = destBlend;
        face->alphaSortKey = alphaSortKey;

        for (int index = 0; index < 4; ++index) {
            if (!ProjectPoint(g_renderer, viewMatrix, quad[index], &face->m_verts[index])) {
                return;
            }
            if (depthBias > 0.0f) {
                face->m_verts[index].z = (std::max)(0.0f, face->m_verts[index].z - depthBias);
            }
            face->m_verts[index].color = index >= 2 ? color1 : color0;
            face->m_verts[index].specular = 0xFF000000u;
            face->m_verts[index].tu = (index == 0 || index == 2) ? 0.0f : 1.0f;
            face->m_verts[index].tv = (index <= 1) ? 0.0f : 1.0f;
        }

        g_renderer.AddRP(face, renderFlags);
    };

    vector3d center = sourcePos;
    if (snapToGround && g_world.m_attr) {
        center.y = g_world.m_attr->GetHeight(center.x, center.z) - kPortalBaseHeightOffset;
    } else {
        center.y -= kPortalBaseHeightOffset;
    }

    tlvertex3d centerVert{};
    if (!ProjectPoint(g_renderer, viewMatrix, center, &centerVert)) {
        return;
    }

    const float pulse = radius * 0.08f * std::sin(timeSeconds * 3.4f + phaseOffset);
    const float outerRadius = radius + pulse;
    const float innerRadius = outerRadius * 0.7f;
    const float rotation = timeSeconds * 2.55f + phaseOffset * 0.35f;
    const unsigned int ringColorBottom = PackPortalColor(208u, ringColor);
    const unsigned int ringColorTop = PackPortalColor(104u, ringColor);

    const float outerHaloRadius = outerRadius * 1.28f;
    const float outerHaloInnerRadius = outerHaloRadius * 0.83f;
    const float portalScale = radius / 5.0f;

    int auraGroupCount = 3;
    int auraParticleCount = kPortalAuraParticleCount;
    int windGroupCount = 4;
    int windParticleCount = kPortalWindParticleCount;
    float ringAlphaScale = 1.0f;
    float glowAlphaScale = 1.0f;
    float portalRadiusScale = 1.0f;
    float windRadiusScale = 1.0f;
    bool renderWarpDisc = false;
    unsigned int pulseAlpha = 220u;
    const int emissiveRenderFlags = 1 | 2;

    switch (style) {
    case PortalVisualStyle::Ready:
        auraParticleCount = 0;
        windGroupCount = 0;
        windParticleCount = 0;
        ringAlphaScale = 0.6f;
        glowAlphaScale = 0.98f;
        portalRadiusScale = 0.92f;
        pulseAlpha = 110u;
        break;
    case PortalVisualStyle::WarpZone:
        auraGroupCount = 0;
        auraParticleCount = 0;
        windGroupCount = 4;
        windParticleCount = 22;
        ringAlphaScale = 1.0f;
        glowAlphaScale = 1.28f;
        portalRadiusScale = 1.08f;
        windRadiusScale = 1.18f;
        renderWarpDisc = true;
        pulseAlpha = 180u;
        break;
    case PortalVisualStyle::Portal:
    default:
        auraParticleCount = 36;
        windParticleCount = 24;
        ringAlphaScale = 1.25f;
        glowAlphaScale = 1.45f;
        pulseAlpha = 255u;
        break;
    }

    if (renderWarpDisc) {
        vector3d discCenter = center;
        discCenter.y -= 0.08f;
        RenderPortalGroundDisc(discCenter,
            viewMatrix,
            GetPortalParticleTexture(false),
            ringColor,
            radius * 3.0f,
            76u,
            centerVert.oow - 0.0002f,
            kPortalGroundDepthBias,
            emissiveRenderFlags);
    }

    SubmitTexturedBillboard(center,
        viewMatrix,
        GetPortalParticleTexture(false),
        outerRadius * 3.4f,
        outerRadius * 2.7f,
        PackPortalColor(static_cast<unsigned int>((std::min)(255.0f, 182.0f * glowAlphaScale)), ringColor),
        D3DBLEND_ONE,
        centerVert.oow - 0.00015f,
        kPortalGroundDepthBias,
        emissiveRenderFlags);

    if (style != PortalVisualStyle::WarpZone) {
        RenderPortalRingPulse(center,
            viewMatrix,
            ringColor,
            outerRadius * 0.55f * portalRadiusScale,
            outerRadius * 0.52f * portalRadiusScale,
            0.78f,
            timeSeconds,
            0.00f + phaseOffset * 0.03f,
            pulseAlpha,
            centerVert.oow - 0.00012f,
            kPortalGroundDepthBias,
            emissiveRenderFlags);
        RenderPortalRingPulse(center,
            viewMatrix,
            ringColor,
            outerRadius * 0.55f * portalRadiusScale,
            outerRadius * 0.52f * portalRadiusScale,
            0.78f,
            timeSeconds,
            0.33f + phaseOffset * 0.03f,
            pulseAlpha,
            centerVert.oow - 0.00010f,
            kPortalGroundDepthBias,
            emissiveRenderFlags);
        RenderPortalRingPulse(center,
            viewMatrix,
            ringColor,
            outerRadius * 0.55f * portalRadiusScale,
            outerRadius * 0.52f * portalRadiusScale,
            0.78f,
            timeSeconds,
            0.66f + phaseOffset * 0.03f,
            pulseAlpha,
            centerVert.oow - 0.00008f,
                kPortalGroundDepthBias,
                emissiveRenderFlags);
    }

    const float auraDistances[3] = { 4.0f, 3.0f, 2.0f };
    const float auraHeights[3] = { 7.8f, 6.0f, 4.6f };
    for (int group = 0; group < auraGroupCount; ++group) {
        RenderPortalParticleRibbon(center,
            viewMatrix,
            GetPortalAuraTexture(),
            ringColor,
            static_cast<unsigned int>((std::min)(255.0f, 176.0f * ringAlphaScale)),
            auraParticleCount,
            auraDistances[group] * portalScale * portalRadiusScale,
            auraHeights[group] * portalScale,
            360.0f * static_cast<float>(group) / 3.0f,
            360.0f,
            30.0f + static_cast<float>(group) * 6.0f,
            2.7f - static_cast<float>(group) * 0.18f,
            timeSeconds,
            phaseOffset + static_cast<float>(group) * 0.19f,
                outerRadius * 0.34f,
                outerRadius * 0.12f,
            centerVert.oow + 0.00012f * static_cast<float>(group),
            0.0f,
            true,
                outerRadius * 0.14f,
            emissiveRenderFlags);
    }

    const float windDistances[4] = { 9.0f, 7.5f, 6.0f, 4.5f };
    const float windHeights[4] = { 1.5f, 3.5f, 5.5f, 7.5f };
    const float windRotStarts[4] = { 0.0f, 90.0f, 180.0f, 270.0f };
    for (int group = 0; group < windGroupCount; ++group) {
        RenderPortalParticleRibbon(center,
            viewMatrix,
            GetPortalParticleTexture(true),
            RGB(210, 240, 255),
            style == PortalVisualStyle::WarpZone ? 144u : 132u,
            windParticleCount,
            windDistances[group] * portalScale * windRadiusScale,
            windHeights[group] * portalScale,
            windRotStarts[group],
            30.0f,
            style == PortalVisualStyle::WarpZone ? (58.0f - static_cast<float>(group) * 3.0f) : (46.0f - static_cast<float>(group) * 3.0f),
            style == PortalVisualStyle::WarpZone ? (1.65f + static_cast<float>(group) * 0.08f) : (2.2f + static_cast<float>(group) * 0.12f),
            timeSeconds,
            phaseOffset + static_cast<float>(group) * 0.13f,
                outerRadius * (style == PortalVisualStyle::WarpZone ? 0.36f : 0.44f),
                outerRadius * (style == PortalVisualStyle::WarpZone ? 0.14f : 0.18f),
            centerVert.oow + 0.00025f + 0.00012f * static_cast<float>(group),
            0.0f,
            false,
                outerRadius * 0.22f,
            emissiveRenderFlags);
    }

    for (int segment = 0; segment < kPortalRingSegments; ++segment) {
        const float angle0 = -rotation * 0.65f + (2.0f * 3.14159265f * static_cast<float>(segment) / static_cast<float>(kPortalRingSegments));
        const float angle1 = -rotation * 0.65f + (2.0f * 3.14159265f * static_cast<float>(segment + 1) / static_cast<float>(kPortalRingSegments));
        const vector3d haloQuad[4] = {
            vector3d{ center.x + std::cos(angle0) * outerHaloInnerRadius, center.y - 0.02f, center.z + std::sin(angle0) * outerHaloInnerRadius },
            vector3d{ center.x + std::cos(angle1) * outerHaloInnerRadius, center.y - 0.02f, center.z + std::sin(angle1) * outerHaloInnerRadius },
            vector3d{ center.x + std::cos(angle0) * outerHaloRadius, center.y - 0.02f, center.z + std::sin(angle0) * outerHaloRadius },
            vector3d{ center.x + std::cos(angle1) * outerHaloRadius, center.y - 0.02f, center.z + std::sin(angle1) * outerHaloRadius },
        };
        submitQuad(haloQuad,
            PackPortalColor(static_cast<unsigned int>(92.0f * ringAlphaScale), ringColor),
            PackPortalColor(static_cast<unsigned int>(16.0f * ringAlphaScale), ringColor),
            D3DBLEND_ONE,
            centerVert.oow - 0.0001f,
            kPortalGroundDepthBias,
            emissiveRenderFlags);
    }

    for (int segment = 0; segment < kPortalRingSegments; ++segment) {
        const float angle0 = rotation + (2.0f * 3.14159265f * static_cast<float>(segment) / static_cast<float>(kPortalRingSegments));
        const float angle1 = rotation + (2.0f * 3.14159265f * static_cast<float>(segment + 1) / static_cast<float>(kPortalRingSegments));
        const vector3d ringQuad[4] = {
            vector3d{ center.x + std::cos(angle0) * innerRadius, center.y, center.z + std::sin(angle0) * innerRadius },
            vector3d{ center.x + std::cos(angle1) * innerRadius, center.y, center.z + std::sin(angle1) * innerRadius },
            vector3d{ center.x + std::cos(angle0) * outerRadius, center.y, center.z + std::sin(angle0) * outerRadius },
            vector3d{ center.x + std::cos(angle1) * outerRadius, center.y, center.z + std::sin(angle1) * outerRadius },
        };
        submitQuad(ringQuad,
            PackPortalColor(static_cast<unsigned int>(208.0f * ringAlphaScale), ringColor),
            PackPortalColor(static_cast<unsigned int>(104.0f * ringAlphaScale), ringColor),
            D3DBLEND_ONE,
            centerVert.oow,
            kPortalGroundDepthBias,
            emissiveRenderFlags);
    }
}

bool DoesWorldPositionCoverAttrCell(const C3dAttr& attr, const vector3d& pos, float radius, int attrX, int attrY);

vector3d ResolveModernTorchPosition(const C3dWorldRes::effectSrcInfo& source,
    const std::vector<C3dActor*>& actors)
{
    vector3d position = source.pos;
    if (source.type != 47 || !g_renderer.ModernFireWater().IsEnabled()) {
        return position;
    }

    // Some maps place torch emitters at the supporting prop's foot. Match
    // that shared origin, then lift the whole effect by the rendered prop's
    // height, including its node transforms, rotation and instance scale.
    float nearestDistanceSquared = 1.0f;
    for (C3dActor* actor : actors) {
        if (!actor || !actor->m_node || std::fabs(actor->m_pos.y - source.pos.y) > 8.0f) {
            continue;
        }
        const float dx = actor->m_pos.x - source.pos.x;
        const float dz = actor->m_pos.z - source.pos.z;
        const float distanceSquared = dx * dx + dz * dz;
        if (distanceSquared > nearestDistanceSquared) {
            continue;
        }
        if (actor->m_isMatrixNeedUpdate) {
            actor->UpdateMatrix();
        }
        vector3d minBounds{ 100000.0f, 100000.0f, 100000.0f };
        vector3d maxBounds{ -100000.0f, -100000.0f, -100000.0f };
        actor->m_node->UpdateBounds(&minBounds, &maxBounds, actor->m_wtm);
        if (!std::isfinite(minBounds.y) || minBounds.y >= actor->m_pos.y - 1.0f) {
            continue;
        }
        position.y = source.pos.y + minBounds.y - actor->m_pos.y;
        nearestDistanceSquared = distanceSquared;
    }
    return position;
}

class CFixedWorldEffect : public CAbleToMakeEffect {
public:
    explicit CFixedWorldEffect(const C3dWorldRes::effectSrcInfo& source)
        : m_source(source)
        , m_spawnTick(timeGetTime())
        , m_effect(nullptr)
        , m_useEmitter(source.type == 44 || source.type == 231 || source.type == 247)
        , m_emitFrames((std::max)(1, static_cast<int>(source.emitSpeed)))
        , m_processCnt(0)
    {
        m_pos = source.pos;
        if (m_useEmitter) {
            m_processCnt = m_emitFrames - (rand() % 24);
        } else {
            m_effect = CreateWorldRagEffect(source);
        }
    }

    ~CFixedWorldEffect() override
    {
        delete m_effect;
    }

    u8 OnProcess() override
    {
        if (m_useEmitter) {
            if (g_world.m_player) {
                const float dx = g_world.m_player->m_pos.x - m_source.pos.x;
                const float dz = g_world.m_player->m_pos.z - m_source.pos.z;
                if (std::sqrt(dx * dx + dz * dz) < 130.0f && m_processCnt >= m_emitFrames) {
                    m_processCnt = 0;
                    if (CRagEffect* effect = LaunchEffect(m_source.type, vector3d{}, 0.0f)) {
                        const vector3d params[2] = {
                            vector3d{ m_source.param[0], m_source.param[1], m_source.param[2] },
                            vector3d{ m_source.param[3], 0.0f, 0.0f }
                        };
                        effect->SendMsg(effect,
                            46,
                            reinterpret_cast<msgparam_t>(params),
                            0,
                            0);
                    }
                }
            }
            ++m_processCnt;
            return 1;
        }

        if (m_effect) {
            return m_effect->OnProcess();
        }
        return 1;
    }

    bool IsPortalLike() const
    {
        return IsPortalLikeEffect(m_source);
    }

    bool CoversAttrCell(const C3dAttr& attr, int attrX, int attrY) const
    {
        return IsPortalLike() && DoesWorldPositionCoverAttrCell(attr, m_source.pos, ResolveFixedEffectRadius(m_source), attrX, attrY);
    }

    bool ResolveCullSphere(vector3d* outCenter, float* outRadius) const
    {
        if (!outCenter || !outRadius) {
            return false;
        }

        if (!m_useEmitter && m_effect && m_effect->ResolveCullSphere(outCenter, outRadius)) {
            return true;
        }

        const float baseRadius = ResolveFixedEffectRadius(m_source);
        const float height = ResolveFixedEffectHeight(m_source);
        *outCenter = m_source.pos;
        *outRadius = std::sqrt(baseRadius * baseRadius + height * height);
        return true;
    }

    void Render(matrix* viewMatrix) override
    {
        if (m_useEmitter) {
            return;
        }

        if (m_effect) {
            m_effect->Render(viewMatrix);
            return;
        }

        if (!viewMatrix) {
            return;
        }

        auto packColor = [](unsigned int alpha, COLORREF color) -> unsigned int {
            return (alpha << 24)
                | (static_cast<unsigned int>(GetRValue(color)) << 16)
                | (static_cast<unsigned int>(GetGValue(color)) << 8)
                | static_cast<unsigned int>(GetBValue(color));
        };

        auto submitQuad = [&](const vector3d (&quad)[4],
                              unsigned int color0,
                              unsigned int color1,
                              D3DBLEND destBlend,
                              float alphaSortKey) {
            RPFace* face = g_renderer.BorrowNullRP();
            if (!face) {
                return;
            }

            face->primType = D3DPT_TRIANGLESTRIP;
            face->verts = face->m_verts;
            face->numVerts = 4;
            face->indices = nullptr;
            face->numIndices = 0;
            face->tex = nullptr;
            face->mtPreset = 0;
            face->cullMode = D3DCULL_NONE;
            face->srcAlphaMode = D3DBLEND_SRCALPHA;
            face->destAlphaMode = destBlend;
            face->alphaSortKey = alphaSortKey;

            for (int index = 0; index < 4; ++index) {
                if (!ProjectPoint(g_renderer, *viewMatrix, quad[index], &face->m_verts[index])) {
                    return;
                }
                face->m_verts[index].color = index >= 2 ? color1 : color0;
                face->m_verts[index].specular = 0xFF000000u;
                face->m_verts[index].tu = (index == 0 || index == 2) ? 0.0f : 1.0f;
                face->m_verts[index].tv = (index <= 1) ? 0.0f : 1.0f;
            }

            g_renderer.AddRP(face, 1);
        };

        vector3d center = m_source.pos;
        const DWORD elapsed = timeGetTime() - m_spawnTick;
        const float timeSeconds = static_cast<float>(elapsed) * 0.001f;
        const bool portalLike = IsPortalLikeEffect(m_source);
        const float baseRadius = ResolveFixedEffectRadius(m_source);
        const COLORREF ringColor = ResolveFixedEffectColor(m_source);
        if (!portalLike) {
            vector3d center = m_source.pos;
            if (g_world.m_attr) {
                center.y = g_world.m_attr->GetHeight(center.x, center.z) + kFixedEffectBaseHeightOffset;
            }

            tlvertex3d centerVert{};
            if (!ProjectPoint(g_renderer, *viewMatrix, center, &centerVert)) {
                return;
            }

            const float bandHeight = ResolveFixedEffectHeight(m_source);
            const float pulse = baseRadius * 0.05f * std::sin(timeSeconds * 2.1f);
            const float outerRadius = baseRadius + pulse;
            const float innerRadius = outerRadius * 0.6f;
            const float rotation = timeSeconds * 0.9f;
            const unsigned int ringColorBottom = packColor(144u, ringColor);
            const unsigned int ringColorTop = packColor(48u, ringColor);

            for (int segment = 0; segment < kPortalRingSegments; ++segment) {
                const float angle0 = rotation + (2.0f * 3.14159265f * static_cast<float>(segment) / static_cast<float>(kPortalRingSegments));
                const float angle1 = rotation + (2.0f * 3.14159265f * static_cast<float>(segment + 1) / static_cast<float>(kPortalRingSegments));
                const vector3d ringQuad[4] = {
                    vector3d{ center.x + std::cos(angle0) * innerRadius, center.y, center.z + std::sin(angle0) * innerRadius },
                    vector3d{ center.x + std::cos(angle1) * innerRadius, center.y, center.z + std::sin(angle1) * innerRadius },
                    vector3d{ center.x + std::cos(angle0) * outerRadius, center.y, center.z + std::sin(angle0) * outerRadius },
                    vector3d{ center.x + std::cos(angle1) * outerRadius, center.y, center.z + std::sin(angle1) * outerRadius },
                };
                submitQuad(ringQuad, ringColorBottom, ringColorTop, D3DBLEND_INVSRCALPHA, centerVert.oow);
            }
            return;
        }

        RenderPortalEffectAtPosition(m_source.pos,
            *viewMatrix,
            ringColor,
            baseRadius,
            ResolveFixedEffectHeight(m_source),
            timeSeconds,
            0.0f,
            true,
            PortalVisualStyle::Portal);
    }

private:
    C3dWorldRes::effectSrcInfo m_source;
    DWORD m_spawnTick;
    CRagEffect* m_effect;
    bool m_useEmitter;
    int m_emitFrames;
    int m_processCnt;
};

vector3d LerpVec3(const vector3d& a, const vector3d& b, float t)
{
    return vector3d{
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
        a.z + (b.z - a.z) * t,
    };
}

class CWorldProjectile : public CGameObject {
public:
    CWorldProjectile(const vector3d& startPos,
        const vector3d& targetPos,
        u32 targetGid,
        WorldProjectileVisual visual,
        float travelFrames,
        float delayFrames,
        u32 sourceGid,
        float soulStrikePathOffset = 0.0f,
        u32 startTick = 0,
        u32 soulStrikeTint = 0x00FFFFFFu)
        : m_startPos(ResolveAnchorPosition(startPos))
        , m_currentPos(ResolveAnchorPosition(startPos))
        , m_lastPos(ResolveAnchorPosition(startPos))
        , m_snapshotTargetPos(ResolveAnchorPosition(targetPos))
        , m_targetPos(ResolveAnchorPosition(targetPos))
        , m_returnTargetPos(ResolveAnchorPosition(startPos))
        , m_targetGid(targetGid)
        , m_sourceGid(sourceGid)
        , m_visual(visual)
        , m_travelFrames((std::max)(1.0f, travelFrames))
        , m_delayFrames((std::max)(0.0f, delayFrames))
        , m_soulStrikePathOffset(soulStrikePathOffset)
        , m_soulStrikeTint(soulStrikeTint)
        , m_startTick(startTick != 0 ? startTick : timeGetTime())
    {
    }

    u8 OnProcess() override
    {
        const u32 now = timeGetTime();
        const float elapsedFrames = static_cast<float>(now - m_startTick) / kWorldProjectileFrameMs;
        if (elapsedFrames < m_delayFrames) {
            return 1;
        }

        if (!m_initializedTravel) {
            const bool requiresLiveSource = m_visual == WorldProjectileVisual::SoulStrike
                || m_visual == WorldProjectileVisual::MagicTomahawk;
            if (m_sourceGid != 0 && (requiresLiveSource || m_visual == WorldProjectileVisual::Arrow
                    || m_visual == WorldProjectileVisual::Shuriken)) {
                const bool foundSource = ResolveLiveActorPosition(m_sourceGid, &m_startPos);
                if (!foundSource && requiresLiveSource) return 0;
            }
            vector3d resolvedTarget{};
            if (ResolveLiveActorPosition(m_targetGid, &resolvedTarget)) {
                m_targetPos = resolvedTarget;
            }
            m_currentPos = m_startPos;
            m_lastPos = m_startPos;
            m_initializedTravel = true;
        }

        const float travelElapsed = elapsedFrames - m_delayFrames;
        if (m_visual == WorldProjectileVisual::SoulStrike
            || (m_visual == WorldProjectileVisual::MagicTomahawk && m_travelProgress < 1.0f)) {
            ResolveLiveActorPosition(m_targetGid, &m_targetPos);
        }
        if (IsReturningWeapon()) {
            m_travelProgress = (std::min)(2.0f, (std::max)(0.0f, travelElapsed / m_travelFrames));
            m_lastPos = m_currentPos;
            if (m_travelProgress >= 1.0f) {
                if (m_sourceGid != 0 && !ResolveLiveActorPosition(m_sourceGid, &m_returnTargetPos)) return 0;
                const float returnProgress = m_travelProgress - 1.0f;
                // Start the curve around the original throw line, then steer it toward the moving caster.
                const vector3d catchPos = m_visual == WorldProjectileVisual::MagicTomahawk
                    ? LerpVec3(m_startPos, m_returnTargetPos, returnProgress) : m_returnTargetPos;
                m_currentPos = ResolveReturningWeaponPosition(m_targetPos, catchPos, returnProgress);
            } else {
                m_currentPos = ResolveReturningWeaponPosition(m_startPos, m_targetPos, m_travelProgress);
            }
            return m_travelProgress < 2.0f ? 1 : 0;
        }
        const float progress = (std::min)(1.0f, (std::max)(0.0f, travelElapsed / m_travelFrames));
        m_travelProgress = progress;
        m_lastPos = m_currentPos;
        m_currentPos = ResolveTravelPosition(progress);
        return progress < 1.0f ? 1 : 0;
    }

    void Render(matrix* viewMatrix) override
    {
        if (!viewMatrix || !m_initializedTravel) {
            return;
        }
        if ((IsReturningWeapon() || m_visual == WorldProjectileVisual::SoulStrike)
            && !g_session.m_isEffectOn) return;

        const bool spriteProjectile = m_visual == WorldProjectileVisual::Spear
            || m_visual == WorldProjectileVisual::SoulStrike;
        CTexture* texture = spriteProjectile ? nullptr : ResolveTexture();
        if (!spriteProjectile && !texture) {
            if (!m_loggedTextureFailure) {
                DbgLog("[Projectile] render skipped visual=%d reason=no-texture start=(%.2f,%.2f,%.2f) target=(%.2f,%.2f,%.2f)\n",
                    static_cast<int>(m_visual),
                    m_startPos.x,
                    m_startPos.y,
                    m_startPos.z,
                    m_targetPos.x,
                    m_targetPos.y,
                    m_targetPos.z);
                m_loggedTextureFailure = true;
            }
            return;
        }

        tlvertex3d anchor{};
        if (!ProjectPoint(g_renderer, *viewMatrix, m_currentPos, &anchor)) {
            if (!m_loggedProjectionFailure) {
                DbgLog("[Projectile] render skipped visual=%d reason=project-fail pos=(%.2f,%.2f,%.2f) target=(%.2f,%.2f,%.2f)\n",
                    static_cast<int>(m_visual),
                    m_currentPos.x,
                    m_currentPos.y,
                    m_currentPos.z,
                    m_targetPos.x,
                    m_targetPos.y,
                    m_targetPos.z);
                m_loggedProjectionFailure = true;
            }
            return;
        }

        if (m_visual == WorldProjectileVisual::SoulStrike) {
            // Keep the wisps the same apparent size along the rising arc.
            tlvertex3d launchAnchor{};
            const float referenceOow = ProjectPoint(g_renderer, *viewMatrix, m_startPos, &launchAnchor)
                ? launchAnchor.oow : anchor.oow;
            const float pixelScale = referenceOow * g_renderer.m_hpc;
            const u32 coreColor = m_soulStrikeTint == 0x00FFFFFFu ? 0x00FFFFFFu : 0x00E8D8FFu;
            const float fadeIn = (std::min)(1.0f, m_travelProgress / 0.12f);
            // Use the same cloudy, bright-cored souls as Soul Exhale and Drain Life.
            // Sample a bounded part of the flight so later hits retain a flowing tail.
            constexpr int kTrailCount = 18;
            for (int index = kTrailCount - 1; index > 0; --index) {
                const float tail = static_cast<float>(index) / (kTrailCount - 1);
                const float progress = m_travelProgress - tail * 0.28f;
                if (progress <= 0.0f) continue;
                tlvertex3d trail{};
                if (ProjectPoint(g_renderer, *viewMatrix, ResolveTravelPosition(progress), &trail)) {
                    const float fade = 1.0f - tail;
                    RenderSoulWisp(trail, ResolveSoulStrikeRadius(progress) * pixelScale * (1.0f - tail * 0.45f),
                        fadeIn * fade * fade * 0.7f, tail, progress * 90.0f + index * 37.0f,
                        m_soulStrikeTint, coreColor);
                }
            }
            if (!RenderSoulWisp(anchor, ResolveSoulStrikeRadius(m_travelProgress) * pixelScale,
                    fadeIn, 0.0f, m_travelProgress * 90.0f, m_soulStrikeTint, coreColor)
                && !m_loggedTextureFailure) {
                DbgLog("[Projectile] render skipped visual=soul-strike reason=no-wisp-texture\n");
                m_loggedTextureFailure = true;
            }
            return;
        }

        if (m_visual == WorldProjectileVisual::Shuriken) {
            const float pixelRatio = anchor.oow * g_renderer.m_hpc / 7.0f;
            if (!std::isfinite(pixelRatio) || pixelRatio <= 0.0f) return;
            constexpr float kShurikenSize = 24.0f;
            const float size = kShurikenSize * pixelRatio;
            const float angle = m_travelProgress * 2.0f * kPi;
            const float alpha = (std::min)(1.0f, m_travelProgress * 5.0f)
                * (std::min)(1.0f, (1.0f - m_travelProgress) * 5.0f);
            SubmitScreenSpaceRotatedQuad(anchor, texture, std::cos(angle), std::sin(angle), size, size,
                (static_cast<u32>(alpha * 255.0f) << 24) | 0x00FFFFFFu, D3DBLEND_INVSRCALPHA, anchor.oow);
            return;
        }

        vector3d dirTarget = m_targetPos;
        const float frameDeltaSq = SquareDistance2d(m_currentPos, m_lastPos);
        if (frameDeltaSq > 1.0e-4f) {
            dirTarget = vector3d{
                m_currentPos.x + (m_currentPos.x - m_lastPos.x),
                m_currentPos.y + (m_currentPos.y - m_lastPos.y),
                m_currentPos.z + (m_currentPos.z - m_lastPos.z),
            };
        }

        tlvertex3d dirAnchor{};
        float dirX = 1.0f;
        float dirY = 0.0f;
        if (ProjectPoint(g_renderer, *viewMatrix, dirTarget, &dirAnchor)) {
            dirX = dirAnchor.x - anchor.x;
            dirY = dirAnchor.y - anchor.y;
        }

        if (m_visual == WorldProjectileVisual::Spear) {
            const float alpha = (std::min)(1.0f, m_travelProgress * 5.0f)
                * (std::min)(1.0f, (1.0f - m_travelProgress) * 5.0f);
            if (!RenderSpearProjectile(anchor, dirX, dirY, alpha) && !m_loggedTextureFailure) {
                DbgLog("[Projectile] render skipped visual=spear reason=no-sprite-frame\n");
                m_loggedTextureFailure = true;
            }
            return;
        }

        if (IsReturningWeapon()) {
            const float pixelRatio = anchor.oow * g_renderer.m_hpc / 7.0f;
            if (!std::isfinite(pixelRatio) || pixelRatio <= 0.0f) return;
            const float alpha = (std::min)(1.0f, m_travelProgress * 5.0f)
                * (std::min)(1.0f, (2.0f - m_travelProgress) * 5.0f);
            // Use the outbound heading to keep the spin continuous as the weapon turns back.
            tlvertex3d throwStart{}, throwEnd{};
            float heading = 0.0f;
            if (ProjectPoint(g_renderer, *viewMatrix, m_startPos, &throwStart)
                && ProjectPoint(g_renderer, *viewMatrix, m_targetPos, &throwEnd)) {
                heading = std::atan2(throwEnd.y - throwStart.y, throwEnd.x - throwStart.x);
            }
            const bool isTomahawk = m_visual == WorldProjectileVisual::MagicTomahawk;
            const float turnsPerLeg = isTomahawk ? 0.25f : 1.0f;
            const float angle = heading + m_travelProgress * turnsPerLeg * 2.0f * kPi;
            const float axisX = std::cos(angle);
            const float axisY = std::sin(angle);
            const float size = 64.0f * pixelRatio;
            const float height = isTomahawk
                ? size * texture->m_updateHeight / (std::max)(1u, texture->m_updateWidth) : size;
            tlvertex3d weaponAnchor = anchor;
            weaponAnchor.z = (std::max)(0.0f, weaponAnchor.z - 0.0002f);
            if (isTomahawk) {
                RenderTomahawkAura(weaponAnchor, size, height, axisX, axisY, alpha);
            }
            SubmitScreenSpaceRotatedQuad(weaponAnchor, texture, axisX, axisY,
                size, height, (static_cast<u32>(alpha * 255.0f) << 24) | 0x00FFFFFFu,
                D3DBLEND_INVSRCALPHA, anchor.oow, 1);
            return;
        }

        const float screenSpeed = std::sqrt((std::max)(0.0f, dirX * dirX + dirY * dirY));
        const float baseLength = m_visual == WorldProjectileVisual::Arrow ? 24.0f : 18.0f;
        const float baseWidth = m_visual == WorldProjectileVisual::Arrow ? 7.0f : 13.0f;
        const float length = baseLength + (std::min)(12.0f, screenSpeed * 0.2f);
        const unsigned int mainColor = m_visual == WorldProjectileVisual::Arrow ? 0xF0FFFFFFu : 0xE8FFFFFFu;
        const unsigned int trailColor = m_visual == WorldProjectileVisual::Arrow ? 0x70D8C8A0u : 0x70FFFFFFu;

        if (screenSpeed > 2.0f) {
            tlvertex3d trailAnchor = anchor;
            trailAnchor.x -= dirX * 0.2f;
            trailAnchor.y -= dirY * 0.2f;
            SubmitScreenSpaceRotatedQuad(trailAnchor,
                texture,
                dirX,
                dirY,
                length * 1.45f,
                baseWidth * 0.9f,
                trailColor,
                D3DBLEND_ONE,
                anchor.oow - 0.0001f,
                1 | 4 | 8);
        }

        SubmitScreenSpaceRotatedQuad(anchor,
            texture,
            dirX,
            dirY,
            length,
            baseWidth,
            mainColor,
            D3DBLEND_INVSRCALPHA,
            anchor.oow,
            1 | 4 | 8);

        if (!m_loggedFirstRender) {
            DbgLog("[Projectile] render visual=%d pos=(%.2f,%.2f,%.2f) target=(%.2f,%.2f,%.2f) screen=(%.1f,%.1f) speed=%.2f\n",
                static_cast<int>(m_visual),
                m_currentPos.x,
                m_currentPos.y,
                m_currentPos.z,
                m_targetPos.x,
                m_targetPos.y,
                m_targetPos.z,
                anchor.x,
                anchor.y,
                screenSpeed);
            m_loggedFirstRender = true;
        }
    }

    bool ResolveCullSphere(vector3d* outCenter, float* outRadius) const
    {
        if (!outCenter || !outRadius) {
            return false;
        }

        const vector3d start = m_initializedTravel && m_visual != WorldProjectileVisual::SoulStrike
            ? m_currentPos : m_startPos;
        const vector3d end = IsReturningWeapon() && m_travelProgress >= 1.0f
            ? m_returnTargetPos : (m_initializedTravel ? m_targetPos : m_snapshotTargetPos);
        *outCenter = vector3d{
            (start.x + end.x) * 0.5f,
            (start.y + end.y) * 0.5f,
            (start.z + end.z) * 0.5f,
        };
        const float dx = end.x - start.x;
        const float dy = end.y - start.y;
        const float dz = end.z - start.z;
        const float halfDistance = std::sqrt(dx * dx + dy * dy + dz * dz) * 0.5f;
        *outRadius = halfDistance + (m_visual == WorldProjectileVisual::Arrow ? 12.0f : 16.0f);
        if (m_visual == WorldProjectileVisual::SoulStrike) {
            // Include the raised and sideways arc, backward sweep, and growing sprite.
            const float halfArcHeight = ResolveSoulStrikeArcHeight() * 0.5f;
            outCenter->y -= halfArcHeight;
            const float lateralExtent = ResolveSoulStrikeArcHeight() * std::fabs(m_soulStrikePathOffset) * 0.75f;
            *outRadius = halfDistance + halfArcHeight + lateralExtent
                + ResolveSoulStrikeRetreatDistance() + 64.0f;
        }
        return true;
    }

private:
    static constexpr float kPi = 3.14159265f;
    static constexpr const char* kTomahawkTexturePath = "data\\texture\\effect\\axe.bmp";

    bool IsReturningWeapon() const
    {
        return m_visual == WorldProjectileVisual::Shield || m_visual == WorldProjectileVisual::MagicTomahawk;
    }

    vector3d ResolveReturningWeaponPosition(const vector3d& from, const vector3d& to, float progress) const
    {
        if (m_visual != WorldProjectileVisual::MagicTomahawk) {
            return LerpVec3(from, to, progress);
        }

        // Reversing the throw line at the target sweeps the return arc around its opposite side.
        const float angle = progress * kPi;
        const float side = std::sin(angle);
        vector3d position = LerpVec3(from, to, (1.0f - std::cos(angle)) * 0.5f);
        position.x += (to.z - from.z) * side * 0.5f;
        position.z -= (to.x - from.x) * side * 0.5f;
        position.y -= std::sqrt(SquareDistance2d(from, to)) * 0.12f * side * side;
        return position;
    }

    void RenderTomahawkAura(const tlvertex3d& anchor, float size, float height,
        float axisX, float axisY, float alpha) const
    {
        const u32 glowColor = (static_cast<u32>(alpha * 230.0f) << 24) | 0x247DFFu;
        SubmitScreenSpaceRotatedQuad(anchor, GetPortalParticleTexture(false), axisX, axisY,
            size * 2.2f, size * 1.9f, glowColor, D3DBLEND_ONE, anchor.oow, 1, true);

        const float phase = m_travelProgress * 3.0f * kPi;
        const float orbitX = std::cos(phase) * size * 0.38f;
        const float orbitY = std::sin(phase) * size * 0.38f;
        for (float side : {-1.0f, 1.0f}) {
            tlvertex3d wispAnchor = anchor;
            wispAnchor.x += side * orbitX;
            wispAnchor.y += side * orbitY;
            RenderSoulWisp(wispAnchor, size * 0.58f, alpha, 0.6f,
                phase * (180.0f / kPi) + side * 30.0f, 0x70B8FFu, 0xB8E8FFu, true, anchor.oow);
        }

        CTexture* silhouette = g_texMgr.GetMaskedSilhouetteTexture(kTomahawkTexturePath);
        if (silhouette == &CTexMgr::s_dummy_texture) return;

        // Use the silhouette for the glow behind the original axe sprite.
        constexpr int kHaloSamples = 8;
        const float haloRadius = (std::max)(1.5f, size * 0.15f);
        const u32 haloColor = (static_cast<u32>(alpha * 112.0f) << 24) | 0x147CFFu;
        for (int sample = 0; sample < kHaloSamples; ++sample) {
            const float haloAngle = sample * (2.0f * kPi / kHaloSamples);
            tlvertex3d haloAnchor = anchor;
            haloAnchor.x += std::cos(haloAngle) * haloRadius;
            haloAnchor.y += std::sin(haloAngle) * haloRadius;
            SubmitScreenSpaceRotatedQuad(haloAnchor, silhouette, axisX, axisY, size, height,
                haloColor, D3DBLEND_ONE, anchor.oow, 1, true);
        }
    }

    static float ResolveSoulStrikeRadius(float progress)
    {
        // Larger strike spirits, with only a little growth toward impact.
        return 7.2f * (1.0f + std::clamp(progress, 0.0f, 1.0f) * 0.25f);
    }

    float ResolveSoulStrikeRetreatDistance() const
    {
        return 8.0f + std::fabs(m_soulStrikePathOffset) * 4.0f;
    }

    float ResolveSoulStrikeArcHeight() const
    {
        const float distance = std::sqrt(SquareDistance2d(m_startPos, m_targetPos));
        // Keep a clear rise at close range and account for terrain height so
        // the ball leaves upwards and arrives descending on either slope.
        const float height = (std::max)(24.0f, (std::min)(60.0f, distance * 0.45f))
            + std::fabs(m_targetPos.y - m_startPos.y) * 0.25f;
        return height * (1.0f + std::fabs(m_soulStrikePathOffset) * 0.3f);
    }

    vector3d ResolveTravelPosition(float progress) const
    {
        vector3d position = LerpVec3(m_startPos, m_targetPos, progress);
        if (m_visual == WorldProjectileVisual::SoulStrike) {
            // Negative world Y is up. Each parabola meets both actor anchors,
            // while its sideways bend separates it from the rest of the volley.
            const float arc = 4.0f * ResolveSoulStrikeArcHeight() * progress * (1.0f - progress);
            position.y -= arc;
            const float distance = std::sqrt(SquareDistance2d(m_startPos, m_targetPos));
            const float forwardX = distance > 0.0001f ? (m_targetPos.x - m_startPos.x) / distance : 0.0f;
            const float forwardZ = distance > 0.0001f ? (m_targetPos.z - m_startPos.z) / distance : 1.0f;
            // A control point behind the caster makes the ball sweep back a
            // short, bounded distance before accelerating toward the target.
            const float retreat = ResolveSoulStrikeRetreatDistance();
            const float controlDistance = retreat + std::sqrt(retreat * (retreat + distance));
            const float backward = 2.0f * controlDistance * progress * (1.0f - progress);
            position.x = m_startPos.x + (m_targetPos.x - m_startPos.x) * progress * progress - forwardX * backward;
            position.z = m_startPos.z + (m_targetPos.z - m_startPos.z) * progress * progress - forwardZ * backward;
            const float lateral = arc * m_soulStrikePathOffset * 0.75f;
            position.x -= forwardZ * lateral;
            position.z += forwardX * lateral;
        }
        return position;
    }

    static vector3d ResolveAnchorPosition(const vector3d& pos)
    {
        vector3d adjusted = pos;
        adjusted.y -= 10.0f;
        return adjusted;
    }

    static float SquareDistance2d(const vector3d& a, const vector3d& b)
    {
        const float dx = a.x - b.x;
        const float dz = a.z - b.z;
        return dx * dx + dz * dz;
    }

    bool ResolveLiveActorPosition(u32 actorGid, vector3d* outTargetPos) const
    {
        if (!outTargetPos || actorGid == 0) {
            return false;
        }

        if (g_world.m_player && g_world.m_player->m_gid == actorGid) {
            *outTargetPos = ResolveAnchorPosition(g_world.m_player->m_pos);
            return true;
        }

        for (CGameActor* actor : g_world.m_actorList) {
            if (actor && actor->m_gid == actorGid) {
                *outTargetPos = ResolveAnchorPosition(actor->m_pos);
                return true;
            }
        }

        return false;
    }

    CTexture* ResolveTexture() const
    {
        if (m_visual == WorldProjectileVisual::Shuriken) {
            // The GRF path uses CP949 for the UI directory and the item name.
            CTexture* texture = g_texMgr.GetMaskedTexture("data\\texture\\"
                "\xC0\xAF\xC0\xFA\xC0\xCE\xC5\xCD\xC6\xE4\xC0\xCC\xBD\xBA"
                "\\item\\\xBC\xF6\xB8\xAE\xB0\xCB.bmp");
            return texture == &CTexMgr::s_dummy_texture ? nullptr : texture;
        }
        if (IsReturningWeapon()) {
            CTexture* texture = m_visual == WorldProjectileVisual::MagicTomahawk
                ? g_texMgr.GetMaskedTexture(kTomahawkTexturePath)
                : g_texMgr.GetMaskedTexture("data\\texture\\effect\\shield_boomerang.bmp");
            return texture == &CTexMgr::s_dummy_texture ? nullptr : texture;
        }
        return m_visual == WorldProjectileVisual::Arrow
            ? GetArrowProjectileTexture()
            : GetStoneProjectileTexture();
    }

    vector3d m_startPos{};
    vector3d m_currentPos{};
    vector3d m_lastPos{};
    vector3d m_snapshotTargetPos{};
    vector3d m_targetPos{};
    vector3d m_returnTargetPos{};
    u32 m_targetGid = 0;
    u32 m_sourceGid = 0;
    WorldProjectileVisual m_visual = WorldProjectileVisual::Arrow;
    float m_travelFrames = 8.0f;
    float m_delayFrames = 0.0f;
    float m_travelProgress = 0.0f;
    float m_soulStrikePathOffset = 0.0f;
    u32 m_soulStrikeTint = 0x00FFFFFFu;
    u32 m_startTick = 0;
    bool m_initializedTravel = false;
    bool m_loggedFirstRender = false;
    bool m_loggedTextureFailure = false;
    bool m_loggedProjectionFailure = false;
};

// Shield Chain has its own flight state; Shield Boomerang's round trip stays independent.
class CShieldChainEffect : public CGameObject {
public:
    CShieldChainEffect(const vector3d& sourcePos, const vector3d& targetPos,
        u32 sourceGid, u32 targetGid, bool awaitingFirstHit)
        : m_sourceGid(sourceGid)
        , m_firstTargetGid(targetGid)
        , m_throwStart(AnchorPosition(sourcePos))
        , m_throwTarget(AnchorPosition(targetPos))
        , m_currentPos(m_throwStart)
        , m_legStart(m_throwStart)
        , m_legTarget(m_throwTarget)
        , m_startTick(timeGetTime())
        , m_lastHitTick(m_startTick)
        , m_awaitingFirstHit(awaitingFirstHit)
    {
    }

    bool IsFromCaster(u32 sourceGid) const { return m_sourceGid == sourceGid; }
    void Cancel() { m_cancelled = true; }

    bool QueueBounce(const vector3d& targetPos, u32 targetGid)
    {
        const u32 now = timeGetTime();
        if (m_cancelled || m_returning || now - m_lastHitTick > kEndDelayMs) {
            return false;
        }
        m_lastHitTick = now;
        // Skill 860 already launched the first leg. Its first 946 damage packet
        // confirms that target rather than adding another trip to the same actor.
        const bool firstTarget = targetGid != 0 && targetGid == m_firstTargetGid;
        if (!m_awaitingFirstHit || !firstTarget) {
            m_bounces.push_back({AnchorPosition(targetPos), targetGid, now - m_startTick});
        }
        m_awaitingFirstHit = false;
        return true;
    }

    u8 OnProcess() override
    {
        vector3d sourcePos{};
        if (m_cancelled || !ResolveActorPosition(m_sourceGid, &sourcePos)) {
            return 0;
        }

        const u32 now = timeGetTime();
        m_elapsedMs = now - m_startTick;
        if (!m_initialized) {
            ResolveActorPosition(m_firstTargetGid, &m_legTarget);
            m_throwTarget = m_legTarget;
            m_initialized = true;
        }

        for (;;) {
            const float progress = (std::min)(1.0f,
                static_cast<float>(m_elapsedMs - m_legStartMs) / m_legDurationMs);
            m_currentPos = LerpVec3(m_legStart, m_returning ? sourcePos : m_legTarget, progress);
            m_alpha = (std::min)(1.0f, static_cast<float>(m_elapsedMs) / (kThrowDurationMs * 0.2f));
            if (m_returning) {
                m_alpha *= (std::min)(1.0f, (1.0f - progress) * 5.0f);
            }
            if (progress < 1.0f) {
                return 1;
            }
            if (m_returning) {
                return 0;
            }

            const u32 legEndMs = m_legStartMs + m_legDurationMs;
            if (!m_bounces.empty()) {
                const Bounce bounce = m_bounces.front();
                m_bounces.pop_front();
                m_legStart = m_legTarget;
                m_legTarget = bounce.targetPos;
                ResolveActorPosition(bounce.targetGid, &m_legTarget);
                m_legStartMs = (std::max)(legEndMs, bounce.notifiedMs);
                m_legDurationMs = kBounceDurationMs;
                continue;
            }

            // The server sends each bounce 200 ms apart, with no end packet.
            // A short quiet period identifies the last hit without cutting off
            // queued legs when several notifications arrive in one frame.
            if (now - m_lastHitTick < kEndDelayMs) {
                return 1;
            }
            m_returning = true;
            m_legStart = m_legTarget;
            m_legStartMs = (std::max)(legEndMs, m_lastHitTick - m_startTick + kEndDelayMs);
            m_legDurationMs = kThrowDurationMs;
        }
    }

    void Render(matrix* viewMatrix) override
    {
        if (!viewMatrix || !m_initialized || m_cancelled || !g_session.m_isEffectOn) {
            return;
        }
        CTexture* texture = g_texMgr.GetMaskedTexture("data\\texture\\effect\\shield_boomerang.bmp");
        if (!texture || texture == &CTexMgr::s_dummy_texture) {
            return;
        }
        tlvertex3d anchor{};
        if (!ProjectPoint(g_renderer, *viewMatrix, m_currentPos, &anchor)) {
            return;
        }
        const float pixelRatio = anchor.oow * g_renderer.m_hpc / 7.0f;
        if (!std::isfinite(pixelRatio) || pixelRatio <= 0.0f) {
            return;
        }
        tlvertex3d throwStart{}, throwEnd{};
        float heading = 0.0f;
        if (ProjectPoint(g_renderer, *viewMatrix, m_throwStart, &throwStart)
            && ProjectPoint(g_renderer, *viewMatrix, m_throwTarget, &throwEnd)) {
            heading = std::atan2(throwEnd.y - throwStart.y, throwEnd.x - throwStart.x);
        }
        // Time and the original throw direction keep rotation continuous at bounces.
        const float angle = heading + static_cast<float>(m_elapsedMs) / kThrowDurationMs * 2.0f * 3.14159265f;
        const float size = 64.0f * pixelRatio;
        anchor.z = (std::max)(0.0f, anchor.z - 0.0002f);
        SubmitScreenSpaceRotatedQuad(anchor, texture, std::cos(angle), std::sin(angle),
            size, size, (static_cast<unsigned int>(m_alpha * 255.0f) << 24) | 0x00FFFFFFu,
            D3DBLEND_INVSRCALPHA, anchor.oow, 1);
    }

    void OnActorDeleted(const CGameActor* actor) override
    {
        if (actor && actor->m_gid == m_sourceGid) {
            Cancel();
        }
    }

    bool ResolveCullSphere(vector3d* outCenter, float* outRadius) const
    {
        if (!outCenter || !outRadius) {
            return false;
        }
        *outCenter = m_currentPos;
        *outRadius = 32.0f;
        return true;
    }

private:
    static constexpr u32 kThrowDurationMs = 280;
    static constexpr u32 kBounceDurationMs = 200;
    static constexpr u32 kEndDelayMs = 300;

    struct Bounce {
        vector3d targetPos;
        u32 targetGid;
        u32 notifiedMs;
    };

    static vector3d AnchorPosition(const vector3d& pos)
    {
        return vector3d{pos.x, pos.y - 10.0f, pos.z};
    }

    static bool ResolveActorPosition(u32 gid, vector3d* outPos)
    {
        if (gid == 0) {
            return false;
        }
        if (g_world.m_player && g_world.m_player->m_gid == gid) {
            *outPos = AnchorPosition(g_world.m_player->m_pos);
            return true;
        }
        for (const CGameActor* actor : g_world.m_actorList) {
            if (actor && actor->m_gid == gid) {
                *outPos = AnchorPosition(actor->m_pos);
                return true;
            }
        }
        return false;
    }

    u32 m_sourceGid;
    u32 m_firstTargetGid;
    vector3d m_throwStart;
    vector3d m_throwTarget;
    vector3d m_currentPos;
    vector3d m_legStart;
    vector3d m_legTarget;
    std::deque<Bounce> m_bounces;
    u32 m_startTick;
    u32 m_lastHitTick;
    u32 m_elapsedMs = 0;
    u32 m_legStartMs = 0;
    u32 m_legDurationMs = kThrowDurationMs;
    float m_alpha = 0.0f;
    bool m_awaitingFirstHit;
    bool m_initialized = false;
    bool m_returning = false;
    bool m_cancelled = false;
};

class CShieldSlamEffect : public CGameObject {
public:
    CShieldSlamEffect(CGameActor* targetActor, const vector3d& targetPos, u32 impactDelayMs)
        : m_targetActor(targetActor)
        , m_targetPos(targetPos)
        , m_currentPos(targetPos)
        , m_startTick(timeGetTime())
        , m_delayMs(impactDelayMs > kFallDurationMs ? impactDelayMs - kFallDurationMs : 0)
    {
    }

    u8 OnProcess() override
    {
        if (m_targetActor) {
            m_targetPos = m_targetActor->m_pos;
        }
        const u32 elapsedMs = timeGetTime() - m_startTick;
        if (elapsedMs < m_delayMs) {
            return 1;
        }
        m_elapsedMs = elapsedMs - m_delayMs;
        if (m_elapsedMs >= kFallDurationMs + kFadeDurationMs) {
            return 0;
        }
        m_started = true;
        const float progress = (std::min)(1.0f, static_cast<float>(m_elapsedMs) / kFallDurationMs);
        m_currentPos = m_targetPos;
        m_currentPos.y -= 10.0f + kDropHeight * (1.0f - progress * progress);
        m_alpha = (std::min)(1.0f, static_cast<float>(m_elapsedMs) / 40.0f);
        if (m_elapsedMs > kFallDurationMs) {
            m_alpha *= 1.0f - static_cast<float>(m_elapsedMs - kFallDurationMs) / kFadeDurationMs;
        }
        return 1;
    }

    void Render(matrix* viewMatrix) override
    {
        if (!viewMatrix || !m_started || !g_session.m_isEffectOn) {
            return;
        }
        CTexture* texture = g_texMgr.GetMaskedTexture("data\\texture\\effect\\shield_boomerang.bmp");
        if (!texture || texture == &CTexMgr::s_dummy_texture) {
            return;
        }
        tlvertex3d anchor{};
        if (!ProjectPoint(g_renderer, *viewMatrix, m_currentPos, &anchor)) {
            return;
        }
        const float pixelRatio = anchor.oow * g_renderer.m_hpc / 7.0f;
        if (!std::isfinite(pixelRatio) || pixelRatio <= 0.0f) {
            return;
        }
        const float angle = static_cast<float>(m_elapsedMs) / kSpinPeriodMs * 2.0f * 3.14159265f;
        const float size = 96.0f * pixelRatio;
        anchor.z = (std::max)(0.0f, anchor.z - 0.0002f);
        SubmitScreenSpaceRotatedQuad(anchor, texture, std::cos(angle), std::sin(angle),
            size, size, (static_cast<unsigned int>(m_alpha * 255.0f) << 24) | 0x00FFFFFFu,
            D3DBLEND_INVSRCALPHA, anchor.oow, 1);
    }

    void OnActorDeleted(const CGameActor* actor) override
    {
        if (actor && actor == m_targetActor) {
            m_targetPos = actor->m_pos;
            m_targetActor = nullptr;
        }
    }

    bool ResolveCullSphere(vector3d* outCenter, float* outRadius) const
    {
        if (!outCenter || !outRadius) {
            return false;
        }
        *outCenter = m_currentPos;
        *outRadius = 32.0f;
        return true;
    }

private:
    static constexpr u32 kFallDurationMs = 560;
    static constexpr u32 kSpinPeriodMs = 280;
    static constexpr u32 kFadeDurationMs = 100;
    static constexpr float kDropHeight = 48.0f;

    CGameActor* m_targetActor;
    vector3d m_targetPos;
    vector3d m_currentPos;
    u32 m_startTick;
    u32 m_delayMs;
    u32 m_elapsedMs = 0;
    float m_alpha = 0.0f;
    bool m_started = false;
};

class CRapidSmitingShieldEffect : public CGameObject {
public:
    static constexpr u32 kAppearDurationMs = 60;
    static constexpr u32 kTraverseDurationMs = 440;
    static constexpr u32 kImpactTimeMs = kAppearDurationMs + kTraverseDurationMs / 2;

    CRapidSmitingShieldEffect(CGameActor* targetActor, const vector3d& targetPos,
        u32 startTick, u32 delayMs, int hitIndex, int hitCount)
        : m_targetActor(targetActor)
        , m_targetPos(AnchorPosition(targetPos))
        , m_startTick(startTick)
        , m_delayMs(delayMs)
        , m_hitIndex(hitIndex)
        , m_hitCount(hitCount)
    {
    }

    u8 OnProcess() override
    {
        if (!m_impacted && m_targetActor) {
            m_targetPos = AnchorPosition(m_targetActor->m_pos);
        }
        const u32 elapsedMs = timeGetTime() - m_startTick;
        if (elapsedMs < m_delayMs) {
            return 1;
        }
        m_started = true;
        m_elapsedMs = elapsedMs - m_delayMs;
        if (m_elapsedMs >= kAppearDurationMs + kTraverseDurationMs) {
            return 0;
        }
        m_impacted = m_elapsedMs >= kImpactTimeMs;
        return 1;
    }

    void Render(matrix* viewMatrix) override
    {
        if (!viewMatrix || !m_started || !g_session.m_isEffectOn) {
            return;
        }
        CTexture* shield = g_texMgr.GetMaskedTexture("data\\texture\\effect\\shield_boomerang.bmp");
        if (!shield || shield == &CTexMgr::s_dummy_texture) {
            return;
        }
        const u32 tint = (m_hitIndex & 1) ? 0x00FFD68Au : 0x008ACFFFu;
        // Every shield shares the same clock, passes through the target at the
        // midpoint, and keeps moving out the opposite side with its afterimages.
        for (int trail = 3; trail > 0; --trail) {
            const u32 lagMs = static_cast<u32>(trail) * 22u;
            if (m_elapsedMs <= lagMs) {
                continue;
            }
            const u32 trailMs = m_elapsedMs - lagMs;
            DrawShield(*viewMatrix, shield, trailMs, 72.0f * (1.0f - trail * 0.08f),
                ShieldAlpha(trailMs) * 0.32f / trail, tint, D3DBLEND_ONE);
        }
        if (m_impacted && m_hitIndex == 0 && m_elapsedMs < kImpactTimeMs + kImpactDurationMs) {
            const float progress = static_cast<float>(m_elapsedMs - kImpactTimeMs) / kImpactDurationMs;
            RenderImpact(*viewMatrix, progress, 0x00FFD68Au);
        }
        DrawShield(*viewMatrix, shield, m_elapsedMs, 72.0f,
            ShieldAlpha(m_elapsedMs), 0x00FFFFFFu, D3DBLEND_INVSRCALPHA);
    }

    void OnActorDeleted(const CGameActor* actor) override
    {
        if (!actor) {
            return;
        }
        if (actor == m_targetActor) {
            if (!m_impacted) m_targetPos = AnchorPosition(actor->m_pos);
            m_targetActor = nullptr;
        }
    }

    bool ResolveCullSphere(vector3d* outCenter, float* outRadius) const
    {
        if (!outCenter || !outRadius) {
            return false;
        }
        *outCenter = m_targetPos;
        *outRadius = 64.0f;
        return true;
    }

private:
    static constexpr u32 kImpactDurationMs = 160;
    static constexpr float kPi = 3.14159265f;

    static vector3d AnchorPosition(const vector3d& pos)
    {
        return vector3d{pos.x, pos.y - 10.0f, pos.z};
    }

    static float ShieldAlpha(u32 elapsedMs)
    {
        const float fadeIn = (std::min)(1.0f, static_cast<float>(elapsedMs) / kAppearDurationMs);
        const float remainingMs = static_cast<float>(kAppearDurationMs + kTraverseDurationMs) - elapsedMs;
        return fadeIn * (std::max)(0.0f, (std::min)(1.0f, remainingMs / 80.0f));
    }

    static u32 Color(float alpha, u32 tint)
    {
        const float clamped = (std::max)(0.0f, (std::min)(1.0f, alpha));
        return (static_cast<u32>(clamped * 255.0f) << 24) | tint;
    }

    void DrawShield(const matrix& viewMatrix, CTexture* texture, u32 elapsedMs,
        float size, float alpha, u32 tint, D3DBLEND blend) const
    {
        tlvertex3d anchor{};
        if (!ProjectPoint(g_renderer, viewMatrix, m_targetPos, &anchor)) {
            return;
        }
        const float ratio = anchor.oow * g_renderer.m_hpc / 7.0f;
        if (!std::isfinite(ratio) || ratio <= 0.0f) {
            return;
        }
        const float progress = (std::max)(0.0f, (std::min)(1.0f,
            (static_cast<float>(elapsedMs) - kAppearDurationMs) / kTraverseDurationMs));
        const float direction = m_hitIndex * 2.0f * kPi / m_hitCount - kPi * 0.5f;
        const float distance = 160.0f * (1.0f - 2.0f * progress) * ratio;
        // Use the camera-facing plane so all approach directions remain visible
        // and cross the actor's center at any camera rotation or zoom.
        anchor.x += std::cos(direction) * distance;
        anchor.y += std::sin(direction) * distance;
        const float angle = static_cast<float>(elapsedMs) / 160.0f * 2.0f * kPi + m_hitIndex * 0.8f;
        anchor.z = (std::max)(0.0f, anchor.z - 0.0002f);
        SubmitScreenSpaceRotatedQuad(anchor, texture, std::cos(angle), std::sin(angle),
            size * ratio, size * ratio, Color(alpha, tint), blend, anchor.oow, 1);
    }

    void RenderImpact(const matrix& viewMatrix, float progress, u32 tint) const
    {
        tlvertex3d anchor{};
        if (!ProjectPoint(g_renderer, viewMatrix, m_targetPos, &anchor)) {
            return;
        }
        const float ratio = anchor.oow * g_renderer.m_hpc / 7.0f;
        if (!std::isfinite(ratio) || ratio <= 0.0f) {
            return;
        }
        anchor.z = (std::max)(0.0f, anchor.z - 0.0003f);
        const float strength = 1.0f + (std::min)(9, m_hitCount) * 0.06f;
        const float fade = (1.0f - progress) * (1.0f - progress);
        const float ringSize = (32.0f + progress * 120.0f) * ratio * strength;
        SubmitScreenSpaceRotatedQuad(anchor, GetPortalRingTexture(), 1.0f, 0.0f,
            ringSize, ringSize, Color(fade * 0.85f, tint), D3DBLEND_ONE, anchor.oow, 1);
        CTexture* glow = GetPortalParticleTexture(false);
        const float flashSize = (64.0f + progress * 40.0f) * ratio * strength;
        SubmitScreenSpaceRotatedQuad(anchor, glow, 1.0f, 0.0f,
            flashSize, flashSize, Color(fade * 0.8f, 0x00FFF4DAu), D3DBLEND_ONE, anchor.oow, 1);
        const int sparks = m_hitCount >= 5 ? 8 : 6;
        for (int spark = 0; spark < sparks; ++spark) {
            const float angle = spark * 2.0f * kPi / sparks + m_hitIndex * 0.6f;
            const float dirX = std::cos(angle);
            const float dirY = std::sin(angle);
            tlvertex3d sparkAnchor = anchor;
            const float radius = (12.0f + progress * 52.0f) * ratio * strength;
            sparkAnchor.x += dirX * radius;
            sparkAnchor.y += dirY * radius;
            SubmitScreenSpaceRotatedQuad(sparkAnchor, glow, dirX, dirY,
                (30.0f - progress * 18.0f) * ratio * strength, 4.0f * ratio,
                Color(fade * 0.9f, tint), D3DBLEND_ONE, anchor.oow, 1);
        }
    }

    CGameActor* m_targetActor;
    vector3d m_targetPos;
    u32 m_startTick;
    u32 m_delayMs;
    int m_hitIndex;
    int m_hitCount;
    u32 m_elapsedMs = 0;
    bool m_started = false;
    bool m_impacted = false;
};

class CLevelUpEffect : public CGameObject {
public:
    CLevelUpEffect(CGameActor* actor, u32 effectId)
        : m_actor(actor)
        , m_origin(actor ? actor->m_pos : vector3d{})
        , m_spawnTick(timeGetTime())
        , m_effectId(effectId)
    {
    }

    u8 OnProcess() override
    {
        return (timeGetTime() - m_spawnTick) < ResolveLifeMs() ? 1 : 0;
    }

    void Render(matrix* viewMatrix) override
    {
        if (!viewMatrix) {
            return;
        }

        const DWORD elapsed = timeGetTime() - m_spawnTick;
        const float timeSeconds = static_cast<float>(elapsed) * 0.001f;
        if (timeSeconds <= 0.0f) {
            return;
        }

        const float totalLife = static_cast<float>(ResolveLifeMs()) * 0.001f;
        const float normalized = (std::min)(1.0f, timeSeconds / totalLife);
        const float fadeOut = normalized < 0.72f ? 1.0f : (1.0f - (normalized - 0.72f) / 0.28f);
        if (fadeOut <= 0.0f) {
            return;
        }

        tlvertex3d anchor{};
        if (!ResolveProjectedAnchor(*viewMatrix, &anchor)) {
            return;
        }

        switch (m_effectId) {
        case 338:
            RenderSuperAngel(anchor, normalized, fadeOut, false);
            break;
        case 582:
            RenderSuperAngel(anchor, normalized, fadeOut, true);
            break;
        case 371:
        default:
            RenderAngel(anchor, normalized, fadeOut);
            break;
        }
    }

    void OnActorDeleted(const CGameActor* actor) override
    {
        if (!actor || m_actor != actor) {
            return;
        }

        m_origin = m_actor->m_pos;
        m_actor = nullptr;
    }

private:
    DWORD ResolveLifeMs() const
    {
        switch (m_effectId) {
        case 338:
        case 582:
            return 1800u;
        case 371:
        default:
            return 1700u;
        }
    }

    bool ResolveProjectedAnchor(const matrix& viewMatrix, tlvertex3d* outAnchor) const
    {
        if (!outAnchor) {
            return false;
        }

        const vector3d base = m_actor ? m_actor->m_pos : m_origin;
        if (!ProjectPoint(g_renderer, viewMatrix, base, outAnchor)) {
            return false;
        }

        // Ref CRagEffect::ProcessEZ2STR uses the actor's projected position with a default y offset of -80.
        outAnchor->y -= 80.0f;
        return true;
    }

    float ResolveFadeAlpha(float fadeOut, float maxAlpha) const
    {
        return static_cast<float>(static_cast<unsigned int>(maxAlpha * fadeOut));
    }

    void RenderAngel(const tlvertex3d& anchor, float normalized, float fadeOut) const
    {
        const COLORREF glowColor = RGB(255, 236, 168);
        const COLORREF wingColor = RGB(255, 250, 236);
        const unsigned int alpha = static_cast<unsigned int>(ResolveFadeAlpha(fadeOut, 210.0f));
        const int renderFlags = 1 | 4 | 8;
        const float risePx = normalized * 10.0f;

        CTexture* wingTexture = GetAngelWingTexture();
        if (!wingTexture) {
            wingTexture = GetPortalAuraTexture();
        }

        if (wingTexture) {
            for (int side = -1; side <= 1; side += 2) {
                SubmitScreenSpaceBillboard(anchor,
                    wingTexture,
                    static_cast<float>(side) * (54.0f + normalized * 8.0f),
                    risePx - 6.0f,
                    wingTexture == GetPortalAuraTexture() ? 150.0f : 118.0f,
                    wingTexture == GetPortalAuraTexture() ? 206.0f : 166.0f,
                    PackPortalColor(static_cast<unsigned int>(alpha * 0.95f), wingColor),
                    D3DBLEND_ONE,
                    0.0f,
                    renderFlags);
            }
        }

        SubmitScreenSpaceBillboard(anchor,
            GetPortalParticleTexture(false),
            0.0f,
            risePx - 2.0f,
            118.0f + normalized * 22.0f,
            228.0f + normalized * 34.0f,
            PackPortalColor(static_cast<unsigned int>(alpha * 0.8f), wingColor),
            D3DBLEND_ONE,
            0.0f,
            renderFlags);

        SubmitScreenSpaceBillboard(anchor,
            GetPortalRingTexture(),
            0.0f,
            risePx + 38.0f,
            136.0f + normalized * 20.0f,
            34.0f + normalized * 6.0f,
            PackPortalColor(static_cast<unsigned int>(alpha * 0.7f), glowColor),
            D3DBLEND_ONE,
            0.0f,
            renderFlags);

        for (int sparkIndex = 0; sparkIndex < 8; ++sparkIndex) {
            const float seed = (static_cast<float>(sparkIndex) + 0.5f) / 8.0f;
            const float angle = seed * 6.2831853f;
            SubmitScreenSpaceBillboard(anchor,
                GetPortalParticleTexture((sparkIndex & 1) != 0),
                std::cos(angle) * (16.0f + normalized * 30.0f),
                risePx - (18.0f + normalized * 44.0f + seed * 12.0f),
                18.0f,
                34.0f,
                PackPortalColor(static_cast<unsigned int>(alpha * (0.3f + 0.5f * (1.0f - seed))), glowColor),
                D3DBLEND_ONE,
                0.0f,
                renderFlags);
        }
    }

    void RenderEntry(const tlvertex3d& anchor, float normalized, float fadeOut) const
    {
        const COLORREF glowColor = RGB(255, 214, 144);
        const unsigned int alpha = static_cast<unsigned int>(ResolveFadeAlpha(fadeOut, 185.0f));
        const int renderFlags = 1 | 4 | 8;
        const float risePx = normalized * 10.0f;

        if (CTexture* burstTexture = GetJobLevelTexture()) {
            SubmitScreenSpaceBillboard(anchor,
                burstTexture,
                0.0f,
                risePx,
                112.0f + normalized * 40.0f,
                112.0f + normalized * 40.0f,
                PackPortalColor(static_cast<unsigned int>(alpha * 0.95f), RGB(255, 248, 220)),
                D3DBLEND_ONE,
                0.0f,
                renderFlags);
        }

        for (int index = 0; index < 10; ++index) {
            const float seed = (static_cast<float>(index) + 0.5f) / 10.0f;
            const float angle = seed * 6.2831853f + normalized * 5.0f;
            SubmitScreenSpaceBillboard(anchor,
                GetPortalParticleTexture((index & 1) != 0),
                std::cos(angle) * (18.0f + normalized * 38.0f),
                risePx - (14.0f + normalized * 26.0f),
                22.0f,
                30.0f,
                PackPortalColor(static_cast<unsigned int>(alpha * (0.4f + 0.5f * (1.0f - seed))), glowColor),
                D3DBLEND_ONE,
                0.0f,
                renderFlags);
        }
    }

    void RenderSuperAngel(const tlvertex3d& anchor, float normalized, float fadeOut, bool taekwonVariant) const
    {
        const COLORREF glowColor = taekwonVariant ? RGB(255, 206, 116) : RGB(255, 236, 180);
        const COLORREF accentColor = taekwonVariant ? RGB(255, 164, 92) : RGB(196, 236, 255);
        const unsigned int alpha = static_cast<unsigned int>(ResolveFadeAlpha(fadeOut, taekwonVariant ? 220.0f : 210.0f));
        const int renderFlags = 1 | 4 | 8;
        const float risePx = normalized * 12.0f;

        CTexture* wingTexture = GetAngelWingTexture();
        if (!wingTexture) {
            wingTexture = GetPortalAuraTexture();
        }

        if (wingTexture) {
            for (int wingIndex = 0; wingIndex < 4; ++wingIndex) {
                const float side = (wingIndex < 2) ? -1.0f : 1.0f;
                const float row = (wingIndex % 2 == 0) ? 0.0f : 1.0f;
                SubmitScreenSpaceBillboard(anchor,
                    wingTexture,
                    side * (46.0f + row * 24.0f + normalized * 8.0f),
                    risePx - (8.0f + row * 32.0f),
                    wingTexture == GetPortalAuraTexture() ? (122.0f + row * 20.0f) : (94.0f + row * 14.0f),
                    wingTexture == GetPortalAuraTexture() ? (168.0f + row * 30.0f) : (136.0f + row * 24.0f),
                    PackPortalColor(static_cast<unsigned int>(alpha * 0.85f), taekwonVariant ? accentColor : glowColor),
                    D3DBLEND_ONE,
                    0.0f,
                    renderFlags);
            }
        }

        SubmitScreenSpaceBillboard(anchor,
            GetPortalParticleTexture(false),
            0.0f,
            risePx - 10.0f,
            112.0f + normalized * 20.0f,
            192.0f + normalized * 24.0f,
            PackPortalColor(static_cast<unsigned int>(alpha * 0.78f), glowColor),
            D3DBLEND_ONE,
            0.0f,
            renderFlags);

        SubmitScreenSpaceBillboard(anchor,
            GetPortalRingTexture(),
            0.0f,
            risePx + 44.0f,
            150.0f + normalized * 18.0f,
            36.0f,
            PackPortalColor(static_cast<unsigned int>(alpha * 0.72f), taekwonVariant ? accentColor : glowColor),
            D3DBLEND_ONE,
            0.0f,
            renderFlags);

        for (int orbIndex = 0; orbIndex < 12; ++orbIndex) {
            const float seed = (static_cast<float>(orbIndex) + 0.5f) / 12.0f;
            const float angle = seed * 6.2831853f;
            SubmitScreenSpaceBillboard(anchor,
                GetPortalParticleTexture((orbIndex & 1) != 0),
                std::cos(angle) * (18.0f + seed * 26.0f + normalized * 24.0f),
                risePx - (18.0f + normalized * 40.0f + seed * 14.0f),
                18.0f,
                26.0f,
                PackPortalColor(static_cast<unsigned int>(alpha * (0.4f + 0.45f * (1.0f - seed))), (orbIndex % 2) == 0 ? glowColor : accentColor),
                D3DBLEND_ONE,
                0.0f,
                renderFlags);
        }
    }

    CGameActor* m_actor;
    vector3d m_origin;
    DWORD m_spawnTick;
    u32 m_effectId;
};

vector3d NormalizeVec3(const vector3d& value);
vector3d ScaleVec3(const vector3d& value, float scale);
vector3d AddVec3(const vector3d& a, const vector3d& b);
bool ProjectPoint(const CRenderer& renderer, const matrix& viewMatrix, const vector3d& point, tlvertex3d* outVertex);

float MaxBackgroundActorScale(const C3dActor& actor)
{
    return (std::max)(
        std::fabs(actor.m_scale.x),
        (std::max)(std::fabs(actor.m_scale.y), std::fabs(actor.m_scale.z)));
}

bool IsWorldSphereVisible(const vector3d& worldPos, float worldRadius, const matrix& viewMatrix)
{
    const float radius = (std::max)(1.0f, worldRadius);
    const float clipX = worldPos.x * viewMatrix.m[0][0]
        + worldPos.y * viewMatrix.m[1][0]
        + worldPos.z * viewMatrix.m[2][0]
        + viewMatrix.m[3][0];
    const float clipY = worldPos.x * viewMatrix.m[0][1]
        + worldPos.y * viewMatrix.m[1][1]
        + worldPos.z * viewMatrix.m[2][1]
        + viewMatrix.m[3][1];
    const float clipZ = worldPos.x * viewMatrix.m[0][2]
        + worldPos.y * viewMatrix.m[1][2]
        + worldPos.z * viewMatrix.m[2][2]
        + viewMatrix.m[3][2];

    if (!std::isfinite(clipZ) || clipZ < (kBackgroundObjectCullNearZ - radius) || clipZ > (kBackgroundObjectCullFarZ + radius)) {
        return false;
    }

    const float projectedX = g_renderer.m_xoffset + clipX * g_renderer.m_hpc / clipZ;
    const float projectedY = g_renderer.m_yoffset + clipY * g_renderer.m_vpc / clipZ;
    const float projectedRadius = (std::max)(
        kBackgroundObjectCullPadding,
        radius * ((std::max)(std::fabs(g_renderer.m_hpc), std::fabs(g_renderer.m_vpc)) / clipZ));

    return projectedX >= -projectedRadius
        && projectedX <= static_cast<float>(g_renderer.m_width) + projectedRadius
        && projectedY >= -projectedRadius
        && projectedY <= static_cast<float>(g_renderer.m_height) + projectedRadius;
}

bool IsBackgroundActorVisible(const C3dActor& actor,
    const matrix& viewMatrix,
    float* outProjectedRadius = nullptr,
    float* outClipZ = nullptr)
{
    const float worldRadius = (std::max)(1.0f, actor.m_boundRadius * (std::max)(1.0f, MaxBackgroundActorScale(actor)));
    const float clipX = actor.m_pos.x * viewMatrix.m[0][0]
        + actor.m_pos.y * viewMatrix.m[1][0]
        + actor.m_pos.z * viewMatrix.m[2][0]
        + viewMatrix.m[3][0];
    const float clipY = actor.m_pos.x * viewMatrix.m[0][1]
        + actor.m_pos.y * viewMatrix.m[1][1]
        + actor.m_pos.z * viewMatrix.m[2][1]
        + viewMatrix.m[3][1];
    const float clipZ = actor.m_pos.x * viewMatrix.m[0][2]
        + actor.m_pos.y * viewMatrix.m[1][2]
        + actor.m_pos.z * viewMatrix.m[2][2]
        + viewMatrix.m[3][2];

    if (outClipZ) {
        *outClipZ = clipZ;
    }
    if (!std::isfinite(clipZ) || clipZ < (kBackgroundObjectCullNearZ - worldRadius) || clipZ > (kBackgroundObjectCullFarZ + worldRadius)) {
        return false;
    }

    const float projectedX = g_renderer.m_xoffset + clipX * g_renderer.m_hpc / clipZ;
    const float projectedY = g_renderer.m_yoffset + clipY * g_renderer.m_vpc / clipZ;
    const float projectedRadius = (std::max)(
        kBackgroundObjectCullPadding,
        worldRadius * ((std::max)(std::fabs(g_renderer.m_hpc), std::fabs(g_renderer.m_vpc)) / clipZ));

    if (outProjectedRadius) {
        *outProjectedRadius = projectedRadius;
    }

    return projectedX >= -projectedRadius
        && projectedX <= static_cast<float>(g_renderer.m_width) + projectedRadius
        && projectedY >= -projectedRadius
        && projectedY <= static_cast<float>(g_renderer.m_height) + projectedRadius;
}

bool ShouldRenderBackgroundActor(const C3dActor& actor, const matrix& viewMatrix)
{
    float projectedRadius = 0.0f;
    float clipZ = 0.0f;
    if (!IsBackgroundActorVisible(actor, viewMatrix, &projectedRadius, &clipZ)) {
        return false;
    }

    auto shouldCullByScreenSize = [](const C3dActor& candidate, float candidateProjectedRadius, float candidateClipZ) {
        if (candidate.m_animType != 0 || candidateClipZ <= 0.0f) {
            return false;
        }

        float nearZ = 0.0f;
        float farZ = 0.0f;
        float minProjectedRadiusNear = 0.0f;
        float minProjectedRadiusFar = 0.0f;
        if (candidate.m_boundRadius <= 24.0f) {
            nearZ = kBackgroundTinyPropCullNearZ;
            farZ = kBackgroundTinyPropCullFarZ;
            minProjectedRadiusNear = kBackgroundTinyPropMinProjectedRadiusNear;
            minProjectedRadiusFar = kBackgroundTinyPropMinProjectedRadiusFar;
        } else if (candidate.m_boundRadius <= 48.0f) {
            nearZ = kBackgroundSmallPropCullNearZ;
            farZ = kBackgroundSmallPropCullFarZ;
            minProjectedRadiusNear = kBackgroundSmallPropMinProjectedRadiusNear;
            minProjectedRadiusFar = kBackgroundSmallPropMinProjectedRadiusFar;
        } else if (candidate.m_boundRadius <= 72.0f) {
            nearZ = kBackgroundMediumPropCullNearZ;
            farZ = kBackgroundMediumPropCullFarZ;
            minProjectedRadiusNear = kBackgroundMediumPropMinProjectedRadiusNear;
            minProjectedRadiusFar = kBackgroundMediumPropMinProjectedRadiusFar;
        } else {
            return false;
        }

        if (candidateClipZ < nearZ) {
            return false;
        }

        const float t = (std::min)(1.0f,
            (std::max)(0.0f, (candidateClipZ - nearZ) / (farZ - nearZ)));
        const float minProjectedRadius = minProjectedRadiusNear
            + (minProjectedRadiusFar - minProjectedRadiusNear) * t;
        return candidateProjectedRadius < minProjectedRadius;
    };

    if (shouldCullByScreenSize(actor, projectedRadius, clipZ)) {
        return false;
    }

    return true;
}

bool ResolveGameObjectCullSphere(const CGameObject& object, vector3d* outCenter, float* outRadius)
{
    if (!outCenter || !outRadius) {
        return false;
    }

    if (const CFixedWorldEffect* effect = dynamic_cast<const CFixedWorldEffect*>(&object)) {
        return effect->ResolveCullSphere(outCenter, outRadius);
    }

    if (const CRagEffect* effect = dynamic_cast<const CRagEffect*>(&object)) {
        return effect->ResolveCullSphere(outCenter, outRadius);
    }

    if (const CWorldProjectile* projectile = dynamic_cast<const CWorldProjectile*>(&object)) {
        return projectile->ResolveCullSphere(outCenter, outRadius);
    }

    if (const CShieldChainEffect* chain = dynamic_cast<const CShieldChainEffect*>(&object)) {
        return chain->ResolveCullSphere(outCenter, outRadius);
    }

    if (const CShieldSlamEffect* slam = dynamic_cast<const CShieldSlamEffect*>(&object)) {
        return slam->ResolveCullSphere(outCenter, outRadius);
    }

    if (const CRapidSmitingShieldEffect* smiting = dynamic_cast<const CRapidSmitingShieldEffect*>(&object)) {
        return smiting->ResolveCullSphere(outCenter, outRadius);
    }

    return false;
}

bool ShouldRenderGameObject(const CGameObject& object, const matrix& viewMatrix)
{
    vector3d center{};
    float radius = 0.0f;
    if (!ResolveGameObjectCullSphere(object, &center, &radius)) {
        return true;
    }
    return IsWorldSphereVisible(center, radius, viewMatrix);
}

u32 ResolveBackgroundActorUpdateInterval(const C3dActor& actor,
    const vector3d* focusPos,
    const matrix* viewMatrix)
{
    if (viewMatrix && ShouldRenderBackgroundActor(actor, *viewMatrix)) {
        return 1;
    }

    if (!focusPos) {
        return kBackgroundAnimVeryFarInterval;
    }

    const float dx = actor.m_pos.x - focusPos->x;
    const float dz = actor.m_pos.z - focusPos->z;
    const float distanceSq = dx * dx + dz * dz;
    if (distanceSq <= kBackgroundAnimNearDistance * kBackgroundAnimNearDistance) {
        return kBackgroundAnimNearInterval;
    }
    if (distanceSq <= kBackgroundAnimMidDistance * kBackgroundAnimMidDistance) {
        return kBackgroundAnimMidInterval;
    }
    if (distanceSq <= kBackgroundAnimFarDistance * kBackgroundAnimFarDistance) {
        return kBackgroundAnimFarInterval;
    }
    return kBackgroundAnimVeryFarInterval;
}

void RenderEnergyCoatAura(const CWorld::BillboardScreenEntry& entry, u32 actorAlpha, u32 now)
{
    const CPc* actor = entry.actor;
    if (!g_session.m_isEffectOn || !actor || !actor->m_isVisibleBody
        || !actor->IsEnergyCoatStatusActive(now) || actorAlpha == 0) return;

    const u32 elapsedMs = now - actor->m_energyCoatStatusStartTick;
    const float fadeIn = (std::min)(1.0f, static_cast<float>(elapsedMs) / 300.0f);
    const float phase = static_cast<float>(elapsedMs % 3600u) / 3600.0f * 6.2831853f;
    const float visibility = static_cast<float>(actorAlpha) / 255.0f * fadeIn;
    const float bodyHeight = (std::max)(1.0f, entry.baseY - entry.top);
    const float halfWidth = (std::max)(bodyHeight * 0.34f, (entry.right - entry.left) * 0.58f);
    // Reuse Soul Exhale's wisps as upward trails. The lower half stays open.
    constexpr int kStreamsPerSide = 4;
    constexpr int kTailCount = 5;
    for (int side = 0; side < 2; ++side) {
        const float sign = side == 0 ? -1.0f : 1.0f;
        for (int stream = 0; stream < kStreamsPerSide; ++stream) {
            const u32 cycleMs = 1500u + static_cast<u32>(stream) * 170u;
            const u32 offsetMs = static_cast<u32>(stream) * 470u + static_cast<u32>(side) * 310u;
            const float head = static_cast<float>((elapsedMs + offsetMs) % cycleMs) / cycleMs;
            for (int index = kTailCount - 1; index >= 0; --index) {
                const float tail = static_cast<float>(index) / (kTailCount - 1);
                const float progress = std::fmod(head - tail * 0.12f + 1.0f, 1.0f);
                if (progress <= 0.0f || progress >= 1.0f) continue;
                const float crown = (std::max)(0.0f, (progress - 0.55f) / 0.45f);
                const float curve = std::sqrt((std::max)(0.0f, 1.0f - crown * crown));
                const float sway = std::sin(progress * 9.0f + stream * 1.7f + side * 0.8f);
                const float envelope = (std::min)(1.0f,
                    (std::min)(progress / 0.12f, (1.0f - progress) / 0.14f));
                const float radius = bodyHeight * (0.060f + stream * 0.008f) * (1.0f - tail * 0.35f);
                const float opacity = visibility * envelope * (1.0f - tail * 0.35f)
                    * (0.95f + 0.05f * std::sin(phase + stream));
                tlvertex3d anchor{};
                anchor.x = entry.baseX + sign * (halfWidth * curve * (0.9f + stream * 0.07f)
                    + sway * bodyHeight * 0.025f);
                anchor.y = entry.baseY - bodyHeight * (0.20f + progress * 0.96f);
                anchor.z = (std::max)(0.0f, entry.baseZ - kActorBillboardDepthBias);
                anchor.oow = entry.baseOow;
                RenderSoulWisp(anchor, radius, opacity, tail, sign * (12.0f + sway * 16.0f),
                    0x90D8FFu, 0xD8F4FFu, true, entry.depthKey);
            }
        }
    }
}

bool SubmitActorBillboard(const CWorld::BillboardScreenEntry& entry, CTexture* texture, u32 color,
    float offsetX = 0.0f, float offsetY = 0.0f, D3DBLEND destBlend = D3DBLEND_INVSRCALPHA,
    bool useFaceBlend = false)
{
    RPFace* face = g_renderer.BorrowNullRP();
    if (!face) {
        return false;
    }

    face->primType = D3DPT_TRIANGLESTRIP;
    face->verts = face->m_verts;
    face->numVerts = 4;
    face->indices = nullptr;
    face->numIndices = 0;
    face->tex = texture;
    face->mtPreset = 0;
    face->cullMode = D3DCULL_NONE;
    face->srcAlphaMode = D3DBLEND_SRCALPHA;
    face->destAlphaMode = destBlend;
    face->alphaSortKey = entry.depthKey;

    tlvertex3d* verts = face->m_verts;
    for (int index = 0; index < 4; ++index) {
        verts[index].x = entry.renderX[index] + offsetX;
        verts[index].y = entry.renderY[index] + offsetY;
        verts[index].z = (std::max)(0.0f, entry.renderZ[index] - kActorBillboardDepthBias);
        verts[index].oow = entry.renderOow[index];
        verts[index].color = color;
        verts[index].specular = 0xFF000000u;
        verts[index].tu = entry.renderU[index];
        verts[index].tv = entry.renderV[index];
    }

    g_renderer.AddRP(face, 1, useFaceBlend);
    return true;
}

bool RenderCachedBillboard(const CWorld::BillboardScreenEntry& entry)
{
    CPc* actor = entry.actor;
    if (!actor || !actor->m_isVisible || !actor->m_billboardTexture) {
        return false;
    }

    u32 alpha = 255u;
    const u32 now = timeGetTime();
    if (actor->IsHideFadeActive(now)) {
        alpha = (std::min)(alpha, actor->GetHideFadeAlpha(now));
    }

    if (actor->m_vanishTime != 0) {
        if (now > actor->m_vanishTime) {
            return false;
        }

        const int fadeAlpha = static_cast<int>((actor->m_vanishTime - now) >> 1);
        const u32 clampedAlpha = static_cast<u32>((std::max)(0, (std::min)(255, fadeAlpha)));
        alpha = (std::min)(alpha, clampedAlpha);
    }

    const ActorPresentationFlash& flash = actor->m_presentationFlash;
    const u32 flashAge = now - flash.startTick;
    const bool flashing = flashAge < flash.endMs;
    u32 tint = 0xFFFFFF;
    if (flashing) {
        const bool rising = flashAge < flash.peakMs;
        const u32 from = rising ? flash.startColor : flash.peakColor;
        const u32 to = rising ? flash.peakColor : 0xFFFFFF;
        const float fraction = rising ? static_cast<float>(flashAge) / flash.peakMs
            : static_cast<float>(flashAge - flash.peakMs) / (flash.endMs - flash.peakMs);
        tint = 0;
        for (int shift : { 0, 8, 16 }) {
            const float channel = static_cast<float>((from >> shift) & 255);
            const float target = static_cast<float>((to >> shift) & 255);
            tint |= static_cast<u32>(channel + (target - channel) * fraction) << shift;
        }
    }
    const auto applyStatusTint = [&tint](u32 statusTint) {
        if (statusTint == 0xFFFFFFu) return;
        u32 filteredTint = 0;
        for (int shift : { 0, 8, 16 }) {
            const u32 channel = ((tint >> shift) & 255u) * ((statusTint >> shift) & 255u) / 255u;
            filteredTint |= channel << shift;
        }
        tint = filteredTint;
    };
    applyStatusTint(actor->GetBodyStateSpriteTint());
    if (actor->IsPoisonStatusActive()) {
        applyStatusTint(0xB478FFu);
    }
    const u32 bodyAlpha = actor->m_camouflageStatusActive ? (alpha + 1u) / 2u : alpha;
    const u32 billboardColor = (bodyAlpha << 24) | tint;

    const auto submit = [&](u32 color, float offsetX, float offsetY, D3DBLEND destBlend,
        bool useFaceBlend = false) {
        return SubmitActorBillboard(entry, actor->m_billboardTexture, color, offsetX, offsetY, destBlend, useFaceBlend);
    };
    RenderEnergyCoatAura(entry, alpha, now);
    const bool rendered = submit(billboardColor, 0.0f, 0.0f, D3DBLEND_INVSRCALPHA);
    const auto submitGlow = [&](u32 color, float opacity, float haloRadius) {
        const u32 glowColor = (static_cast<u32>(bodyAlpha * opacity) << 24) | color;
        // Reuse the current sprite's silhouette, including motion and transparency.
        // Keep these faces beside their actor in depth order.
        submit(glowColor, 0.0f, 0.0f, D3DBLEND_ONE, true);
        if (haloRadius > 0.0f) {
            const u32 haloColor = (static_cast<u32>(bodyAlpha * opacity / 8.0f) << 24) | color;
            for (int index = 0; index < 8; ++index) {
                const float angle = static_cast<float>(index) * 0.78539816f;
                submit(haloColor, std::cos(angle) * haloRadius,
                    std::sin(angle) * haloRadius, D3DBLEND_ONE, true);
            }
        }
    };
    if (rendered && g_session.m_isEffectOn && actor->IsFrenzyStatusActive(now)) {
        // Status-owned glow has no animation timeout and cannot be overwritten by
        // the separate short-lived hit/buff flashes. The status removal ends it.
        submitGlow(0xFF2020u, 0.65f, 2.5f);
    }
    const ActorAdditiveFlash& additiveFlash = actor->m_additiveFlash;
    const u32 additiveAge = now - additiveFlash.startTick;
    if (rendered && additiveAge < additiveFlash.durationMs) {
        const float fade = additiveFlash.peakMs > 0 && additiveFlash.peakMs < additiveFlash.durationMs
            ? (std::min)(static_cast<float>(additiveAge) / additiveFlash.peakMs,
                static_cast<float>(additiveFlash.durationMs - additiveAge)
                    / (additiveFlash.durationMs - additiveFlash.peakMs))
            : 1.0f - static_cast<float>(additiveAge) / additiveFlash.durationMs;
        submitGlow(additiveFlash.color, fade * additiveFlash.opacity, additiveFlash.haloRadius);
    }
    if (rendered && flashing && flash.haloAlpha > 0.0f && flash.haloRadius > 0.0f) {
        const float fade = 1.0f - static_cast<float>(flashAge) / flash.endMs;
        const u32 haloColor = (static_cast<u32>(bodyAlpha * flash.haloAlpha * fade / 8.0f) << 24) | tint;
        for (int index = 0; index < 8; ++index) {
            const float angle = static_cast<float>(index) * 0.78539816f;
            submit(haloColor, std::cos(angle) * flash.haloRadius,
                std::sin(angle) * flash.haloRadius, D3DBLEND_ONE);
        }
    }
    return rendered;
}

ActorBillboardGeometry GetActorBillboardGeometry(const CPc& actor)
{
    return {actor.m_billboardTextureWidth, actor.m_billboardTextureHeight,
        actor.m_billboardAnchorX, actor.m_billboardAnchorY, actor.m_billboardOpaqueBounds};
}

bool ProjectActorBillboard(const vector3d& position,
    const ActorBillboardGeometry& geometry,
    const CTexture& texture,
    bool isPc,
    const matrix& viewMatrix,
    float zoom,
    CWorld::BillboardScreenEntry* outEntry)
{
    const float textureWidth = static_cast<float>((std::max)(1, geometry.width));
    const float textureHeight = static_cast<float>((std::max)(1, geometry.height));
    const float anchorX = static_cast<float>(geometry.anchorX);
    const float anchorY = static_cast<float>((std::max)(1, geometry.anchorY));

    const int opaqueLeftPx = geometry.opaqueBounds.left;
    const int opaqueTopPx = geometry.opaqueBounds.top;
    const int opaqueRightPx = geometry.opaqueBounds.right;
    const int opaqueBottomPx = geometry.opaqueBounds.bottom;

    float leftPixels = 0.0f;
    float topPixels = 0.0f;
    float rightPixels = textureWidth;
    float bottomPixels = textureHeight;
    if (opaqueRightPx > opaqueLeftPx && opaqueBottomPx > opaqueTopPx) {
        leftPixels = static_cast<float>(opaqueLeftPx);
        topPixels = static_cast<float>(opaqueTopPx);
        rightPixels = static_cast<float>(opaqueRightPx);
        bottomPixels = static_cast<float>(opaqueBottomPx);
    }
    if (!isPc) {
        bottomPixels = (std::max)(bottomPixels, anchorY + 1.0f);
    }

    const float worldHeight = zoom * kPlayerBillboardWorldHeightScale;
    // Composition anchors move as poses grow. Keep sprite pixels at their
    // original world scale so a wide swing cannot resize the whole character.
    const float unitsPerPixel = worldHeight / kActorBillboardScaleAnchorY;
    const float leftUnits = (anchorX - leftPixels) * unitsPerPixel;
    const float rightUnits = (rightPixels - anchorX) * unitsPerPixel;
    const float topUnits = (anchorY - topPixels) * unitsPerPixel;
    const float bottomUnits = (bottomPixels - anchorY) * unitsPerPixel;

    vector3d renderUp = NormalizeVec3(ScaleVec3(g_renderer.m_eyeUp, -1.0f));
    vector3d renderRight = NormalizeVec3(g_renderer.m_eyeRight);
    if (std::fabs(renderUp.x) < 0.0001f && std::fabs(renderUp.y) < 0.0001f && std::fabs(renderUp.z) < 0.0001f) {
        renderUp = vector3d{ 0.0f, -1.0f, 0.0f };
    }
    if (std::fabs(renderRight.x) < 0.0001f && std::fabs(renderRight.y) < 0.0001f && std::fabs(renderRight.z) < 0.0001f) {
        renderRight = vector3d{ 1.0f, 0.0f, 0.0f };
    }

    tlvertex3d projectedBase{};
    if (!ProjectPoint(g_renderer, viewMatrix, position, &projectedBase)) {
        return false;
    }

    vector3d eyeForward = NormalizeVec3(g_renderer.m_eyeForward);
    if (std::fabs(eyeForward.x) < 0.0001f && std::fabs(eyeForward.y) < 0.0001f && std::fabs(eyeForward.z) < 0.0001f) {
        eyeForward = vector3d{ 0.0f, 0.0f, 1.0f };
    }
    vector3d flatForward = vector3d{ eyeForward.x, 0.0f, eyeForward.z };
    flatForward = NormalizeVec3(flatForward);
    if (std::fabs(flatForward.x) < 0.0001f && std::fabs(flatForward.z) < 0.0001f) {
        flatForward = vector3d{ 0.0f, 0.0f, 1.0f };
    }
    const vector3d depthUp = vector3d{ 0.0f, -1.0f, 0.0f };
    vector3d depthRight = NormalizeVec3(CrossVec3(depthUp, flatForward));
    if (std::fabs(depthRight.x) < 0.0001f && std::fabs(depthRight.y) < 0.0001f && std::fabs(depthRight.z) < 0.0001f) {
        depthRight = vector3d{ 1.0f, 0.0f, 0.0f };
    }
    const float depthBiasWorld = (std::max)(kPlayerBillboardDepthWorldBiasMin,
        (std::min)(kPlayerBillboardDepthWorldBiasMax, worldHeight * kPlayerBillboardDepthWorldBiasScale));
    const vector3d depthAnchorBase = AddVec3(position, ScaleVec3(depthUp, topUnits * kPlayerBillboardDepthHeightBiasFactor));
    tlvertex3d projectedDepthBase{};
    const float baseTopForwardBiasWorld = depthBiasWorld * kPlayerBillboardTopDepthForwardBiasScale * kPlayerBillboardDepthHeightBiasFactor;
    const vector3d depthBiasedBase = AddVec3(
        AddVec3(depthAnchorBase, ScaleVec3(flatForward, -depthBiasWorld)),
        ScaleVec3(eyeForward, -baseTopForwardBiasWorld));
    if (!ProjectPoint(g_renderer, viewMatrix, depthBiasedBase, &projectedDepthBase)) {
        projectedDepthBase = projectedBase;
    }

    const vector3d renderVerts[4] = {
        AddVec3(AddVec3(position, ScaleVec3(renderUp, topUnits)), ScaleVec3(renderRight, -leftUnits)),
        AddVec3(AddVec3(position, ScaleVec3(renderUp, topUnits)), ScaleVec3(renderRight, rightUnits)),
        AddVec3(AddVec3(position, ScaleVec3(renderUp, -bottomUnits)), ScaleVec3(renderRight, -leftUnits)),
        AddVec3(AddVec3(position, ScaleVec3(renderUp, -bottomUnits)), ScaleVec3(renderRight, rightUnits)),
    };

    tlvertex3d projectedRenderVerts[4]{};
    float renderMinX = projectedBase.x;
    float renderMinY = projectedBase.y;
    float renderMaxX = projectedBase.x;
    float renderMaxY = projectedBase.y;
    for (int index = 0; index < 4; ++index) {
        if (!ProjectPoint(g_renderer, viewMatrix, renderVerts[index], &projectedRenderVerts[index])) {
            return false;
        }
        const tlvertex3d& projected = projectedRenderVerts[index];
        renderMinX = (std::min)(renderMinX, projected.x);
        renderMinY = (std::min)(renderMinY, projected.y);
        renderMaxX = (std::max)(renderMaxX, projected.x);
        renderMaxY = (std::max)(renderMaxY, projected.y);
    }

    const float fullTopUnits = (isPc ? kActorBillboardScaleAnchorY : anchorY) * unitsPerPixel;
    const float visibleBottomUnits = bottomUnits;
    const vector3d fullDepthTopCenter = AddVec3(position, ScaleVec3(depthUp, fullTopUnits));
    const vector3d fullDepthBottomCenter = AddVec3(position, ScaleVec3(depthUp, -visibleBottomUnits));
    tlvertex3d projectedDepthTop{};
    {
        const vector3d depthBiasedTop = AddVec3(
            AddVec3(fullDepthTopCenter, ScaleVec3(flatForward, -depthBiasWorld)),
            ScaleVec3(eyeForward, -(depthBiasWorld * kPlayerBillboardTopDepthForwardBiasScale)));
        if (!ProjectPoint(g_renderer, viewMatrix, depthBiasedTop, &projectedDepthTop)) {
            projectedDepthTop = projectedDepthBase;
        }
    }
    tlvertex3d projectedDepthBottom{};
    {
        const vector3d depthBiasedBottom = AddVec3(fullDepthBottomCenter, ScaleVec3(flatForward, -depthBiasWorld));
        if (!ProjectPoint(g_renderer, viewMatrix, depthBiasedBottom, &projectedDepthBottom)) {
            projectedDepthBottom = projectedBase;
        }
    }

    // Actor dimensions are logical sprite pixels; the uploaded pose can be 2x.
    // Legacy D3D also pads textures to powers of two. Sample only the uploaded
    // region, while retaining the same geometry and attachment anchors.
    const float uAdjust = texture.m_w > 0
        ? static_cast<float>(texture.m_surfaceUpdateWidth) / texture.m_w : 1.0f;
    const float vAdjust = texture.m_h > 0
        ? static_cast<float>(texture.m_surfaceUpdateHeight) / texture.m_h : 1.0f;
    const float u0 = leftPixels / textureWidth * uAdjust;
    const float v0 = topPixels / textureHeight * vAdjust;
    const float u1 = rightPixels / textureWidth * uAdjust;
    const float v1 = bottomPixels / textureHeight * vAdjust;

    const float minRenderOow = (std::min)(projectedDepthTop.oow, projectedDepthBottom.oow);
    for (int index = 0; index < 4; ++index) {
        const tlvertex3d& projected = projectedRenderVerts[index];
        outEntry->renderX[index] = projected.x;
        outEntry->renderY[index] = projected.y;
        const tlvertex3d& projectedDepth = index < 2 ? projectedDepthTop : projectedDepthBottom;
        outEntry->renderZ[index] = projectedDepth.z;
        outEntry->renderOow[index] = projectedDepth.oow;
    }
    outEntry->renderU[0] = u0;
    outEntry->renderV[0] = v0;
    outEntry->renderU[1] = u1;
    outEntry->renderV[1] = v0;
    outEntry->renderU[2] = u0;
    outEntry->renderV[2] = v1;
    outEntry->renderU[3] = u1;
    outEntry->renderV[3] = v1;

    outEntry->screenY = projectedBase.y;
    outEntry->depthKey = minRenderOow;
    outEntry->left = renderMinX;
    outEntry->top = renderMinY;
    outEntry->right = renderMaxX;
    outEntry->bottom = renderMaxY;
    outEntry->labelX = (renderMinX + renderMaxX) * 0.5f;
    outEntry->labelY = renderMaxY;
    outEntry->baseX = projectedBase.x;
    outEntry->baseY = projectedBase.y;
    outEntry->baseZ = projectedDepthBase.z;
    outEntry->baseOow = projectedDepthBase.oow;
    return true;
}

bool BuildBillboardRenderEntry(CPc* actor,
    const matrix& viewMatrix,
    float cameraLongitude,
    float zoom,
    CWorld::BillboardScreenEntry* outEntry)
{
    if (!actor || !outEntry || !actor->m_isVisible || actor->IsHidingOrCloaked()) {
        return false;
    }
    if (!actor->EnsureBillboardTexture(cameraLongitude) || !actor->m_billboardTexture) {
        return false;
    }
    outEntry->actor = actor;
    return ProjectActorBillboard(actor->m_pos, GetActorBillboardGeometry(*actor),
        *actor->m_billboardTexture, actor->m_isPc != 0, viewMatrix, zoom, outEntry);
}

void RenderHallucinationWalkTrail(CPc& actor, const matrix& viewMatrix, float zoom, u32 now)
{
    constexpr size_t kCopyCount = 5;
    constexpr u32 kSampleIntervalMs = 200;
    constexpr u32 kFadeDurationMs = 1000;
    constexpr u32 kPeakAlpha = 166;

    if (!g_session.m_isEffectOn || !actor.m_isVisibleBody || actor.m_vanishTime != 0
        || !actor.IsHallucinationWalkStatusActive(now)) {
        actor.m_hallucinationWalkTrail.reset();
        return;
    }
    if (!actor.m_hallucinationWalkTrail) {
        if (actor.m_isMoving) {
            actor.m_hallucinationWalkTrail = std::make_unique<HallucinationWalkTrail>();
            actor.m_hallucinationWalkTrail->lastPosition = actor.m_pos;
        }
        return;
    }

    auto& trail = *actor.m_hallucinationWalkTrail;
    const float dx = actor.m_pos.x - trail.lastPosition.x;
    const float dz = actor.m_pos.z - trail.lastPosition.z;
    trail.lastPosition = actor.m_pos;
    // An abrupt position correction should start a fresh trail.
    if (dx * dx + dz * dz > zoom * zoom) {
        trail.pending.reset();
        trail.copies.clear();
        return;
    }

    while (!trail.copies.empty() && now - trail.copies.front().tick >= kFadeDurationMs) {
        trail.copies.pop_front();
    }
    if (trail.pending && now - trail.pending->tick >= kFadeDurationMs) {
        trail.pending.reset();
    }

    // A sampled pose becomes visible after the actor moves away from its anchor.
    if (trail.pending && (actor.m_pos.x != trail.pending->position.x
            || actor.m_pos.z != trail.pending->position.z)) {
        if (trail.copies.size() == kCopyCount) {
            trail.copies.pop_front();
        }
        trail.copies.push_back(std::move(*trail.pending));
        trail.pending.reset();
    }
    if (actor.m_isMoving && (dx != 0.0f || dz != 0.0f) && !trail.pending
        && (trail.copies.empty() || now - trail.copies.back().tick >= kSampleIntervalMs)) {
        if (auto texture = actor.RetainBillboardTexture()) {
            trail.pending = HallucinationWalkAfterimage{
                actor.m_pos, GetActorBillboardGeometry(actor), std::move(texture), now};
        }
    }

    const u32 peakAlpha = actor.m_camouflageStatusActive ? kPeakAlpha / 2u : kPeakAlpha;
    for (const auto& copy : trail.copies) {
        CWorld::BillboardScreenEntry entry{};
        if (ProjectActorBillboard(copy.position, copy.geometry, *copy.texture,
                actor.m_isPc != 0, viewMatrix, zoom, &entry)) {
            const u32 age = now - copy.tick;
            const u32 alpha = peakAlpha * (kFadeDurationMs - age) / kFadeDurationMs;
            SubmitActorBillboard(entry, copy.texture.get(), (alpha << 24) | 0xFFFFFFu);
        }
    }
}

bool CompareBillboardRenderEntry(const CWorld::BillboardScreenEntry& lhs, const CWorld::BillboardScreenEntry& rhs)
{
    if (lhs.screenY != rhs.screenY) {
        return lhs.screenY < rhs.screenY;
    }
    return lhs.depthKey > rhs.depthKey;
}

std::string ToLowerAscii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

std::string NormalizeSlashPath(std::string value)
{
    std::replace(value.begin(), value.end(), '/', '\\');
    return value;
}

std::string BaseNameOfPath(const std::string& path)
{
    const std::string normalized = NormalizeSlashPath(path);
    const size_t slash = normalized.find_last_of('\\');
    if (slash == std::string::npos) {
        return normalized;
    }
    return normalized.substr(slash + 1);
}

const std::map<std::string, std::string>& GetResNameTableAliasesWorld()
{
    static bool s_loaded = false;
    static std::map<std::string, std::string> s_aliases;
    if (s_loaded) {
        return s_aliases;
    }

    s_loaded = true;

    int size = 0;
    unsigned char* bytes = g_fileMgr.GetData("data\\resnametable.txt", &size);
    if (!bytes || size <= 0) {
        delete[] bytes;
        return s_aliases;
    }

    std::string text(reinterpret_cast<const char*>(bytes), static_cast<size_t>(size));
    delete[] bytes;

    size_t lineStart = 0;
    while (lineStart < text.size()) {
        size_t lineEnd = text.find_first_of("\r\n", lineStart);
        if (lineEnd == std::string::npos) {
            lineEnd = text.size();
        }

        std::string line = text.substr(lineStart, lineEnd - lineStart);
        lineStart = text.find_first_not_of("\r\n", lineEnd);
        if (lineStart == std::string::npos) {
            lineStart = text.size();
        }

        if (line.empty() || (line.size() >= 2 && line[0] == '/' && line[1] == '/')) {
            continue;
        }

        const size_t firstHash = line.find('#');
        const size_t secondHash = firstHash == std::string::npos ? std::string::npos : line.find('#', firstHash + 1);
        if (firstHash == std::string::npos || secondHash == std::string::npos || firstHash == 0 || secondHash <= firstHash + 1) {
            continue;
        }

        std::string key = NormalizeSlashPath(line.substr(0, firstHash));
        std::string value = NormalizeSlashPath(line.substr(firstHash + 1, secondHash - firstHash - 1));
        if (!key.empty() && !value.empty()) {
            s_aliases[ToLowerAscii(key)] = value;
        }
    }

    return s_aliases;
}

std::string ResolveAliasNameWorld(const std::string& candidate)
{
    if (candidate.empty()) {
        return std::string();
    }

    const auto& aliases = GetResNameTableAliasesWorld();
    const std::string normalized = ToLowerAscii(NormalizeSlashPath(candidate));
    const auto it = aliases.find(normalized);
    if (it != aliases.end()) {
        return it->second;
    }

    const std::string candidateBase = ToLowerAscii(BaseNameOfPath(normalized));
    for (const auto& entry : aliases) {
        if (ToLowerAscii(BaseNameOfPath(entry.first)) == candidateBase) {
            return entry.second;
        }
    }

    return std::string();
}

std::string ResolveExistingPathWorld(const std::string& candidate, const std::vector<std::string>& directPrefixes)
{
    if (candidate.empty()) {
        return std::string();
    }

    const std::string normalized = NormalizeSlashPath(candidate);
    if (g_fileMgr.IsDataExist(normalized.c_str())) {
        return normalized;
    }

    for (const std::string& prefix : directPrefixes) {
        const std::string prefixed = NormalizeSlashPath(prefix + normalized);
        if (g_fileMgr.IsDataExist(prefixed.c_str())) {
            return prefixed;
        }
    }

    return std::string();
}

const std::vector<std::string>& GetDataNamesByExtensionWorld(const char* ext)
{
    static std::map<std::string, std::vector<std::string>> s_byExt;
    const std::string key = ToLowerAscii(ext ? ext : "");
    auto it = s_byExt.find(key);
    if (it != s_byExt.end()) {
        return it->second;
    }

    std::vector<std::string> names;
    g_fileMgr.CollectDataNamesByExtension(key.c_str(), names);
    auto inserted = s_byExt.emplace(key, std::move(names));
    return inserted.first->second;
}

std::string ResolveDataPathWorld(const std::string& fileName, const char* ext, const std::vector<std::string>& directPrefixes)
{
    if (fileName.empty()) {
        return std::string();
    }

    const std::string normalizedName = NormalizeSlashPath(fileName);
    for (const std::string& prefix : directPrefixes) {
        const std::string candidate = NormalizeSlashPath(prefix + normalizedName);
        if (g_fileMgr.IsDataExist(candidate.c_str())) {
            return candidate;
        }

        const std::string alias = ResolveAliasNameWorld(candidate);
        if (!alias.empty()) {
            const std::string resolvedAlias = ResolveExistingPathWorld(alias, directPrefixes);
            if (!resolvedAlias.empty()) {
                return resolvedAlias;
            }
        }
    }

    const std::string directAlias = ResolveAliasNameWorld(normalizedName);
    if (!directAlias.empty()) {
        const std::string resolvedDirectAlias = ResolveExistingPathWorld(directAlias, directPrefixes);
        if (!resolvedDirectAlias.empty()) {
            return resolvedDirectAlias;
        }
    }

    const std::string wantedBase = ToLowerAscii(BaseNameOfPath(normalizedName));
    const std::string wantedStem = wantedBase.rfind('.') != std::string::npos
        ? wantedBase.substr(0, wantedBase.rfind('.'))
        : wantedBase;
    const auto& knownNames = GetDataNamesByExtensionWorld(ext);
    for (const std::string& known : knownNames) {
        if (ToLowerAscii(BaseNameOfPath(known)) == wantedBase) {
            return known;
        }
    }

    for (const std::string& known : knownNames) {
        const std::string knownLower = ToLowerAscii(known);
        if (knownLower.find(wantedStem) != std::string::npos) {
            return known;
        }
    }

    for (const std::string& prefix : directPrefixes) {
        const std::string alias = ResolveAliasNameWorld(prefix + normalizedName);
        if (!alias.empty()) {
            const std::string aliasBase = ToLowerAscii(BaseNameOfPath(alias));
            if (aliasBase == wantedBase || aliasBase.find(wantedStem) != std::string::npos) {
                const std::string resolvedAlias = ResolveExistingPathWorld(alias, directPrefixes);
                if (!resolvedAlias.empty()) {
                    return resolvedAlias;
                }
            }
        }
    }

    return std::string();
}

std::string ResolveWaterTexturePath(int waterSet, int frameIndex)
{
    char fileName[32] = {};
    std::snprintf(fileName, sizeof(fileName), "water%d%02d.jpg", waterSet, frameIndex);

    static const char* const kWaterFolderKor =
        "data\\texture\\"
        "\xBF\xF6\xC5\xCD"
        "\\";
    const std::vector<std::string> prefixes = {
        kWaterFolderKor,
        "data\\texture\\water\\",
        "texture\\water\\",
        ""
    };
    return ResolveDataPathWorld(fileName, ".jpg", prefixes);
}

u32 ResolveWaterColor(const C3dGround& ground)
{
    if (ground.m_waterSet == 4) {
        const u8 r = static_cast<u8>((std::max)(0.0f, (std::min)(255.0f, ground.m_ambientCol.x * 255.0f)));
        const u8 g = static_cast<u8>((std::max)(0.0f, (std::min)(255.0f, ground.m_ambientCol.y * 255.0f)));
        const u8 b = static_cast<u8>((std::max)(0.0f, (std::min)(255.0f, ground.m_ambientCol.z * 255.0f)));
        return 0x90000000u | (static_cast<u32>(r) << 16) | (static_cast<u32>(g) << 8) | static_cast<u32>(b);
    }

    return kWaterDefaultColor;
}

CTexture* UpdateGroundWater(C3dGround& ground)
{
    if (g_renderer.ModernFireWater().IsEnabled()) {
        ground.m_waterTex = nullptr;
        return nullptr;
    }
    const u32 now = timeGetTime();
    if (ground.m_lastWaterAnimTick == 0) {
        ground.m_lastWaterAnimTick = now;
    }

    const u32 elapsedMs = now - ground.m_lastWaterAnimTick;
    ground.m_lastWaterAnimTick = now;

    const unsigned long long scaledElapsed = static_cast<unsigned long long>(elapsedMs) * kWaterAnimationTicksPerSecond;
    ground.m_waterAnimAccumulator += static_cast<u32>(scaledElapsed);
    const u32 waterSteps = ground.m_waterAnimAccumulator / 1000u;
    ground.m_waterAnimAccumulator %= 1000u;

    const int texAnimCycle = (std::max)(1, ground.m_texAnimCycle);
    const int totalFrames = 32 * texAnimCycle;
    if (waterSteps > 0) {
        ground.m_waterCnt = (ground.m_waterCnt + static_cast<int>(waterSteps % static_cast<u32>(totalFrames))) % totalFrames;

        long long waterOffset = static_cast<long long>(ground.m_waterOffset)
            + static_cast<long long>(ground.m_waveSpeed) * static_cast<long long>(waterSteps);
        waterOffset %= 360;
        if (waterOffset > 180) {
            waterOffset -= 360;
        }
        if (waterOffset < -180) {
            waterOffset += 360;
        }
        ground.m_waterOffset = static_cast<int>(waterOffset);
    }

    const int frameIndex = (ground.m_waterCnt / texAnimCycle) % 32;
    std::string texturePath = ResolveWaterTexturePath(ground.m_waterSet, frameIndex);
    CTexture* texture = texturePath.empty() ? nullptr : g_texMgr.GetTexture(texturePath.c_str(), false);
    if ((!texture || texture == &CTexMgr::s_dummy_texture) && ground.m_waterSet >= 0) {
        texturePath = ResolveWaterTexturePath(ground.m_waterSet % 6, frameIndex);
        texture = texturePath.empty() ? nullptr : g_texMgr.GetTexture(texturePath.c_str(), false);
    }
    ground.m_waterTex = (texture == &CTexMgr::s_dummy_texture) ? nullptr : texture;
    return ground.m_waterTex;
}

bool BuildWaterQuadHeights(const C3dGround& ground,
    int tileX,
    int tileY,
    float* outH0,
    float* outH1,
    float* outH2,
    float* outH3)
{
    if (!outH0 || !outH1 || !outH2 || !outH3) {
        return false;
    }

    const auto& modern = g_renderer.ModernFireWater();
    if (modern.IsEnabled()) {
        const float x0 = GroundCoordX(tileX, ground.m_width, ground.m_zoom);
        const float x1 = GroundCoordX(tileX + 1, ground.m_width, ground.m_zoom);
        const float z0 = GroundCoordZ(tileY, ground.m_height, ground.m_zoom);
        const float z1 = GroundCoordZ(tileY + 1, ground.m_height, ground.m_zoom);
        const float amplitude = (std::min)(3.0f, (std::max)(0.9f, 0.8f + std::fabs(ground.m_waveHeight) * 2.5f));
        *outH0 = ground.m_waterLevel + modern.WaterHeight(x0, z0, amplitude);
        *outH1 = ground.m_waterLevel + modern.WaterHeight(x1, z0, amplitude);
        *outH2 = ground.m_waterLevel + modern.WaterHeight(x0, z1, amplitude);
        *outH3 = ground.m_waterLevel + modern.WaterHeight(x1, z1, amplitude);
        return true;
    }

    if (ground.m_waveHeight == 0.0f) {
        *outH0 = ground.m_waterLevel;
        *outH1 = ground.m_waterLevel;
        *outH2 = ground.m_waterLevel;
        *outH3 = ground.m_waterLevel;
        return true;
    }

    const int diagonal = tileX + tileY;
    const int waterOffset = ground.m_waterOffset;
    const int pitch = ground.m_wavePitch;
    *outH1 = GetSin(waterOffset + pitch * diagonal) * ground.m_waveHeight + ground.m_waterLevel;
    *outH0 = GetSin(waterOffset + pitch * (tileX + tileY - 1)) * ground.m_waveHeight + ground.m_waterLevel;
    *outH3 = GetSin(waterOffset + pitch * (tileX + tileY + 1)) * ground.m_waveHeight + ground.m_waterLevel;
    *outH2 = *outH1;
    return true;
}

void SubmitWaterQuad(C3dGround& ground,
    const matrix& viewMatrix,
    int tileX,
    int tileY,
    const CGroundCell& cell)
{
    if (!ground.m_waterTex && !g_renderer.ModernFireWater().IsEnabled()) {
        return;
    }

    float h0 = ground.m_waterLevel;
    float h1 = ground.m_waterLevel;
    float h2 = ground.m_waterLevel;
    float h3 = ground.m_waterLevel;
    if (!BuildWaterQuadHeights(ground, tileX, tileY, &h0, &h1, &h2, &h3)) {
        return;
    }

    const bool submerged = g_renderer.ModernFireWater().IsEnabled()
        ? (cell.h[0] > h0 || cell.h[1] > h1 || cell.h[2] > h2 || cell.h[3] > h3)
        : (cell.h[0] > h1 || cell.h[1] > h1 || cell.h[2] > h1 || cell.h[3] > h1);
    if (!submerged) {
        return;
    }

    const float x0 = GroundCoordX(tileX, ground.m_width, ground.m_zoom);
    const float x1 = GroundCoordX(tileX + 1, ground.m_width, ground.m_zoom);
    const float z0 = GroundCoordZ(tileY, ground.m_height, ground.m_zoom);
    const float z1 = GroundCoordZ(tileY + 1, ground.m_height, ground.m_zoom);
    const vector3d waterVerts[4] = {
        vector3d{ x0, h0, z0 },
        vector3d{ x1, h1, z0 },
        vector3d{ x0, h2, z1 },
        vector3d{ x1, h3, z1 },
    };

    if (g_renderer.ModernFireWater().IsEnabled()) {
        const float depths[4] = { cell.h[0] - h0, cell.h[1] - h1, cell.h[2] - h2, cell.h[3] - h3 };
        g_renderer.ModernFireWater().QueueWater(g_renderer, viewMatrix, waterVerts, depths, ResolveWaterColor(ground));
        return;
    }

    RPFace* face = g_renderer.BorrowNullRP();
    if (!face) {
        return;
    }

    face->primType = D3DPT_TRIANGLESTRIP;
    face->verts = face->m_verts;
    face->numVerts = 4;
    face->indices = nullptr;
    face->numIndices = 0;
    face->tex = ground.m_waterTex;
    face->mtPreset = 0;
    face->cullMode = D3DCULL_NONE;
    face->srcAlphaMode = D3DBLEND_SRCALPHA;
    face->destAlphaMode = D3DBLEND_INVSRCALPHA;
    face->alphaSortKey = 0.0f;

    const u32 color = ResolveWaterColor(ground);
    for (int i = 0; i < 4; ++i) {
        if (!ProjectPoint(g_renderer, viewMatrix, waterVerts[i], &face->m_verts[i])) {
            return;
        }
        face->m_verts[i].color = color;
        face->m_verts[i].specular = 0xFF000000u;
    }

    const float baseU = static_cast<float>(tileX & 3);
    const float baseV = static_cast<float>(tileY & 3);
    face->m_verts[0].tu = baseU * kWaterTexUvScale;
    face->m_verts[0].tv = baseV * kWaterTexUvScale;
    face->m_verts[1].tu = (baseU + 1.0f) * kWaterTexUvScale;
    face->m_verts[1].tv = baseV * kWaterTexUvScale;
    face->m_verts[2].tu = baseU * kWaterTexUvScale;
    face->m_verts[2].tv = (baseV + 1.0f) * kWaterTexUvScale;
    face->m_verts[3].tu = (baseU + 1.0f) * kWaterTexUvScale;
    face->m_verts[3].tv = (baseV + 1.0f) * kWaterTexUvScale;

    face->alphaSortKey = face->m_verts[0].oow;
    g_renderer.AddRP(face, 1);
}

u32 DebugGroundColor(int textureId)
{
    static const u32 kColors[] = {
        0xFFFF4040u,
        0xFF40FF40u,
        0xFF4080FFu,
        0xFFFFFF40u,
        0xFFFF8040u,
        0xFF40FFFFu,
        0xFFFF40FFu,
        0xFFFFC040u,
        0xFF80FF40u,
        0xFF40C0FFu,
    };

    if (textureId < 0) {
        return 0xFFFF00FFu;
    }
    return kColors[static_cast<size_t>(textureId) % (sizeof(kColors) / sizeof(kColors[0]))];
}

float GroundCoordX(int x, int width, float zoom)
{
    return (static_cast<float>(x) - static_cast<float>(width) * 0.5f) * zoom;
}

float GroundCoordZ(int y, int height, float zoom)
{
    return (static_cast<float>(y) - static_cast<float>(height) * 0.5f) * zoom;
}

vector3d AttrCoord(int x, int y, int width, int height, float zoom, float cellHeight)
{
    return vector3d{
        GroundCoordX(x, width, zoom),
        cellHeight,
        GroundCoordZ(y, height, zoom)
    };
}

int GroundTileFromWorldX(float worldX, int width, float zoom)
{
    if (zoom <= 0.0f) {
        return 0;
    }
    return static_cast<int>(std::floor(worldX / zoom + static_cast<float>(width) * 0.5f));
}

int GroundTileFromWorldZ(float worldZ, int height, float zoom)
{
    if (zoom <= 0.0f) {
        return 0;
    }
    return static_cast<int>(std::floor(worldZ / zoom + static_cast<float>(height) * 0.5f));
}

bool DoesWorldPositionCoverAttrCell(const C3dAttr& attr, const vector3d& pos, float radius, int attrX, int attrY)
{
    if (attrX < 0 || attrY < 0 || attrX >= attr.m_width || attrY >= attr.m_height) {
        return false;
    }

    const float zoom = static_cast<float>(attr.m_zoom);
    if (zoom <= 0.0f) {
        return false;
    }

    const int centerTileX = GroundTileFromWorldX(pos.x, attr.m_width, zoom);
    const int centerTileY = GroundTileFromWorldZ(pos.z, attr.m_height, zoom);
    const int tileRadius = (std::max)(0, static_cast<int>(std::ceil((std::max)(0.0f, radius) / zoom)));
    return std::abs(attrX - centerTileX) <= tileRadius && std::abs(attrY - centerTileY) <= tileRadius;
}

int ClampInt(int value, int minValue, int maxValue)
{
    return (std::max)(minValue, (std::min)(maxValue, value));
}

vector2d ComputeGroundUvScale(const CTexture* texture)
{
    if (!texture) {
        return vector2d{ 1.0f, 1.0f };
    }

    unsigned int contentWidth = texture->m_surfaceUpdateWidth > 0 ? texture->m_surfaceUpdateWidth : texture->m_w;
    unsigned int contentHeight = texture->m_surfaceUpdateHeight > 0 ? texture->m_surfaceUpdateHeight : texture->m_h;
    if (contentWidth == 0 || contentHeight == 0) {
        return vector2d{ 1.0f, 1.0f };
    }

    const unsigned int surfaceWidth = texture->m_w;
    const unsigned int surfaceHeight = texture->m_h;
    if (surfaceWidth == 0 || surfaceHeight == 0) {
        return vector2d{ 1.0f, 1.0f };
    }

    return vector2d{
        static_cast<float>(contentWidth) / static_cast<float>(surfaceWidth),
        static_cast<float>(contentHeight) / static_cast<float>(surfaceHeight)
    };
}

void ResetNodeState(SceneGraphNode& node)
{
    node.m_parent = nullptr;
    for (SceneGraphNode*& child : node.m_child) {
        child = nullptr;
    }
    node.m_aabb.min = vector3d{ 0.0f, 0.0f, 0.0f };
    node.m_aabb.max = vector3d{ 0.0f, 0.0f, 0.0f };
    node.m_center = vector3d{ 0.0f, 0.0f, 0.0f };
    node.m_halfSize = vector3d{ 0.0f, 0.0f, 0.0f };
    node.m_needUpdate = 1;
    node.m_actorList.clear();
    node.m_ground = nullptr;
    SetRect(&node.m_groundArea, 0, 0, 0, 0);
    node.m_attr = nullptr;
    SetRect(&node.m_attrArea, 0, 0, 0, 0);
}

RECT ComputeGroundArea(const SceneGraphNode& node, const C3dGround& ground)
{
    RECT area{};
    const int left = GroundTileFromWorldX(node.m_aabb.min.x, ground.m_width, ground.m_zoom);
    const int right = GroundTileFromWorldX(node.m_aabb.max.x, ground.m_width, ground.m_zoom);
    const int top = GroundTileFromWorldZ(node.m_aabb.min.z, ground.m_height, ground.m_zoom);
    const int bottom = GroundTileFromWorldZ(node.m_aabb.max.z, ground.m_height, ground.m_zoom);
    const int areaLeft = ClampInt(left, 0, ground.m_width);
    const int areaTop = ClampInt(top, 0, ground.m_height);
    area.left = areaLeft;
    area.right = ClampInt((std::max)(areaLeft + 1, right + 1), 0, ground.m_width);
    area.top = areaTop;
    area.bottom = ClampInt((std::max)(areaTop + 1, bottom + 1), 0, ground.m_height);
    return area;
}

RECT ComputeAttrArea(const SceneGraphNode& node, const C3dAttr& attr)
{
    RECT area{};
    const float zoom = static_cast<float>(attr.m_zoom);
    const int left = GroundTileFromWorldX(node.m_aabb.min.x, attr.m_width, zoom);
    const int right = GroundTileFromWorldX(node.m_aabb.max.x, attr.m_width, zoom);
    const int top = GroundTileFromWorldZ(node.m_aabb.min.z, attr.m_height, zoom);
    const int bottom = GroundTileFromWorldZ(node.m_aabb.max.z, attr.m_height, zoom);
    const int areaLeft = ClampInt(left, 0, attr.m_width);
    const int areaTop = ClampInt(top, 0, attr.m_height);
    area.left = areaLeft;
    area.right = ClampInt((std::max)(areaLeft + 1, right + 1), 0, attr.m_width);
    area.top = areaTop;
    area.bottom = ClampInt((std::max)(areaTop + 1, bottom + 1), 0, attr.m_height);
    return area;
}

bool ContainsPointXZ(const SceneGraphNode& node, float x, float z)
{
    return x >= node.m_aabb.min.x && x <= node.m_aabb.max.x && z >= node.m_aabb.min.z && z <= node.m_aabb.max.z;
}

void ComputeHeightRangeFromAttr(const C3dAttr& attr, float* outMinY, float* outMaxY)
{
    if (!outMinY || !outMaxY || attr.m_cells.empty()) {
        return;
    }

    bool firstHeight = true;
    for (const CAttrCell& cell : attr.m_cells) {
        const float heights[4] = { cell.h1, cell.h2, cell.h3, cell.h4 };
        for (float height : heights) {
            if (firstHeight) {
                *outMinY = *outMaxY = height;
                firstHeight = false;
            } else {
                *outMinY = (std::min)(*outMinY, height);
                *outMaxY = (std::max)(*outMaxY, height);
            }
        }
    }
}

bool ReadAttrI32(const unsigned char* buffer, size_t size, size_t* offset, int* outValue)
{
    if (!offset || !outValue || *offset + sizeof(int) > size) {
        return false;
    }
    std::memcpy(outValue, buffer + *offset, sizeof(int));
    *offset += sizeof(int);
    return true;
}

bool ReadAttrF32(const unsigned char* buffer, size_t size, size_t* offset, float* outValue)
{
    if (!offset || !outValue || *offset + sizeof(float) > size) {
        return false;
    }
    std::memcpy(outValue, buffer + *offset, sizeof(float));
    *offset += sizeof(float);
    return true;
}

vector3d SubtractVec3(const vector3d& a, const vector3d& b)
{
    return vector3d{ a.x - b.x, a.y - b.y, a.z - b.z };
}

float DotVec3(const vector3d& a, const vector3d& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

float ClampUnitFloat(float value)
{
    return (std::max)(0.0f, (std::min)(1.0f, value));
}

vector3d CrossVec3(const vector3d& a, const vector3d& b)
{
    return vector3d{
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

vector3d NormalizeVec3(const vector3d& value)
{
    const float lengthSq = DotVec3(value, value);
    if (lengthSq <= 1.0e-12f) {
        return vector3d{ 0.0f, 1.0f, 0.0f };
    }

    const float invLength = 1.0f / std::sqrt(lengthSq);
    return vector3d{ value.x * invLength, value.y * invLength, value.z * invLength };
}

vector3d ScaleVec3(const vector3d& value, float scale)
{
    return vector3d{ value.x * scale, value.y * scale, value.z * scale };
}

vector3d AddVec3(const vector3d& a, const vector3d& b)
{
    return vector3d{ a.x + b.x, a.y + b.y, a.z + b.z };
}

vector3d TransformPoint(const matrix& m, const vector3d& point)
{
    return vector3d{
        point.x * m.m[0][0] + point.y * m.m[1][0] + point.z * m.m[2][0] + m.m[3][0],
        point.x * m.m[0][1] + point.y * m.m[1][1] + point.z * m.m[2][1] + m.m[3][1],
        point.x * m.m[0][2] + point.y * m.m[1][2] + point.z * m.m[2][2] + m.m[3][2]
    };
}

bool ProjectPoint(const CRenderer& renderer, const matrix& viewMatrix, const vector3d& point, tlvertex3d* outVertex)
{
    if (!outVertex) {
        return false;
    }

    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) {
        return false;
    }

    const float clipZ = point.x * viewMatrix.m[0][2]
        + point.y * viewMatrix.m[1][2]
        + point.z * viewMatrix.m[2][2]
        + viewMatrix.m[3][2];
    if (!std::isfinite(clipZ) || clipZ <= kGroundSubmitNearPlane) {
        return false;
    }

    const float oow = 1.0f / clipZ;
    const float projectedX = point.x * viewMatrix.m[0][0]
        + point.y * viewMatrix.m[1][0]
        + point.z * viewMatrix.m[2][0]
        + viewMatrix.m[3][0];
    const float projectedY = point.x * viewMatrix.m[0][1]
        + point.y * viewMatrix.m[1][1]
        + point.z * viewMatrix.m[2][1]
        + viewMatrix.m[3][1];

    if (!std::isfinite(oow) || !std::isfinite(projectedX) || !std::isfinite(projectedY)) {
        return false;
    }

    outVertex->x = renderer.m_xoffset + projectedX * renderer.m_hpc * oow;
    outVertex->y = renderer.m_yoffset + projectedY * renderer.m_vpc * oow;
    const float depth = (1500.0f / (1500.0f - kNearPlane)) * ((1.0f / oow) - kNearPlane) * oow;
    if (!std::isfinite(outVertex->x) || !std::isfinite(outVertex->y) || !std::isfinite(depth)) {
        return false;
    }
    outVertex->z = (std::min)(1.0f, (std::max)(0.0f, depth));
    outVertex->oow = oow;
    outVertex->specular = 0xFF000000u;
    return true;
}

bool IsUsableSkyTexture(CTexture* texture)
{
    return texture && texture != &CTexMgr::s_dummy_texture && texture->m_pddsSurface;
}

vector3d RotateSkyPointY(const vector3d& point, float degrees)
{
    const float radians = degrees * 3.14159265f / 180.0f;
    const float sine = std::sin(radians);
    const float cosine = std::cos(radians);
    return vector3d{
        point.x * cosine - point.z * sine,
        point.y,
        point.z * cosine + point.x * sine
    };
}

bool SubmitSkyQuadFace(const matrix& viewMatrix,
    const vector3d& cameraPos,
    const vector3d* localVertices,
    const int (&indices)[4],
    float loopRotationDegrees,
    CTexture* texture)
{
    if (!IsUsableSkyTexture(texture)) {
        return false;
    }

    RPFace* face = g_renderer.BorrowNullRP();
    if (!face) {
        return false;
    }

    static const float kSkyUv[4][2] = {
        { 0.0f, 1.0f },
        { 1.0f, 1.0f },
        { 1.0f, 0.0f },
        { 0.0f, 0.0f },
    };

    for (int index = 0; index < 4; ++index) {
        const vector3d rotated = RotateSkyPointY(localVertices[indices[index]], loopRotationDegrees);
        const vector3d worldPoint = AddVec3(cameraPos, rotated);
        tlvertex3d projected{};
        if (!ProjectPoint(g_renderer, viewMatrix, worldPoint, &projected)) {
            return false;
        }

        projected.color = 0xFFFFFFFFu;
        projected.tu = kSkyUv[index][0];
        projected.tv = kSkyUv[index][1];
        face->m_verts[index] = projected;
    }

    face->primType = D3DPT_TRIANGLEFAN;
    face->verts = face->m_verts;
    face->numVerts = 4;
    face->indices = nullptr;
    face->numIndices = 0;
    face->tex = texture;
    face->mtPreset = 0;
    face->cullMode = D3DCULL_NONE;
    face->srcAlphaMode = D3DBLEND_SRCALPHA;
    face->destAlphaMode = D3DBLEND_INVSRCALPHA;
    face->alphaSortKey = 0.0f;
    g_renderer.AddRP(face, 1);
    return true;
}

bool RenderSkyFallbackFaces(const matrix& viewMatrix, const vector3d& cameraPos, float cameraLongitude, float cameraLatitude)
{
    static const char* const kSkyTextureNames[] = {
        "effect\\skybox_front.bmp",
        "effect\\skybox_back.bmp",
        "effect\\skybox_left.bmp",
        "effect\\skybox_right.bmp",
        "effect\\skybox_top.bmp",
    };

    CTexture* textures[std::size(kSkyTextureNames)] = {};
    for (size_t index = 0; index < std::size(kSkyTextureNames); ++index) {
        textures[index] = g_texMgr.GetTexture(kSkyTextureNames[index], false);
    }

    static const vector3d kSkyVertices[8] = {
        { -1250.0f, -450.0f, 1250.0f },
        { 1250.0f, -450.0f, 1250.0f },
        { -1250.0f, 650.0f, 1250.0f },
        { 1250.0f, 650.0f, 1250.0f },
        { -1250.0f, -450.0f, -1250.0f },
        { 1250.0f, -450.0f, -1250.0f },
        { -1250.0f, 650.0f, -1250.0f },
        { 1250.0f, 650.0f, -1250.0f },
    };
    static const int kBackIndices[4] = { 0, 1, 2, 3 };
    static const int kFrontIndices[4] = { 4, 5, 6, 7 };
    static const int kRightIndices[4] = { 1, 3, 5, 7 };
    static const int kLeftIndices[4] = { 0, 2, 4, 6 };
    static const int kTopIndices[4] = { 0, 1, 4, 5 };

    static float s_loopRotationDegrees = 0.0f;
    s_loopRotationDegrees += 0.1f;
    if (s_loopRotationDegrees >= 360.0f) {
        s_loopRotationDegrees -= 360.0f;
    }

    float relativeLongitude = cameraLongitude - s_loopRotationDegrees;
    while (relativeLongitude < 0.0f) {
        relativeLongitude += 360.0f;
    }
    while (relativeLongitude >= 360.0f) {
        relativeLongitude -= 360.0f;
    }

    int submittedFaces = 0;
    if (relativeLongitude < 90.0f || relativeLongitude > 270.0f) {
        submittedFaces += SubmitSkyQuadFace(viewMatrix, cameraPos, kSkyVertices, kBackIndices, s_loopRotationDegrees, textures[1]) ? 1 : 0;
    }
    if (relativeLongitude >= 90.0f && relativeLongitude < 270.0f) {
        submittedFaces += SubmitSkyQuadFace(viewMatrix, cameraPos, kSkyVertices, kFrontIndices, s_loopRotationDegrees, textures[0]) ? 1 : 0;
    }
    if (relativeLongitude < 180.0f) {
        submittedFaces += SubmitSkyQuadFace(viewMatrix, cameraPos, kSkyVertices, kRightIndices, s_loopRotationDegrees, textures[3]) ? 1 : 0;
    } else {
        submittedFaces += SubmitSkyQuadFace(viewMatrix, cameraPos, kSkyVertices, kLeftIndices, s_loopRotationDegrees, textures[2]) ? 1 : 0;
    }
    if (cameraLatitude > -11.0f) {
        submittedFaces += SubmitSkyQuadFace(viewMatrix, cameraPos, kSkyVertices, kTopIndices, s_loopRotationDegrees, textures[4]) ? 1 : 0;
    }

    static bool loggedFallbackActive = false;
    static bool loggedFallbackMissing = false;
    if (submittedFaces > 0) {
        if (!loggedFallbackActive) {
            loggedFallbackActive = true;
            DbgLog("[World] skybox fallback active faces=%d\n", submittedFaces);
        }
        return true;
    }

    if (!loggedFallbackMissing) {
        loggedFallbackMissing = true;
        DbgLog("[World] skybox fallback textures unresolved\n");
    }
    return false;
}

u32 ModulateColor(u32 color, const vector3d& light)
{
    const unsigned int r = (color >> 16) & 0xFFu;
    const unsigned int g = (color >> 8) & 0xFFu;
    const unsigned int b = color & 0xFFu;

    const unsigned int outR = static_cast<unsigned int>((std::min)(255.0f, r * light.x));
    const unsigned int outG = static_cast<unsigned int>((std::min)(255.0f, g * light.y));
    const unsigned int outB = static_cast<unsigned int>((std::min)(255.0f, b * light.z));
    return 0xFF000000u | (outR << 16) | (outG << 8) | outB;
}

u32 ResolveSurfaceColor(const CGroundSurface& surface)
{
    const u32 color = surface.color & 0x00FFFFFFu;
    if (color == 0) {
        return 0xFFC8C8C8u;
    }
    return 0xFF000000u | color;
}

void Unpack5BitChannel(const ColorChannel& channel, std::array<u8, 64>* outValues)
{
    if (!outValues) {
        return;
    }

    for (int i = 0; i < 64; ++i) {
        const int bitOffset = i * 5;
        const int byteOffset = bitOffset / 8;
        const int bitShift = bitOffset % 8;

        u8 unpacked = 0;
        if (bitShift >= 4) {
            unpacked = static_cast<u8>(
                ((channel.m_buffer[byteOffset] & static_cast<u8>(0xF8u >> bitShift)) << bitShift)
                | ((channel.m_buffer[byteOffset + 1] & static_cast<u8>(0xF8u << (8 - bitShift))) >> (8 - bitShift)));
        } else {
            unpacked = static_cast<u8>((channel.m_buffer[byteOffset] & static_cast<u8>(0xF8u >> bitShift)) << bitShift);
        }

        (*outValues)[static_cast<size_t>(i)] = unpacked;
    }
}

bool BuildLmInfo(const CGndRes& gnd, int index, CLMInfo* outInfo)
{
    if (!outInfo || index < 0 || index >= gnd.m_numLightmap) {
        return false;
    }

    std::memset(outInfo, 0, sizeof(*outInfo));
    if (gnd.m_verMinor == 7) {
        const size_t offset = static_cast<size_t>(index) * sizeof(CLMInfo);
        if (offset + sizeof(CLMInfo) > gnd.m_lminfoRaw.size()) {
            return false;
        }
        std::memcpy(outInfo, gnd.m_lminfoRaw.data() + offset, sizeof(CLMInfo));
        return true;
    }

    if (index >= static_cast<int>(gnd.m_lmindex.size())) {
        return false;
    }

    const LMIndex& lmIndex = gnd.m_lmindex[static_cast<size_t>(index)];
    const int channelIds[4] = { lmIndex.a, lmIndex.r, lmIndex.g, lmIndex.b };
    for (int channelId : channelIds) {
        if (channelId < 0 || channelId >= static_cast<int>(gnd.m_colorchannel.size())) {
            return false;
        }
    }

    std::array<u8, 64> channels[4];
    Unpack5BitChannel(gnd.m_colorchannel[static_cast<size_t>(lmIndex.a)], &channels[0]);
    Unpack5BitChannel(gnd.m_colorchannel[static_cast<size_t>(lmIndex.r)], &channels[1]);
    Unpack5BitChannel(gnd.m_colorchannel[static_cast<size_t>(lmIndex.g)], &channels[2]);
    Unpack5BitChannel(gnd.m_colorchannel[static_cast<size_t>(lmIndex.b)], &channels[3]);

    u8* intensity = &outInfo->idata[0][0];
    u8* surface = &outInfo->sdata[0][0][0];
    for (int i = 0; i < 64; ++i) {
        const int dst = (i / 8) + 8 * (i % 8);
        intensity[dst] = channels[0][static_cast<size_t>(i)];
        surface[dst * 3 + 0] = channels[1][static_cast<size_t>(i)];
        surface[dst * 3 + 1] = channels[2][static_cast<size_t>(i)];
        surface[dst * 3 + 2] = channels[3][static_cast<size_t>(i)];
    }
    return true;
}

u32 PackColor(u8 a, u8 r, u8 g, u8 b)
{
    return (static_cast<u32>(a) << 24)
        | (static_cast<u32>(r) << 16)
        | (static_cast<u32>(g) << 8)
        | static_cast<u32>(b);
}

vector3d UnpackSurfaceColor(u32 color)
{
    if (color == 0u) {
        return vector3d{ 1.0f, 1.0f, 1.0f };
    }

    return vector3d{
        static_cast<float>((color >> 16) & 0xFFu) / 255.0f,
        static_cast<float>((color >> 8) & 0xFFu) / 255.0f,
        static_cast<float>(color & 0xFFu) / 255.0f
    };
}

u32 MakeGroundVertexColor(u32 surfaceColor)
{
    const vector3d baseColor = UnpackSurfaceColor(surfaceColor);
    return PackColor(
        255,
        static_cast<u8>(ClampUnitFloat(baseColor.x) * 255.0f + 0.5f),
        static_cast<u8>(ClampUnitFloat(baseColor.y) * 255.0f + 0.5f),
        static_cast<u8>(ClampUnitFloat(baseColor.z) * 255.0f + 0.5f));
}

vector3d ComputeGroundEnvDiff(const vector3d& ambientCol, const vector3d& diffuseCol)
{
    return vector3d{
        ClampUnitFloat(1.0f - (1.0f - ambientCol.x) * (1.0f - diffuseCol.x)),
        ClampUnitFloat(1.0f - (1.0f - ambientCol.y) * (1.0f - diffuseCol.y)),
        ClampUnitFloat(1.0f - (1.0f - ambientCol.z) * (1.0f - diffuseCol.z))
    };
}

u32 MakeGroundVertexColor(u32 surfaceColor, const vector3d& envDiff)
{
    const vector3d baseColor = UnpackSurfaceColor(surfaceColor);
    return PackColor(
        255,
        static_cast<u8>(ClampUnitFloat(baseColor.x * envDiff.x) * 255.0f + 0.5f),
        static_cast<u8>(ClampUnitFloat(baseColor.y * envDiff.y) * 255.0f + 0.5f),
        static_cast<u8>(ClampUnitFloat(baseColor.z * envDiff.z) * 255.0f + 0.5f));
}

u32 SampleLmIntensity(const CLMInfo& lminfo, int y, int x)
{
    return PackColor(
        lminfo.idata[y][x],
        lminfo.sdata[y][x][0],
        lminfo.sdata[y][x][1],
        lminfo.sdata[y][x][2]);
}

CTexture* GetDebugGroundTestTexture()
{
    static CTexture* s_debugTexture = nullptr;
    if (s_debugTexture) {
        return s_debugTexture;
    }

    constexpr int kSize = 64;
    std::vector<unsigned int> pixels(static_cast<size_t>(kSize) * static_cast<size_t>(kSize));
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const bool major = ((x / 16) + (y / 16)) % 2 == 0;
            const bool minor = ((x / 4) + (y / 4)) % 2 == 0;
            unsigned long color = major ? 0xFFFFF0F0u : 0xFF101010u;
            if (minor) {
                color = major ? 0xFF20C020u : 0xFFC02020u;
            }
            pixels[static_cast<size_t>(y) * static_cast<size_t>(kSize) + static_cast<size_t>(x)] = color;
        }
    }

    s_debugTexture = g_texMgr.CreateTexture(kSize, kSize, pixels.data(), PF_A8R8G8B8, false);
    if (s_debugTexture) {
        std::strncpy(s_debugTexture->m_texName, "__debug_ground_checker__", sizeof(s_debugTexture->m_texName) - 1);
        s_debugTexture->m_texName[sizeof(s_debugTexture->m_texName) - 1] = '\0';
    }
    return s_debugTexture;
}
}

CLightmapMgr::CLightmapMgr()
    : m_numLightmaps(0), m_numLmSurfaces(0)
{
}

CLightmapMgr::~CLightmapMgr()
{
    Reset();
}

void CLightmapMgr::Reset()
{
    for (CTexture* surface : m_lmSurfaces) {
        delete surface;
    }
    m_lmSurfaces.clear();
    m_lightmaps.clear();
    m_numLightmaps = 0;
    m_numLmSurfaces = 0;
}

bool CLightmapMgr::Create(const CGndRes& gnd)
{
    Reset();
    if (gnd.m_numLightmap <= 0) {
        return true;
    }

    m_lightmaps.resize(static_cast<size_t>(gnd.m_numLightmap));
    m_numLightmaps = gnd.m_numLightmap;
    const int atlasCount = (gnd.m_numLightmap + kLightmapsPerAtlas - 1) / kLightmapsPerAtlas;
    m_lmSurfaces.reserve(static_cast<size_t>(atlasCount));

    for (int atlasIndex = 0; atlasIndex < atlasCount; ++atlasIndex) {
        std::vector<unsigned int> atlasPixels(static_cast<size_t>(kLightmapAtlasEdge) * static_cast<size_t>(kLightmapAtlasEdge), 0xFFFFFFFFu);
        const int atlasStart = atlasIndex * kLightmapsPerAtlas;
        const int atlasEnd = (std::min)(atlasStart + kLightmapsPerAtlas, gnd.m_numLightmap);

        for (int lightmapIndex = atlasStart; lightmapIndex < atlasEnd; ++lightmapIndex) {
            CLMInfo lminfo{};
            if (!BuildLmInfo(gnd, lightmapIndex, &lminfo)) {
                continue;
            }

            const int atlasLocalIndex = lightmapIndex - atlasStart;
            const int atlasU = atlasLocalIndex % kLightmapsPerAtlasRow;
            const int atlasV = atlasLocalIndex / kLightmapsPerAtlasRow;
            const int baseX = atlasU * kLightmapEdge;
            const int baseY = atlasV * kLightmapEdge;

            for (int y = 0; y < kLightmapEdge; ++y) {
                for (int x = 0; x < kLightmapEdge; ++x) {
                    const size_t pixelIndex = static_cast<size_t>(baseY + y) * static_cast<size_t>(kLightmapAtlasEdge)
                        + static_cast<size_t>(baseX + x);
                    atlasPixels[pixelIndex] = SampleLmIntensity(lminfo, y, x);
                }
            }

            CLightmap& lightmap = m_lightmaps[static_cast<size_t>(lightmapIndex)];
            lightmap.surface = nullptr;
            lightmap.brightObj[0] = lminfo.sdata[4][4][0];
            lightmap.brightObj[1] = lminfo.sdata[4][4][1];
            lightmap.brightObj[2] = lminfo.sdata[4][4][2];
            lightmap.intensity[0] = SampleLmIntensity(lminfo, 1, 1);
            lightmap.intensity[1] = SampleLmIntensity(lminfo, 1, 5);
            lightmap.intensity[2] = SampleLmIntensity(lminfo, 5, 1);
            lightmap.intensity[3] = SampleLmIntensity(lminfo, 5, 5);

            const float u0 = static_cast<float>(baseX + 1) / static_cast<float>(kLightmapAtlasEdge);
            const float u1 = static_cast<float>(baseX + 7) / static_cast<float>(kLightmapAtlasEdge);
            const float v0 = static_cast<float>(baseY + 1) / static_cast<float>(kLightmapAtlasEdge);
            const float v1 = static_cast<float>(baseY + 7) / static_cast<float>(kLightmapAtlasEdge);
            lightmap.coor[0] = vector2d{ u0, v0 };
            lightmap.coor[1] = vector2d{ u1, v0 };
            lightmap.coor[2] = vector2d{ u0, v1 };
            lightmap.coor[3] = vector2d{ u1, v1 };
        }

        CTexture* atlasTexture = new CTexture();
        if (!atlasTexture) {
            Reset();
            return false;
        }
        char atlasName[64]{};
        std::snprintf(atlasName, sizeof(atlasName), "__lightmap_atlas_%d__", atlasIndex);
        std::strncpy(atlasTexture->m_texName, atlasName, sizeof(atlasTexture->m_texName) - 1);
        atlasTexture->m_texName[sizeof(atlasTexture->m_texName) - 1] = '\0';
        if (!atlasTexture->Create(kLightmapAtlasEdge, kLightmapAtlasEdge, PF_A4R4G4B4, true, kGroundLightmapUpscaleFactor)) {
            delete atlasTexture;
            Reset();
            return false;
        }
        atlasTexture->Update(
            0,
            0,
            kLightmapAtlasEdge,
            kLightmapAtlasEdge,
            atlasPixels.data(),
            false,
            kLightmapAtlasEdge * static_cast<int>(sizeof(unsigned int)));
        m_lmSurfaces.push_back(atlasTexture);
    }

    m_numLmSurfaces = static_cast<int>(m_lmSurfaces.size());
    for (int lightmapIndex = 0; lightmapIndex < m_numLightmaps; ++lightmapIndex) {
        const int atlasIndex = lightmapIndex / kLightmapsPerAtlas;
        if (atlasIndex >= 0 && atlasIndex < m_numLmSurfaces) {
            m_lightmaps[static_cast<size_t>(lightmapIndex)].surface = m_lmSurfaces[static_cast<size_t>(atlasIndex)];
        }
    }

    return true;
}

const CLightmapMgr::CLightmap* CLightmapMgr::GetLightmap(int index) const
{
    if (index < 0 || index >= m_numLightmaps || m_lightmaps.empty()) {
        return nullptr;
    }
    return &m_lightmaps[static_cast<size_t>(index)];
}

SceneGraphNode::SceneGraphNode()
{
    ResetNodeState(*this);
}

SceneGraphNode::~SceneGraphNode()
{
    ClearChildren();
}

void SceneGraphNode::ClearChildren()
{
    for (SceneGraphNode*& child : m_child) {
        delete child;
        child = nullptr;
    }
}

void SceneGraphNode::Build(int level, int maxLevel)
{
    m_center.x = (m_aabb.min.x + m_aabb.max.x) * 0.5f;
    m_center.z = (m_aabb.min.z + m_aabb.max.z) * 0.5f;
    m_center.y = 0.0f;
    m_halfSize = vector3d{
        (m_aabb.max.x - m_aabb.min.x) * 0.5f,
        (m_aabb.max.y - m_aabb.min.y) * 0.5f,
        (m_aabb.max.z - m_aabb.min.z) * 0.5f
    };
    m_needUpdate = 0;

    if (level >= maxLevel) {
        return;
    }

    const struct {
        float minX;
        float maxX;
        float minZ;
        float maxZ;
    } quadrants[4] = {
        { m_aabb.min.x, m_center.x, m_aabb.min.z, m_center.z },
        { m_center.x, m_aabb.max.x, m_aabb.min.z, m_center.z },
        { m_aabb.min.x, m_center.x, m_center.z, m_aabb.max.z },
        { m_center.x, m_aabb.max.x, m_center.z, m_aabb.max.z },
    };

    for (int i = 0; i < 4; ++i) {
        if (!m_child[i]) {
            m_child[i] = new SceneGraphNode();
        }
        SceneGraphNode* child = m_child[i];
        child->m_parent = this;
        child->m_aabb.min = vector3d{ quadrants[i].minX, m_aabb.min.y, quadrants[i].minZ };
        child->m_aabb.max = vector3d{ quadrants[i].maxX, m_aabb.max.y, quadrants[i].maxZ };
        child->Build(level + 1, maxLevel);
    }
}

void SceneGraphNode::InsertGround(C3dGround* ground, int level, int maxLevel)
{
    m_ground = ground;
    if (ground) {
        m_groundArea = ComputeGroundArea(*this, *ground);
    } else {
        SetRect(&m_groundArea, 0, 0, 0, 0);
    }

    if (level >= maxLevel) {
        return;
    }

    for (SceneGraphNode* child : m_child) {
        if (child) {
            child->InsertGround(ground, level + 1, maxLevel);
        }
    }
}

void SceneGraphNode::InsertAttr(C3dAttr* attr, int level, int maxLevel)
{
    m_attr = attr;
    if (attr) {
        m_attrArea = ComputeAttrArea(*this, *attr);
    } else {
        SetRect(&m_attrArea, 0, 0, 0, 0);
    }

    if (level >= maxLevel) {
        return;
    }

    for (SceneGraphNode* child : m_child) {
        if (child) {
            child->InsertAttr(attr, level + 1, maxLevel);
        }
    }
}

void SceneGraphNode::InsertActor(CGameActor* actor, float x, float z)
{
    if (!actor) {
        return;
    }

    for (SceneGraphNode* child : m_child) {
        if (child && ContainsPointXZ(*child, x, z)) {
            child->InsertActor(actor, x, z);
            return;
        }
    }

    if (std::find(m_actorList.begin(), m_actorList.end(), actor) == m_actorList.end()) {
        m_actorList.push_back(actor);
    }
}

bool SceneGraphNode::RemoveActor(CGameActor* actor)
{
    if (!actor) {
        return false;
    }

    const auto it = std::find(m_actorList.begin(), m_actorList.end(), actor);
    if (it != m_actorList.end()) {
        m_actorList.erase(it);
        return true;
    }

    for (SceneGraphNode* child : m_child) {
        if (child && child->RemoveActor(actor)) {
            return true;
        }
    }

    return false;
}

std::vector<CGameActor*>* SceneGraphNode::GetActorList(float x, float z)
{
    return &FindLeaf(x, z)->m_actorList;
}

const std::vector<CGameActor*>* SceneGraphNode::GetActorList(float x, float z) const
{
    return &FindLeaf(x, z)->m_actorList;
}

SceneGraphNode* SceneGraphNode::FindLeaf(float x, float z)
{
    for (SceneGraphNode* child : m_child) {
        if (child && ContainsPointXZ(*child, x, z)) {
            return child->FindLeaf(x, z);
        }
    }
    return this;
}

const SceneGraphNode* SceneGraphNode::FindLeaf(float x, float z) const
{
    for (const SceneGraphNode* child : m_child) {
        if (child && ContainsPointXZ(*child, x, z)) {
            return child->FindLeaf(x, z);
        }
    }
    return this;
}

C3dAttr::C3dAttr()
{
    Reset();
}

C3dAttr::~C3dAttr() = default;

bool C3dAttr::LoadFromBuffer(const char* fName, const unsigned char* buffer, int size)
{
    (void)fName;
    Reset();
    if (!buffer || size < 14 || std::memcmp(buffer, "GRAT", 4) != 0) {
        return false;
    }

    if (buffer[4] != 1 || buffer[5] > 2) {
        return false;
    }

    size_t offset = 6;
    if (!ReadAttrI32(buffer, static_cast<size_t>(size), &offset, &m_width)
        || !ReadAttrI32(buffer, static_cast<size_t>(size), &offset, &m_height)
        || m_width <= 0 || m_height <= 0) {
        return false;
    }

    const size_t cellCount = static_cast<size_t>(m_width) * static_cast<size_t>(m_height);
    const size_t requiredBytes = offset + cellCount * 20u;
    if (requiredBytes > static_cast<size_t>(size)) {
        return false;
    }

    m_cells.resize(cellCount);
    for (size_t i = 0; i < cellCount; ++i) {
        CAttrCell cell{};
        if (!ReadAttrF32(buffer, static_cast<size_t>(size), &offset, &cell.h1)
            || !ReadAttrF32(buffer, static_cast<size_t>(size), &offset, &cell.h2)
            || !ReadAttrF32(buffer, static_cast<size_t>(size), &offset, &cell.h3)
            || !ReadAttrF32(buffer, static_cast<size_t>(size), &offset, &cell.h4)
            || !ReadAttrI32(buffer, static_cast<size_t>(size), &offset, &cell.flag)) {
            return false;
        }
        m_cells[i] = cell;
    }

    return true;
}

CRes* C3dAttr::Clone()
{
    return new C3dAttr();
}

void C3dAttr::Reset()
{
    m_width = 0;
    m_height = 0;
    m_zoom = 5;
    m_cells.clear();
}

float C3dAttr::GetHeight(float x, float z) const
{
    if (m_width <= 0 || m_height <= 0 || m_zoom <= 0 || m_cells.empty()) {
        return 0.0f;
    }

    const float zoom = static_cast<float>(m_zoom);
    const float localX = static_cast<float>(m_width) * zoom * 0.5f + x;
    const float localZ = static_cast<float>(m_height) * zoom * 0.5f + z;
    const int cellX = static_cast<int>(localX / zoom);
    const int cellZ = static_cast<int>(localZ / zoom);
    if (cellX < 0 || cellX >= m_width || cellZ < 0 || cellZ >= m_height) {
        return 0.0f;
    }

    const CAttrCell& cell = m_cells[static_cast<size_t>(cellZ) * static_cast<size_t>(m_width) + static_cast<size_t>(cellX)];
    const float fx = localX - static_cast<float>(cellX) * zoom;
    const float fz = localZ - static_cast<float>(cellZ) * zoom;
    const float left = (cell.h3 - cell.h1) * fz / zoom + cell.h1;
    const float right = (cell.h4 - cell.h2) * fz / zoom + cell.h2;
    return fx * (right - left) / zoom + left;
}

C3dGround::~C3dGround()
{
    m_lightmapMgr.Reset();
}

bool C3dGround::AssignGnd(const CGndRes& gnd, const vector3d& lightDir, const vector3d& diffuseCol, const vector3d& ambientCol)
{
    m_attr = nullptr;
    m_width = gnd.m_width;
    m_height = gnd.m_height;
    m_zoom = gnd.m_zoom;
    m_numSurfaces = gnd.m_numSurface;
    m_isNewVer = gnd.m_newVer ? 1 : 0;
    m_waterLevel = 0.0f;
    m_texAnimCycle = 3;
    m_wavePitch = 50;
    m_waveSpeed = 2;
    m_waterSet = 0;
    m_waveHeight = 1.0f;
    m_waterTex = nullptr;
    m_pBumpMap = nullptr;
    m_waterCnt = 0;
    m_waterOffset = 0;
    m_lastWaterAnimTick = 0;
    m_waterAnimAccumulator = 0;
    m_waterType = 0;
    m_waterAnimSpeed = 3;
    m_lightDir = lightDir;
    m_diffuseCol = diffuseCol;
    m_ambientCol = ambientCol;
    m_textureNames = gnd.m_texNameTable;
    m_surfaces.clear();
    m_cells.clear();
    m_lightmapMgr.Reset();

    if (m_width <= 0 || m_height <= 0) {
        return false;
    }

    const size_t cellCount = static_cast<size_t>(m_width) * static_cast<size_t>(m_height);
    m_cells.resize(cellCount);
    for (int y = 0; y < m_height; ++y) {
        for (int x = 0; x < m_width; ++x) {
            const GndCellFmt17* srcCell = gnd.GetCell(x, y);
            if (!srcCell) {
                continue;
            }

            CGroundCell& dstCell = m_cells[static_cast<size_t>(y) * static_cast<size_t>(m_width) + static_cast<size_t>(x)];
            for (int i = 0; i < 4; ++i) {
                dstCell.h[i] = srcCell->height[i];
            }
            dstCell.topSurfaceId = srcCell->topSurfaceId;
            dstCell.frontSurfaceId = srcCell->frontSurfaceId;
            dstCell.rightSurfaceId = srcCell->rightSurfaceId;

            const float x0 = GroundCoordX(x, m_width, m_zoom);
            const float x1 = GroundCoordX(x + 1, m_width, m_zoom);
            const float z0 = GroundCoordZ(y, m_height, m_zoom);
            const float z1 = GroundCoordZ(y + 1, m_height, m_zoom);

            dstCell.watervert[0] = vector3d{ x0, 0.0f, z0 };
            dstCell.watervert[1] = vector3d{ x1, 0.0f, z0 };
            dstCell.watervert[2] = vector3d{ x0, 0.0f, z1 };
            dstCell.watervert[3] = vector3d{ x1, 0.0f, z1 };
        }
    }

    m_surfaces.resize(static_cast<size_t>(m_numSurfaces));
    for (int surfaceIndex = 0; surfaceIndex < m_numSurfaces; ++surfaceIndex) {
        const GndSurfaceFmt* srcSurface = gnd.GetSurface(surfaceIndex);
        if (!srcSurface) {
            continue;
        }

        CGroundSurface& dstSurface = m_surfaces[static_cast<size_t>(surfaceIndex)];
        dstSurface.textureId = srcSurface->textureId;
        dstSurface.lightmapId = srcSurface->lightmapId;
        dstSurface.color = srcSurface->color;
        dstSurface.tex = nullptr;
        dstSurface.lmtex = nullptr;
        if (srcSurface->textureId >= 0 && srcSurface->textureId < static_cast<int>(m_textureNames.size())) {
            dstSurface.tex = g_texMgr.GetTexture(m_textureNames[static_cast<size_t>(srcSurface->textureId)].c_str(), false);
        }

        const vector2d uvScale = ComputeGroundUvScale(dstSurface.tex);

        for (int i = 0; i < 4; ++i) {
            dstSurface.lmuv[i] = vector2d{ 0.0f, 0.0f };
        }

        for (int vertexIndex = 0; vertexIndex < 4; ++vertexIndex) {
            dstSurface.vertex[vertexIndex].uv.x = srcSurface->u[vertexIndex] * uvScale.x;
            dstSurface.vertex[vertexIndex].uv.y = srcSurface->v[vertexIndex] * uvScale.y;
        }
    }

    if (!m_lightmapMgr.Create(gnd)) {
        return false;
    }

    for (CGroundSurface& surface : m_surfaces) {
        const CLightmapMgr::CLightmap* lightmap = m_lightmapMgr.GetLightmap(surface.lightmapId);
        if (!lightmap) {
            continue;
        }
        surface.lmtex = lightmap->surface;
        for (int vertexIndex = 0; vertexIndex < 4; ++vertexIndex) {
            surface.lmuv[vertexIndex] = lightmap->coor[vertexIndex];
        }
    }

    static bool loggedGroundTexturePointers = false;
    if (!loggedGroundTexturePointers) {
        loggedGroundTexturePointers = true;
        int validTextureCount = 0;
        int dummyTextureCount = 0;
        int nullTextureCount = 0;
        int lightmapTextureCount = 0;
        for (const CGroundSurface& surface : m_surfaces) {
            if (!surface.tex) {
                ++nullTextureCount;
            } else if (surface.tex == &CTexMgr::s_dummy_texture) {
                ++dummyTextureCount;
            } else {
                ++validTextureCount;
            }

            if (surface.lmtex) {
                ++lightmapTextureCount;
            }
        }

        if constexpr (kLogGnd) {
            DbgLog("[GND] surface-textures valid=%d dummy=%d null=%d lm=%d dummyPtr=%p\n",
                validTextureCount,
                dummyTextureCount,
                nullTextureCount,
                lightmapTextureCount,
                static_cast<void*>(&CTexMgr::s_dummy_texture));
        }

        const int sampleCount = (std::min)(m_numSurfaces, 12);
        for (int i = 0; i < sampleCount; ++i) {
            const CGroundSurface& surface = m_surfaces[static_cast<size_t>(i)];
            if constexpr (kLogGnd) {
                DbgLog("[GND] surface[%d] textureId=%d tex=%p pdds=%p lmId=%d lmTex=%p\n",
                    i,
                    surface.textureId,
                    static_cast<void*>(surface.tex),
                    surface.tex ? static_cast<void*>(surface.tex->m_pddsSurface) : nullptr,
                    surface.lightmapId,
                    static_cast<void*>(surface.lmtex));
            }
        }

        int loggedMissingTerrainNames = 0;
        for (const CGroundSurface& surface : m_surfaces) {
            if (surface.tex != &CTexMgr::s_dummy_texture) {
                continue;
            }
            if (surface.textureId < 0 || surface.textureId >= static_cast<int>(m_textureNames.size())) {
                continue;
            }

            DbgLog("[GND] unresolved terrain texture id=%d name='%s'\n",
                surface.textureId,
                m_textureNames[static_cast<size_t>(surface.textureId)].c_str());
            ++loggedMissingTerrainNames;
            if (loggedMissingTerrainNames >= 12) {
                break;
            }
        }
    }

    // Each GND top-surface color belongs to its (x, y) grid vertex. Adjacent
    // cells must use that same color at their shared corners, even when they
    // reference different surfaces. Extend the last row/column at map edges.
    auto getVertexColor = [&](int x, int y) -> u32 {
        const CGroundCell* cell = GetCell((std::min)(x, m_width - 1), (std::min)(y, m_height - 1));
        const CGroundSurface* surface = cell ? GetSurface(cell->topSurfaceId) : nullptr;
        return surface ? MakeGroundVertexColor(surface->color) : 0xFFFFFFFFu;
    };

    for (int y = 0; y < m_height; ++y) {
        for (int x = 0; x < m_width; ++x) {
            CGroundCell& cell = m_cells[static_cast<size_t>(y) * static_cast<size_t>(m_width) + static_cast<size_t>(x)];
            cell.vertexColor[0] = getVertexColor(x, y);
            cell.vertexColor[1] = getVertexColor(x + 1, y);
            cell.vertexColor[2] = getVertexColor(x, y + 1);
            cell.vertexColor[3] = getVertexColor(x + 1, y + 1);
            if (cell.topSurfaceId < 0 || cell.topSurfaceId >= m_numSurfaces) {
                continue;
            }

            CGroundSurface& surface = m_surfaces[static_cast<size_t>(cell.topSurfaceId)];
            const float x0 = GroundCoordX(x, m_width, m_zoom);
            const float x1 = GroundCoordX(x + 1, m_width, m_zoom);
            const float z0 = GroundCoordZ(y, m_height, m_zoom);
            const float z1 = GroundCoordZ(y + 1, m_height, m_zoom);

            surface.vertex[0].wvert = vector3d{ x0, cell.h[0], z0 };
            surface.vertex[1].wvert = vector3d{ x1, cell.h[1], z0 };
            surface.vertex[2].wvert = vector3d{ x0, cell.h[2], z1 };
            surface.vertex[3].wvert = vector3d{ x1, cell.h[3], z1 };
        }
    }

    static bool loggedTextureUsage = false;
    if (!loggedTextureUsage) {
        loggedTextureUsage = true;

        if constexpr (kLogGnd) {
            DbgLog("[GND] texture-count=%d surface-count=%d cell-count=%d\n",
                static_cast<int>(m_textureNames.size()),
                m_numSurfaces,
                m_width * m_height);
        }

        const int textureNameLogCount = (std::min)(static_cast<int>(m_textureNames.size()), 12);
        for (int i = 0; i < textureNameLogCount; ++i) {
            if constexpr (kLogGnd) {
                DbgLog("[GND] texture[%d]='%s'\n", i, m_textureNames[static_cast<size_t>(i)].c_str());
            }
        }

        std::vector<int> usedTextureIds;
        std::vector<unsigned char> usedFlags(m_textureNames.size(), 0);
        for (const CGroundCell& cell : m_cells) {
            if (cell.topSurfaceId < 0 || cell.topSurfaceId >= m_numSurfaces) {
                continue;
            }

            const CGroundSurface& surface = m_surfaces[static_cast<size_t>(cell.topSurfaceId)];
            if (surface.textureId < 0 || surface.textureId >= static_cast<int>(usedFlags.size())) {
                continue;
            }

            if (!usedFlags[static_cast<size_t>(surface.textureId)]) {
                usedFlags[static_cast<size_t>(surface.textureId)] = 1;
                usedTextureIds.push_back(surface.textureId);
            }
        }

        if constexpr (kLogGnd) {
            DbgLog("[GND] unique-top-texture-ids=%d\n", static_cast<int>(usedTextureIds.size()));
        }
        const int usedTextureLogCount = (std::min)(static_cast<int>(usedTextureIds.size()), 12);
        for (int i = 0; i < usedTextureLogCount; ++i) {
            const int textureId = usedTextureIds[static_cast<size_t>(i)];
            const char* textureName = (textureId >= 0 && textureId < static_cast<int>(m_textureNames.size()))
                ? m_textureNames[static_cast<size_t>(textureId)].c_str()
                : "(out-of-range)";
            if constexpr (kLogGnd) {
                DbgLog("[GND] used-top-texture[%d]=id:%d name='%s'\n", i, textureId, textureName);
            }
        }
    }

    return true;
}

void C3dGround::SetWaterInfo(float waterLevel, int waterType, int waterAnimSpeed, int wavePitch, int waveSpeed, float waveHeight)
{
    m_waterLevel = waterLevel;
    m_texAnimCycle = (std::max)(1, waterAnimSpeed);
    m_wavePitch = wavePitch;
    m_waveHeight = waveHeight;
    m_waveSpeed = waveSpeed % 360;
    m_waterSet = waterType;
    m_waterType = waterType;
    m_waterAnimSpeed = waterAnimSpeed;
    m_waterTex = nullptr;
    m_waterCnt = 0;
    m_waterOffset = 0;
    m_lastWaterAnimTick = 0;
    m_waterAnimAccumulator = 0;
}

const CGroundCell* C3dGround::GetCell(int x, int y) const
{
    if (x < 0 || y < 0 || x >= m_width || y >= m_height || m_cells.empty()) {
        return nullptr;
    }
    return &m_cells[static_cast<size_t>(y) * static_cast<size_t>(m_width) + static_cast<size_t>(x)];
}

const CGroundSurface* C3dGround::GetSurface(int index) const
{
    if (index < 0 || index >= m_numSurfaces || m_surfaces.empty()) {
        return nullptr;
    }
    return &m_surfaces[static_cast<size_t>(index)];
}

void C3dGround::RenderAttrTile(const matrix& viewMatrix, int attrX, int attrY, u32 color) const
{
    if (!m_attr) {
        return;
    }

    if (attrX < 0 || attrY < 0 || attrX >= m_attr->m_width || attrY >= m_attr->m_height) {
        return;
    }

    const CGroundCell* groundCell = GetCell(attrX / 2, attrY / 2);
    if (!groundCell || groundCell->topSurfaceId < 0) {
        return;
    }

    const CGroundSurface* topSurface = GetSurface(groundCell->topSurfaceId);
    if (!topSurface) {
        return;
    }

    const CAttrCell& attrCell = m_attr->m_cells[static_cast<size_t>(attrY) * static_cast<size_t>(m_attr->m_width) + static_cast<size_t>(attrX)];
    vector3d worldVerts[4] = {
        topSurface->vertex[0].wvert,
        topSurface->vertex[1].wvert,
        topSurface->vertex[2].wvert,
        topSurface->vertex[3].wvert,
    };

    worldVerts[0].y = attrCell.h1;
    worldVerts[1].y = attrCell.h2;
    worldVerts[2].y = attrCell.h3;
    worldVerts[3].y = attrCell.h4;

    const float leftX = worldVerts[0].x;
    const float rightX = worldVerts[1].x;
    const float topZ = worldVerts[0].z;
    const float bottomZ = worldVerts[2].z;
    for (int i = 0; i < 4; ++i) {
        if (attrX & 1) {
            if (worldVerts[i].x < rightX) {
                worldVerts[i].x = (rightX - worldVerts[i].x) * 0.5f + worldVerts[i].x;
            }
        } else if (worldVerts[i].x > leftX) {
            worldVerts[i].x = worldVerts[i].x - (worldVerts[i].x - leftX) * 0.5f;
        }

        if (attrY & 1) {
            if (worldVerts[i].z < bottomZ) {
                worldVerts[i].z = (bottomZ - worldVerts[i].z) * 0.5f + worldVerts[i].z;
            }
        } else if (worldVerts[i].z > topZ) {
            worldVerts[i].z = worldVerts[i].z - (worldVerts[i].z - topZ) * 0.5f;
        }
    }

    RPFace* face = g_renderer.BorrowNullRP();
    face->primType = D3DPT_TRIANGLESTRIP;
    face->verts = face->m_verts;
    face->numVerts = 4;
    face->indices = nullptr;
    face->numIndices = 0;
    face->tex = nullptr;
    face->mtPreset = 0;
    face->cullMode = D3DCULL_NONE;
    face->srcAlphaMode = D3DBLEND_SRCALPHA;
    face->destAlphaMode = D3DBLEND_INVSRCALPHA;
    face->alphaSortKey = 0.0f;

    tlvertex3d* verts = face->m_verts;
    for (int i = 0; i < 4; ++i) {
        if (!ProjectPoint(g_renderer, viewMatrix, worldVerts[i], &verts[i])) {
            return;
        }
        verts[i].z = (std::max)(0.0f, verts[i].z - kAttrTileDepthBias);
        verts[i].color = color;
        verts[i].specular = 0xFF000000u;
    }

    static const char* kGridTextureCandidates[] = {
        "grid.tga",
        "texture\\grid.tga",
        "data\\texture\\grid.tga",
        "effect\\grid.tga",
        nullptr
    };

    CTexture* gridTexture = nullptr;
    for (int i = 0; kGridTextureCandidates[i] != nullptr; ++i) {
        CTexture* candidate = g_texMgr.GetTexture(kGridTextureCandidates[i], false);
        if (candidate && candidate != &CTexMgr::s_dummy_texture) {
            gridTexture = candidate;
            break;
        }
    }
    if (!gridTexture) {
        return;
    }

    const float uAdjust = gridTexture->m_w > 0 ? static_cast<float>(gridTexture->m_surfaceUpdateWidth > 0 ? gridTexture->m_surfaceUpdateWidth : gridTexture->m_w) / static_cast<float>(gridTexture->m_w) : 1.0f;
    const float vAdjust = gridTexture->m_h > 0 ? static_cast<float>(gridTexture->m_surfaceUpdateHeight > 0 ? gridTexture->m_surfaceUpdateHeight : gridTexture->m_h) / static_cast<float>(gridTexture->m_h) : 1.0f;
    static const vector2d kUvAll[4] = {
        { 0.0f, 0.0f },
        { 1.0f, 0.0f },
        { 0.0f, 1.0f },
        { 1.0f, 1.0f },
    };
    for (int i = 0; i < 4; ++i) {
        verts[i].tu = uAdjust * kUvAll[i].x;
        verts[i].tv = vAdjust * kUvAll[i].y;
    }

    face->tex = gridTexture;
    g_renderer.AddRP(face, 1);
}

void C3dGround::FlushGround(const matrix& viewMatrix)
{
    if (m_width <= 0 || m_height <= 0 || m_cells.empty()) {
        return;
    }

    UpdateGroundWater(*this);

    int minTileX = 0;
    int maxTileX = m_width - 1;
    int minTileY = 0;
    int maxTileY = m_height - 1;

    int focusTileX = -1;
    int focusTileY = -1;
    if (g_world.m_player) {
        focusTileX = GroundTileFromWorldX(g_world.m_player->m_pos.x, m_width, m_zoom);
        focusTileY = GroundTileFromWorldZ(g_world.m_player->m_pos.z, m_height, m_zoom);
    } else if (g_session.m_playerPosX >= 0 && g_session.m_playerPosY >= 0) {
        focusTileX = g_session.m_playerPosX;
        focusTileY = g_session.m_playerPosY;
    }

    if (focusTileX >= 0 && focusTileY >= 0) {
        const float zoom = (std::max)(1.0f, m_zoom);
        const int halfSpanX = (std::max)(24,
            static_cast<int>(std::ceil(static_cast<float>(g_renderer.m_width) / (zoom * kGroundCullWidthFactor))) + kGroundCullMarginTiles);
        const int halfSpanY = (std::max)(24,
            static_cast<int>(std::ceil(static_cast<float>(g_renderer.m_height) / (zoom * kGroundCullHeightFactor))) + kGroundCullMarginTiles);
        minTileX = (std::max)(0, focusTileX - halfSpanX);
        maxTileX = (std::min)(m_width - 1, focusTileX + halfSpanX);
        minTileY = (std::max)(0, focusTileY - halfSpanY);
        maxTileY = (std::min)(m_height - 1, focusTileY + halfSpanY);
    }

    const int scanWidth = (std::max)(0, maxTileX - minTileX + 1);
    const int scanHeight = (std::max)(0, maxTileY - minTileY + 1);
    g_renderer.m_vertBuffer.reserve(g_renderer.m_vertBuffer.size() + static_cast<size_t>(scanWidth) * static_cast<size_t>(scanHeight) * 4u);

    int totalCells = 0;
    int missingSurface = 0;
    int submittedFaces = 0;
    int texturedFaces = 0;
    int clippedFaces = 0;
    int offscreenFaces = 0;
    int viewportFaces = 0;
    int oversizedFaces = 0;
    int submittedTopFaces = 0;
    int submittedFrontFaces = 0;
    int submittedRightFaces = 0;
    std::vector<unsigned char> viewportTextureFlags(m_textureNames.size(), 0);
    std::vector<int> viewportTextureIds;
    bool capturedSample = false;
    tlvertex3d sampleVerts[4]{};
    const CGroundSurface* sampleSurfaceInfo = nullptr;
    static bool loggedSubmittedGroundTexture = false;
    const vector3d groundEnvDiff = ComputeGroundEnvDiff(m_ambientCol, m_diffuseCol);

    auto submitSurface = [&](const CGroundSurface* surface, const vector3d (&worldVerts)[4], const u32 (&vertexColors)[4], int* submittedCounter) {
        if (!surface) {
            ++missingSurface;
            return;
        }

        CTexture* diffuseTexture = surface->tex;
        if (kDebugGroundTestTexture) {
            diffuseTexture = GetDebugGroundTestTexture();
        }

        const bool useLightmap = kUseGroundLightmaps && !kDebugGroundFlatColors && surface->lmtex != nullptr;
        RPLmQuadFace* lmFace = useLightmap ? g_renderer.BorrowLmQuadRP() : nullptr;
        RPFace* face = useLightmap ? nullptr : g_renderer.BorrowNullRP();
        tlvertex3d* verts = nullptr;
        lmtlvertex3d* lmVerts = nullptr;
        if (useLightmap) {
            lmVerts = lmFace->m_lmverts;
            lmFace->lmverts = lmFace->m_lmverts;
        } else {
            verts = g_renderer.BorrowVerts(4);
        }
        bool visible = true;
        const vector3d surfaceNormal = NormalizeVec3(CrossVec3(
            SubtractVec3(worldVerts[1], worldVerts[0]),
            SubtractVec3(worldVerts[2], worldVerts[0])));
        (void)surfaceNormal;
        for (int i = 0; i < 4; ++i) {
            tlvertex3d projected{};
            if (!ProjectPoint(g_renderer, viewMatrix, worldVerts[i], &projected)) {
                visible = false;
                break;
            }

            tlvertex3d* dstVert = useLightmap ? &lmVerts[i].vert : &verts[i];
            *dstVert = projected;

            if (kDebugGroundFlatColors) {
                dstVert->color = DebugGroundColor(surface->textureId);
            } else {
                dstVert->color = MakeGroundVertexColor(vertexColors[i], groundEnvDiff);
            }
            if (kDebugGroundCanonicalUvs || kDebugGroundTestTexture) {
                static const float kCanonicalU[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
                static const float kCanonicalV[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
                dstVert->tu = kCanonicalU[i];
                dstVert->tv = kCanonicalV[i];
            } else {
                dstVert->tu = surface->vertex[i].uv.x;
                dstVert->tv = surface->vertex[i].uv.y;
            }

            if (useLightmap) {
                lmVerts[i].tu2 = surface->lmuv[i].x;
                lmVerts[i].tv2 = surface->lmuv[i].y;
            }
        }

        if (!visible) {
            ++clippedFaces;
            return;
        }

        ++submittedFaces;
        if (submittedCounter) {
            ++(*submittedCounter);
        }

        const tlvertex3d* boundsVerts = useLightmap ? &lmVerts[0].vert : verts;
        float minX = boundsVerts[0].x;
        float maxX = boundsVerts[0].x;
        float minY = boundsVerts[0].y;
        float maxY = boundsVerts[0].y;
        for (int i = 1; i < 4; ++i) {
            minX = (std::min)(minX, boundsVerts[i].x);
            maxX = (std::max)(maxX, boundsVerts[i].x);
            minY = (std::min)(minY, boundsVerts[i].y);
            maxY = (std::max)(maxY, boundsVerts[i].y);
        }

        const float faceWidth = maxX - minX;
        const float faceHeight = maxY - minY;
        if (faceWidth > static_cast<float>(g_renderer.m_width) * 2.0f
            || faceHeight > static_cast<float>(g_renderer.m_height) * 2.0f) {
            ++oversizedFaces;
            if (kRejectOversizedGroundFaces) {
                return;
            }
        }

        const bool intersectsViewport = maxX >= 0.0f
            && minX <= static_cast<float>(g_renderer.m_width)
            && maxY >= 0.0f
            && minY <= static_cast<float>(g_renderer.m_height);
        if (!intersectsViewport) {
            ++offscreenFaces;
            return;
        }

        ++viewportFaces;
        if (surface->textureId >= 0 && surface->textureId < static_cast<int>(viewportTextureFlags.size())
            && !viewportTextureFlags[static_cast<size_t>(surface->textureId)]) {
            viewportTextureFlags[static_cast<size_t>(surface->textureId)] = 1;
            viewportTextureIds.push_back(surface->textureId);
        }

        if (!capturedSample) {
            capturedSample = true;
            sampleSurfaceInfo = surface;
            for (int i = 0; i < 4; ++i) {
                sampleVerts[i] = boundsVerts[i];
            }
            if constexpr (kLogGround) if (!loggedSubmittedGroundTexture) {
                loggedSubmittedGroundTexture = true;
                DbgLog("[Ground] sample-submit textureId=%d tex=%p pdds=%p dummy=%d lm=%d lmTex=%p useLightmap=%d color=%08X\n",
                    surface->textureId,
                    static_cast<void*>(diffuseTexture),
                    diffuseTexture ? static_cast<void*>(diffuseTexture->m_pddsSurface) : nullptr,
                    diffuseTexture == &CTexMgr::s_dummy_texture ? 1 : 0,
                    surface->lightmapId,
                    static_cast<void*>(surface->lmtex),
                    useLightmap ? 1 : 0,
                    surface->color);
            }
        }

        if (useLightmap) {
            lmFace->primType = D3DPT_TRIANGLESTRIP;
            lmFace->numVerts = 4;
            lmFace->indices = nullptr;
            lmFace->numIndices = 0;
            lmFace->tex = diffuseTexture == &CTexMgr::s_dummy_texture ? nullptr : diffuseTexture;
            lmFace->tex2 = surface->lmtex;
            if (lmFace->tex) {
                ++texturedFaces;
            }
            g_renderer.AddLmRP(reinterpret_cast<RPLmFace*>(lmFace), 0x800);
        } else {
            face->primType = D3DPT_TRIANGLESTRIP;
            face->verts = verts;
            face->numVerts = 4;
            face->indices = nullptr;
            face->numIndices = 0;
            face->tex = kDebugGroundFlatColors ? nullptr : (diffuseTexture == &CTexMgr::s_dummy_texture ? nullptr : diffuseTexture);
            if (face->tex) {
                ++texturedFaces;
            }
            face->mtPreset = kDebugGroundFlatColors ? 2 : 0;
            face->srcAlphaMode = D3DBLEND_ONE;
            face->destAlphaMode = D3DBLEND_ZERO;
            g_renderer.AddRP(face, 0x800);
        }
    };

    for (int y = minTileY; y <= maxTileY; ++y) {
        for (int x = minTileX; x <= maxTileX; ++x) {
            ++totalCells;
            const CGroundCell* cell = GetCell(x, y);
            if (!cell || cell->topSurfaceId < 0) {
                ++missingSurface;
                continue;
            }

            const CGroundSurface* surface = GetSurface(cell->topSurfaceId);
            if (!surface) {
                ++missingSurface;
                continue;
            }

            const float x0 = GroundCoordX(x, m_width, m_zoom);
            const float x1 = GroundCoordX(x + 1, m_width, m_zoom);
            const float z0 = GroundCoordZ(y, m_height, m_zoom);
            const float z1 = GroundCoordZ(y + 1, m_height, m_zoom);

            float minHeight = (std::min)((std::min)(cell->h[0], cell->h[1]), (std::min)(cell->h[2], cell->h[3]));
            float maxHeight = (std::max)((std::max)(cell->h[0], cell->h[1]), (std::max)(cell->h[2], cell->h[3]));
            if (cell->frontSurfaceId >= 0 && y < m_height - 1) {
                if (const CGroundCell* frontNeighbor = GetCell(x, y + 1)) {
                    minHeight = (std::min)(minHeight, (std::min)(frontNeighbor->h[0], frontNeighbor->h[1]));
                    maxHeight = (std::max)(maxHeight, (std::max)(frontNeighbor->h[0], frontNeighbor->h[1]));
                }
            }
            if (cell->rightSurfaceId >= 0 && x < m_width - 1) {
                if (const CGroundCell* rightNeighbor = GetCell(x + 1, y)) {
                    minHeight = (std::min)(minHeight, (std::min)(rightNeighbor->h[0], rightNeighbor->h[2]));
                    maxHeight = (std::max)(maxHeight, (std::max)(rightNeighbor->h[0], rightNeighbor->h[2]));
                }
            }

            const vector3d tileCullCenter{
                (x0 + x1) * 0.5f,
                (minHeight + maxHeight) * 0.5f,
                (z0 + z1) * 0.5f,
            };
            const float tileHalfWidth = std::fabs(x1 - x0) * 0.5f;
            const float tileHalfDepth = std::fabs(z1 - z0) * 0.5f;
            const float tileHalfHeight = (maxHeight - minHeight) * 0.5f;
            const float tileCullRadius = std::sqrt(
                tileHalfWidth * tileHalfWidth
                + tileHalfDepth * tileHalfDepth
                + tileHalfHeight * tileHalfHeight);
            if (!IsWorldSphereVisible(tileCullCenter, tileCullRadius, viewMatrix)) {
                continue;
            }

            const vector3d topVerts[4] = {
                vector3d{ x0, cell->h[0], z0 },
                vector3d{ x1, cell->h[1], z0 },
                vector3d{ x0, cell->h[2], z1 },
                vector3d{ x1, cell->h[3], z1 },
            };
            SubmitWaterQuad(*this, viewMatrix, x, y, *cell);
            submitSurface(surface, topVerts, cell->vertexColor, &submittedTopFaces);

            if (kSubmitGroundSideFaces && cell->frontSurfaceId >= 0 && y < m_height - 1) {
                const CGroundCell* frontNeighbor = GetCell(x, y + 1);
                const float frontH0 = frontNeighbor ? frontNeighbor->h[0] : cell->h[2];
                const float frontH1 = frontNeighbor ? frontNeighbor->h[1] : cell->h[3];
                const vector3d frontVerts[4] = {
                    vector3d{ x0, cell->h[2], z1 },
                    vector3d{ x1, cell->h[3], z1 },
                    vector3d{ x0, frontH0, z1 },
                    vector3d{ x1, frontH1, z1 },
                };
                const u32 frontColors[4] = {
                    cell->vertexColor[2], cell->vertexColor[3],
                    cell->vertexColor[2], cell->vertexColor[3],
                };
                submitSurface(GetSurface(cell->frontSurfaceId), frontVerts, frontColors, &submittedFrontFaces);
            }

            if (kSubmitGroundSideFaces && cell->rightSurfaceId >= 0 && x < m_width - 1) {
                const CGroundCell* rightNeighbor = GetCell(x + 1, y);
                const float rightH0 = rightNeighbor ? rightNeighbor->h[0] : cell->h[1];
                const float rightH2 = rightNeighbor ? rightNeighbor->h[2] : cell->h[3];
                const vector3d rightVerts[4] = {
                    vector3d{ x1, cell->h[3], z1 },
                    vector3d{ x1, cell->h[1], z0 },
                    vector3d{ x1, rightH2, z1 },
                    vector3d{ x1, rightH0, z0 },
                };
                const u32 rightColors[4] = {
                    cell->vertexColor[3], cell->vertexColor[1],
                    cell->vertexColor[3], cell->vertexColor[1],
                };
                submitSurface(GetSurface(cell->rightSurfaceId), rightVerts, rightColors, &submittedRightFaces);
            }
        }
    }

    static bool loggedGroundStats = false;
    if constexpr (kLogGround) if (!loggedGroundStats) {
        loggedGroundStats = true;
        DbgLog("[Ground] tiles=%d missing=%d clipped=%d offscreen=%d oversized=%d submitted=%d textured=%d top=%d front=%d right=%d size=%dx%d zoom=%.2f screen=%dx%d hpc=%.2f vpc=%.2f\n",
            totalCells,
            missingSurface,
            clippedFaces,
            offscreenFaces,
            oversizedFaces,
            submittedFaces,
            texturedFaces,
            submittedTopFaces,
            submittedFrontFaces,
            submittedRightFaces,
            m_width,
            m_height,
            m_zoom,
            g_renderer.m_width,
            g_renderer.m_height,
            g_renderer.m_hpc,
            g_renderer.m_vpc);
        DbgLog("[Ground] viewport-intersecting faces=%d\n", viewportFaces);
        DbgLog("[Ground] viewport-texture-ids=%d\n", static_cast<int>(viewportTextureIds.size()));
        const int viewportTextureLogCount = (std::min)(static_cast<int>(viewportTextureIds.size()), 12);
        for (int i = 0; i < viewportTextureLogCount; ++i) {
            const int textureId = viewportTextureIds[static_cast<size_t>(i)];
            const char* textureName = (textureId >= 0 && textureId < static_cast<int>(m_textureNames.size()))
                ? m_textureNames[static_cast<size_t>(textureId)].c_str()
                : "(out-of-range)";
            DbgLog("[Ground] viewport-texture[%d]=id:%d name='%s'\n", i, textureId, textureName);
        }

        if (g_world.m_player) {
            const int playerGroundX = GroundTileFromWorldX(g_world.m_player->m_pos.x, m_width, m_zoom);
            const int playerGroundY = GroundTileFromWorldZ(g_world.m_player->m_pos.z, m_height, m_zoom);
            DbgLog("[Ground] player-ground-cell=(%d,%d) player-world=(%.2f,%.2f,%.2f)\n",
                playerGroundX,
                playerGroundY,
                g_world.m_player->m_pos.x,
                g_world.m_player->m_pos.y,
                g_world.m_player->m_pos.z);

            tlvertex3d projectedPlayer{};
            if (ProjectPoint(g_renderer, viewMatrix, g_world.m_player->m_pos, &projectedPlayer)) {
                DbgLog("[Ground] player-projected=(%.1f,%.1f,z=%.3f,oow=%.6f)\n",
                    projectedPlayer.x,
                    projectedPlayer.y,
                    projectedPlayer.z,
                    projectedPlayer.oow);
            } else {
                DbgLog("[Ground] player-projected=clipped\n");
            }

            for (int sampleY = playerGroundY - 2; sampleY <= playerGroundY + 2; ++sampleY) {
                for (int sampleX = playerGroundX - 2; sampleX <= playerGroundX + 2; ++sampleX) {
                    const CGroundCell* sampleCell = GetCell(sampleX, sampleY);
                    if (!sampleCell || sampleCell->topSurfaceId < 0 || sampleCell->topSurfaceId >= m_numSurfaces) {
                        continue;
                    }

                    const CGroundSurface* sampleSurface = GetSurface(sampleCell->topSurfaceId);
                    if (!sampleSurface) {
                        continue;
                    }

                    const int textureId = sampleSurface->textureId;
                    const char* textureName = (textureId >= 0 && textureId < static_cast<int>(m_textureNames.size()))
                        ? m_textureNames[static_cast<size_t>(textureId)].c_str()
                        : "(out-of-range)";
                    DbgLog("[Ground] nearby-cell=(%d,%d) topSurface=%d textureId=%d name='%s'\n",
                        sampleX,
                        sampleY,
                        sampleCell->topSurfaceId,
                        textureId,
                        textureName);

                    const CTexture* sampleTexture = sampleSurface->tex;
                    const unsigned int texWidth = sampleTexture ? sampleTexture->m_w : 0;
                    const unsigned int texHeight = sampleTexture ? sampleTexture->m_h : 0;
                    const unsigned int updateWidth = sampleTexture ? sampleTexture->m_updateWidth : 0;
                    const unsigned int updateHeight = sampleTexture ? sampleTexture->m_updateHeight : 0;
                    DbgLog("[Ground] nearby-cell-uv=(%d,%d) texSize=%ux%u update=%ux%u uv=((%.6f,%.6f),(%.6f,%.6f),(%.6f,%.6f),(%.6f,%.6f))\n",
                        sampleX,
                        sampleY,
                        texWidth,
                        texHeight,
                        updateWidth,
                        updateHeight,
                        sampleSurface->vertex[0].uv.x, sampleSurface->vertex[0].uv.y,
                        sampleSurface->vertex[1].uv.x, sampleSurface->vertex[1].uv.y,
                        sampleSurface->vertex[2].uv.x, sampleSurface->vertex[2].uv.y,
                        sampleSurface->vertex[3].uv.x, sampleSurface->vertex[3].uv.y);
                }
            }
        } else {
            DbgLog("[Ground] player-ground-cell unavailable session-cell=(%d,%d)\n", g_session.m_playerPosX, g_session.m_playerPosY);
        }

        if (capturedSample) {
            DbgLog("[Ground] sample quad screen verts: (%.1f,%.1f,z=%.3f,oow=%.6f) (%.1f,%.1f,z=%.3f,oow=%.6f) (%.1f,%.1f,z=%.3f,oow=%.6f) (%.1f,%.1f,z=%.3f,oow=%.6f)\n",
                sampleVerts[0].x, sampleVerts[0].y, sampleVerts[0].z, sampleVerts[0].oow,
                sampleVerts[1].x, sampleVerts[1].y, sampleVerts[1].z, sampleVerts[1].oow,
                sampleVerts[2].x, sampleVerts[2].y, sampleVerts[2].z, sampleVerts[2].oow,
                sampleVerts[3].x, sampleVerts[3].y, sampleVerts[3].z, sampleVerts[3].oow);
            if (sampleSurfaceInfo) {
                const CTexture* sampleTexture = sampleSurfaceInfo->tex;
                const unsigned int texWidth = sampleTexture ? sampleTexture->m_w : 0;
                const unsigned int texHeight = sampleTexture ? sampleTexture->m_h : 0;
                const unsigned int updateWidth = sampleTexture ? sampleTexture->m_updateWidth : 0;
                const unsigned int updateHeight = sampleTexture ? sampleTexture->m_updateHeight : 0;
                DbgLog("[Ground] sample quad uv texSize=%ux%u update=%ux%u uv=((%.6f,%.6f),(%.6f,%.6f),(%.6f,%.6f),(%.6f,%.6f))\n",
                    texWidth,
                    texHeight,
                    updateWidth,
                    updateHeight,
                    sampleSurfaceInfo->vertex[0].uv.x, sampleSurfaceInfo->vertex[0].uv.y,
                    sampleSurfaceInfo->vertex[1].uv.x, sampleSurfaceInfo->vertex[1].uv.y,
                    sampleSurfaceInfo->vertex[2].uv.x, sampleSurfaceInfo->vertex[2].uv.y,
                    sampleSurfaceInfo->vertex[3].uv.x, sampleSurfaceInfo->vertex[3].uv.y);
            }
        }
    }
}

CWorld::CWorld() 
    : m_curMode(nullptr), m_ground(nullptr), m_player(nullptr), m_attr(nullptr)
    , m_bgObjCount(0), m_bgObjThread(0), m_isPKZone(0), m_isSiegeMode(0)
    , m_isBattleFieldMode(0), m_isEventPVPMode(0)
    , m_bgLightDir{ 0.0f, 1.0f, 0.0f }, m_bgDiffuseCol{ 1.0f, 1.0f, 1.0f }, m_bgAmbientCol{ 0.3f, 0.3f, 0.3f }
    , m_skyActor(nullptr), m_skyLoadAttempted(false)
    , m_billboardFrameZoom(0.0f)
    , m_billboardActorFingerprint(0)
    , m_billboardFrameCombinedKey(0)
    , m_billboardCachedCombinedKey(0)
    , m_billboardFrameCacheValid(false), m_billboardFrameCacheDirty(true)
    , m_lastRenderStats{}
    , m_Calculated(nullptr)
{
}

CWorld::~CWorld()
{
    ClearSky();
    ClearFixedObjects();
    ClearBackgroundObjects();
    ClearGround();
}

void CWorld::ClearGround()
{
    delete m_actorShadowTexture;
    m_actorShadowTexture = nullptr;
    m_actorShadowWidths.clear();
    delete m_ground;
    m_ground = nullptr;
    InvalidateBillboardFrameCache();
    ResetSceneGraph();
}

void CWorld::ClearBackgroundObjects()
{
    for (C3dActor* actor : m_bgObjList) {
        delete actor;
    }
    m_bgObjList.clear();
    m_bgObjCount = 0;
}

void CWorld::ClearSky()
{
    delete m_skyActor;
    m_skyActor = nullptr;
    m_skyLoadAttempted = false;
}

bool CWorld::EnsureSkyActor()
{
    if (m_skyActor) {
        return true;
    }
    if (m_skyLoadAttempted) {
        return false;
    }

    m_skyLoadAttempted = true;
    const std::string skyModelPath = ResolveDataPathWorld("skybox.rsm", ".rsm", {
        "",
        "data\\",
        "model\\",
        "data\\model\\"
    });
    if (skyModelPath.empty()) {
        DbgLog("[World] skybox model unresolved name='skybox.rsm'\n");
        return false;
    }

    C3dModelRes* modelRes = g_resMgr.GetAs<C3dModelRes>(skyModelPath.c_str());
    if (!modelRes) {
        DbgLog("[World] skybox model load failed path='%s'\n", skyModelPath.c_str());
        return false;
    }

    C3dActor* skyActor = new C3dActor();
    if (!skyActor) {
        return false;
    }
    if (!skyActor->AssignModel(*modelRes)) {
        DbgLog("[World] skybox assign failed path='%s'\n", skyModelPath.c_str());
        delete skyActor;
        return false;
    }

    skyActor->m_scale = vector3d{ kSkyboxActorScale, kSkyboxActorScale, kSkyboxActorScale };
    skyActor->m_animSpeed = kSkyboxAnimSpeed;
    skyActor->m_forceDoubleSided = true;
    skyActor->SetFrame(0);
    skyActor->UpdateVertexColor(
        vector3d{ 0.0f, 1.0f, 0.0f },
        vector3d{ 1.0f, 1.0f, 1.0f },
        vector3d{ 1.0f, 1.0f, 1.0f });
    m_skyActor = skyActor;
    return true;
}

void CWorld::ClearFixedObjects(bool preserveAttachedActorEffects)
{
    std::list<CGameObject*> preservedObjects;

    for (CGameObject* object : m_gameObjectList) {
        if (!object) {
            continue;
        }

        if (preserveAttachedActorEffects) {
            if (CMsgEffect* msgEffect = dynamic_cast<CMsgEffect*>(object)) {
                if (msgEffect->m_masterActor && !msgEffect->m_removedFromOwner) {
                    preservedObjects.push_back(object);
                    continue;
                }
            }
        }

        delete object;
    }
    m_gameObjectList.swap(preservedObjects);

    for (CItem* item : m_itemList) {
        delete item;
    }
    m_itemList.clear();
}

void CWorld::NotifyActorDeleted(const CGameActor* actor)
{
    if (!actor) {
        return;
    }

    for (CGameObject* object : m_gameObjectList) {
        if (!object) {
            continue;
        }
        object->OnActorDeleted(actor);
    }
}

void CWorld::ResetSceneGraph()
{
    m_rootNode.ClearChildren();
    ResetNodeState(m_rootNode);
    m_rootNode.m_attr = m_attr;
    if (m_attr) {
        SetRect(&m_rootNode.m_attrArea, 0, 0, m_attr->m_width, m_attr->m_height);
    }
    m_Calculated = nullptr;
}

void CWorld::InvalidateBillboardFrameCache()
{
    m_billboardFrameEntries.clear();
    m_billboardFrameEntryByGid.clear();
    m_billboardFrameCacheValid = false;
    m_billboardFrameCacheDirty = true;
}

void CWorld::SyncBillboardFrameCacheKey(u64 viewSnapTag)
{
    u64 combined = 1469598103934665603ull;
    combined ^= viewSnapTag;
    combined *= 1099511628211ull;
    combined ^= m_billboardActorFingerprint;
    combined *= 1099511628211ull;
    m_billboardFrameCombinedKey = combined;
}

void CWorld::UpdateBillboardActorFingerprint()
{
    const u32 now = timeGetTime();
    u64 h = 1469598103934665603ull;
    auto mix = [&h](u64 x) {
        h ^= x;
        h *= 1099511628211ull;
    };
    auto mixActor = [&](CGameActor* a) {
        if (!a || !a->m_isVisible) {
            return;
        }
        CPc* pc = dynamic_cast<CPc*>(a);
        if (!pc || IsPortalActorJob(pc->m_job)) {
            return;
        }
        // Hover bounds must follow the same position and pose as the sprite.
        auto mixFloat = [&](float value) {
            u32 bits = 0;
            std::memcpy(&bits, &value, sizeof(bits));
            mix(bits);
        };
        mixFloat(a->m_pos.x);
        mixFloat(a->m_pos.y);
        mixFloat(a->m_pos.z);
        mixFloat(a->m_roty);
        mix(static_cast<u64>(a->m_gid));
        mix(static_cast<u64>(static_cast<u32>(a->m_isMoving)));
        mix(static_cast<u64>(static_cast<u32>(a->m_curAction)));
        mix(static_cast<u64>(static_cast<u32>(a->m_curMotion)));
        mix(static_cast<u64>(a->GetRollingCutterSpinStep(now)));
        mix(static_cast<u64>(static_cast<u32>(a->m_stateId)));
        mix(static_cast<u64>(static_cast<u32>(a->m_isSitting)));
        for (int motion : pc->m_cachedBillboardAccessoryMotions) {
            mix(static_cast<u64>(static_cast<u32>(motion)));
        }
    };
    for (CGameActor* actor : m_actorList) {
        if (actor && actor != m_player) {
            mixActor(actor);
        }
    }
    m_billboardActorFingerprint = h;
}

void CWorld::EnsureBillboardFrameCache(const matrix& viewMatrix, float cameraLongitude) const
{
    (void)cameraLongitude;
    const float zoom = m_ground ? m_ground->m_zoom : static_cast<float>(m_attr ? m_attr->m_zoom : 5);
    if (!m_billboardFrameCacheDirty
        && m_billboardFrameCacheValid
        && m_billboardFrameCombinedKey == m_billboardCachedCombinedKey
        && m_billboardFrameZoom == zoom) {
        return;
    }

    m_billboardFrameEntries.clear();
    m_billboardFrameEntryByGid.clear();
    m_billboardFrameEntries.reserve(m_actorList.size());

    auto enqueueActor = [&](CGameActor* actor) {
        if (!actor || !actor->m_isVisible) {
            return;
        }

        CPc* pc = dynamic_cast<CPc*>(actor);
        if (!pc || IsPortalActorJob(pc->m_job)) {
            return;
        }

        BillboardScreenEntry entry{};
        if (!BuildBillboardRenderEntry(pc, viewMatrix, cameraLongitude, zoom, &entry)) {
            return;
        }

        m_billboardFrameEntries.push_back(entry);
    };

    for (CGameActor* actor : m_actorList) {
        if (!actor || actor == m_player) {
            continue;
        }
        enqueueActor(actor);
    }

    std::stable_sort(m_billboardFrameEntries.begin(), m_billboardFrameEntries.end(), CompareBillboardRenderEntry);
    for (size_t index = 0; index < m_billboardFrameEntries.size(); ++index) {
        const BillboardScreenEntry& entry = m_billboardFrameEntries[index];
        if (entry.actor) {
            m_billboardFrameEntryByGid[entry.actor->m_gid] = index;
        }
    }
    m_billboardCachedCombinedKey = m_billboardFrameCombinedKey;
    m_billboardFrameZoom = zoom;
    m_billboardFrameCacheValid = true;
    m_billboardFrameCacheDirty = false;
}

const CWorld::BillboardScreenEntry* CWorld::FindBillboardFrameEntryByGid(u32 gid) const
{
    const auto it = m_billboardFrameEntryByGid.find(gid);
    if (it == m_billboardFrameEntryByGid.end()) {
        return nullptr;
    }
    const size_t index = it->second;
    if (index >= m_billboardFrameEntries.size()) {
        return nullptr;
    }
    return &m_billboardFrameEntries[index];
}

void CWorld::RebuildSceneGraph()
{
    ResetSceneGraph();

    if (!m_ground && !m_attr) {
        return;
    }

    float minY = 0.0f;
    float maxY = 0.0f;
    bool hasHeightRange = false;
    float zoom = 5.0f;
    int width = 0;
    int height = 0;

    if (m_ground) {
        zoom = m_ground->m_zoom;
        width = m_ground->m_width;
        height = m_ground->m_height;
        for (const CGroundCell& cell : m_ground->m_cells) {
            for (float cellHeight : cell.h) {
                if (!hasHeightRange) {
                    minY = maxY = cellHeight;
                    hasHeightRange = true;
                } else {
                    minY = (std::min)(minY, cellHeight);
                    maxY = (std::max)(maxY, cellHeight);
                }
            }
        }
    } else if (m_attr) {
        zoom = static_cast<float>(m_attr->m_zoom);
        width = m_attr->m_width;
        height = m_attr->m_height;
        ComputeHeightRangeFromAttr(*m_attr, &minY, &maxY);
        hasHeightRange = !m_attr->m_cells.empty();
    }

    if (!hasHeightRange) {
        minY = -10.0f;
        maxY = 10.0f;
    }

    const float halfWidth = width * zoom * 0.5f;
    const float halfDepth = height * zoom * 0.5f;
    m_rootNode.m_aabb.min = vector3d{ -halfWidth, minY, -halfDepth };
    m_rootNode.m_aabb.max = vector3d{ halfWidth, maxY, halfDepth };
    m_rootNode.Build(0, kSceneGraphMaxLevel);
    m_rootNode.InsertGround(m_ground, 0, kSceneGraphMaxLevel);
    m_rootNode.InsertAttr(m_attr, 0, kSceneGraphMaxLevel);
    for (CGameActor* actor : m_actorList) {
        if (actor) {
            m_rootNode.InsertActor(actor, actor->m_pos.x, actor->m_pos.z);
        }
    }
    m_Calculated = &m_rootNode;
}

void CWorld::UpdateCalculatedNodeForTile(int tileX, int tileY)
{
    if (!m_ground && !m_attr) {
        m_Calculated = nullptr;
        return;
    }

    const float zoom = m_ground ? m_ground->m_zoom : static_cast<float>(m_attr ? m_attr->m_zoom : 5);
    const int width = m_ground ? m_ground->m_width : (m_attr ? m_attr->m_width : 0);
    const int height = m_ground ? m_ground->m_height : (m_attr ? m_attr->m_height : 0);
    const float worldX = GroundCoordX(tileX, width, zoom) + zoom * 0.5f;
    const float worldZ = GroundCoordZ(tileY, height, zoom) + zoom * 0.5f;
    m_Calculated = m_rootNode.FindLeaf(worldX, worldZ);
}

void CWorld::RegisterActor(CGameActor* actor)
{
    if (!actor) {
        return;
    }

    if (std::find(m_actorList.begin(), m_actorList.end(), actor) == m_actorList.end()) {
        m_actorList.push_back(actor);
    }

    if (m_rootNode.m_child[0] || m_rootNode.m_child[1] || m_rootNode.m_child[2] || m_rootNode.m_child[3]) {
        m_rootNode.InsertActor(actor, actor->m_pos.x, actor->m_pos.z);
    }
    InvalidateBillboardFrameCache();
}

void CWorld::UnregisterActor(CGameActor* actor)
{
    if (!actor) {
        return;
    }

    m_rootNode.RemoveActor(actor);
    m_actorList.remove(actor);
    InvalidateBillboardFrameCache();
}

std::vector<CGameActor*>* CWorld::GetActorsAtWorldPos(float x, float z)
{
    if (!(m_rootNode.m_child[0] || m_rootNode.m_child[1] || m_rootNode.m_child[2] || m_rootNode.m_child[3])) {
        return &m_rootNode.m_actorList;
    }
    return m_rootNode.GetActorList(x, z);
}

const std::vector<CGameActor*>* CWorld::GetActorsAtWorldPos(float x, float z) const
{
    if (!(m_rootNode.m_child[0] || m_rootNode.m_child[1] || m_rootNode.m_child[2] || m_rootNode.m_child[3])) {
        return &m_rootNode.m_actorList;
    }
    return m_rootNode.GetActorList(x, z);
}

bool CWorld::BuildGroundFromGnd(const CGndRes& gnd,
    const vector3d& lightDir,
    const vector3d& diffuseCol,
    const vector3d& ambientCol,
    float waterLevel,
    int waterType,
    int waterAnimSpeed,
    int wavePitch,
    int waveSpeed,
    float waveHeight)
{
    ClearGround();
    m_bgLightDir = lightDir;
    m_bgDiffuseCol = diffuseCol;
    m_bgAmbientCol = ambientCol;

    C3dGround* ground = new C3dGround();
    if (!ground) {
        return false;
    }

    if (!ground->AssignGnd(gnd, lightDir, diffuseCol, ambientCol)) {
        delete ground;
        return false;
    }

    ground->m_attr = m_attr;
    ground->SetWaterInfo(waterLevel, waterType, waterAnimSpeed, wavePitch, waveSpeed, waveHeight);
    m_ground = ground;
    DbgLog("[World] applied map lighting dir=(%.3f,%.3f,%.3f) diffuse=(%.3f,%.3f,%.3f) ambient=(%.3f,%.3f,%.3f) waterLevel=%.2f waterType=%d\n",
        lightDir.x,
        lightDir.y,
        lightDir.z,
        diffuseCol.x,
        diffuseCol.y,
        diffuseCol.z,
        ambientCol.x,
        ambientCol.y,
        ambientCol.z,
        waterLevel,
        waterType);

    RebuildSceneGraph();
    return true;
}

bool CWorld::BuildBackgroundObjects(const C3dWorldRes& worldRes,
    const vector3d& lightDir,
    const vector3d& diffuseCol,
    const vector3d& ambientCol)
{
    return AppendBackgroundObjects(
        worldRes,
        0,
        static_cast<size_t>(-1),
        lightDir,
        diffuseCol,
        ambientCol,
        nullptr,
        true);
}

bool CWorld::AppendBackgroundObjects(const C3dWorldRes& worldRes,
    size_t startIndex,
    size_t maxActors,
    const vector3d& lightDir,
    const vector3d& diffuseCol,
    const vector3d& ambientCol,
    size_t* outNextIndex,
    bool clearExisting)
{
    if (clearExisting) {
        ClearBackgroundObjects();
    }

    m_bgLightDir = lightDir;
    m_bgDiffuseCol = diffuseCol;
    m_bgAmbientCol = ambientCol;

    std::map<std::string, bool> unresolvedModelNames;
    std::map<std::string, bool> failedModelLoads;
    std::map<std::string, bool> failedModelRoots;
    std::map<std::string, bool> failedModelAssigns;

    size_t actorIndex = 0;
    size_t processed = 0;
    for (const C3dWorldRes::actorInfo* actorInfo : worldRes.m_3dActors) {
        if (actorIndex < startIndex) {
            ++actorIndex;
            continue;
        }
        if (processed >= maxActors) {
            break;
        }

        ++processed;
        ++actorIndex;

        if (!actorInfo || !actorInfo->modelName[0]) {
            continue;
        }

        const std::string modelPath = ResolveDataPathWorld(actorInfo->modelName, "rsm", {
            "",
            "data\\",
            "model\\",
            "data\\model\\"
        });
        if (modelPath.empty()) {
            if (unresolvedModelNames.emplace(actorInfo->modelName, true).second) {
                DbgLog("[World] background object model unresolved raw='%s' name='%s'\n", actorInfo->modelName, actorInfo->name);
            }
            continue;
        }

        if (failedModelLoads.find(modelPath) != failedModelLoads.end()) {
            continue;
        }

        C3dModelRes* modelRes = g_resMgr.GetAs<C3dModelRes>(modelPath.c_str());
        if (!modelRes) {
            if (failedModelLoads.emplace(modelPath, true).second) {
                DbgLog("[World] background object model load failed raw='%s' resolved='%s'\n", actorInfo->modelName, modelPath.c_str());
            }
            continue;
        }

        const std::string modelRootKey = modelPath + "|" + actorInfo->nodeName;
        const C3dNodeRes* rootNode = modelRes->FindNode(actorInfo->nodeName);
        if (!rootNode && modelRes->m_objectList.empty()) {
            if (failedModelRoots.emplace(modelRootKey, true).second) {
                DbgLog("[World] background object root missing model='%s' node='%s'\n", modelPath.c_str(), actorInfo->nodeName);
            }
            continue;
        }
        C3dActor* actor = new C3dActor();
        if (!actor) {
            return false;
        }

        actor->m_animSpeed = actorInfo->animSpeed != 0.0f ? actorInfo->animSpeed * (1.0f / 3.0f) : 0.0f;
        actor->m_animType = actorInfo->animType;
        actor->m_pos = actorInfo->pos;
        actor->m_rot = actorInfo->rot;
        actor->m_scale = actorInfo->scale;
        actor->m_blockType = actorInfo->blockType;
        actor->m_isHideCheck = 0;
        actor->m_isMatrixNeedUpdate = 1;
        actor->m_debugModelPath = modelPath;
        actor->m_debugNodeName = actorInfo->nodeName;

        const bool assigned = rootNode
            ? actor->AssignModel(*rootNode, *modelRes)
            : actor->AssignModel(*modelRes);
        if (!assigned) {
            if (failedModelAssigns.emplace(modelRootKey, true).second) {
                DbgLog("[World] background object assign failed model='%s' node='%s'\n", modelPath.c_str(), actorInfo->nodeName);
            }
            delete actor;
            continue;
        }

        std::strncpy(actor->m_name, actorInfo->name, sizeof(actor->m_name) - 1);
        actor->m_name[sizeof(actor->m_name) - 1] = '\0';
        actor->UpdateVertexColor(m_bgLightDir, m_bgDiffuseCol, m_bgAmbientCol);
        m_bgObjList.push_back(actor);
    }

    m_bgObjCount = static_cast<int>(m_bgObjList.size());
    if (outNextIndex) {
        *outNextIndex = actorIndex;
    }
    return true;
}

bool CWorld::BuildFixedEffects(const C3dWorldRes& worldRes)
{
    return AppendFixedEffects(worldRes, 0, static_cast<size_t>(-1), nullptr, true);
}

bool CWorld::AppendFixedEffects(const C3dWorldRes& worldRes,
    size_t startIndex,
    size_t maxEffects,
    size_t* outNextIndex,
    bool clearExisting)
{
    if (clearExisting) {
        ClearFixedObjects(true);
    }

    size_t effectIndex = 0;
    size_t processed = 0;
    for (const C3dWorldRes::effectSrcInfo* effectInfo : worldRes.m_particles) {
        if (effectIndex < startIndex) {
            ++effectIndex;
            continue;
        }
        if (processed >= maxEffects) {
            break;
        }

        ++processed;
        ++effectIndex;

        if (!effectInfo) {
            continue;
        }

        C3dWorldRes::effectSrcInfo renderSource = *effectInfo;
        renderSource.pos = ResolveModernTorchPosition(*effectInfo, m_bgObjList);
        CFixedWorldEffect* effect = new CFixedWorldEffect(renderSource);
        if (!effect) {
            return false;
        }

        m_gameObjectList.push_back(effect);
        DbgLog("[WorldEffect] spawn name='%s' type=%d emit=%.3f pos=(%.2f,%.2f,%.2f) param=(%.2f,%.2f,%.2f,%.2f)\n",
            effectInfo->name,
            effectInfo->type,
            effectInfo->emitSpeed,
            effectInfo->pos.x,
            effectInfo->pos.y,
            effectInfo->pos.z,
            effectInfo->param[0],
            effectInfo->param[1],
            effectInfo->param[2],
            effectInfo->param[3]);
    }

    if (outNextIndex) {
        *outNextIndex = effectIndex;
    }
    return true;
}

void CWorld::UpdateGameObjects()
{
    for (auto it = m_gameObjectList.begin(); it != m_gameObjectList.end(); ) {
        CGameObject* object = *it;
        if (!object || object->OnProcess() == 0) {
            delete object;
            it = m_gameObjectList.erase(it);
            continue;
        }
        ++it;
    }
}

void CWorld::RenderGameObjects(const matrix& viewMatrix, u32* outRenderedObjects, u32* outRenderedFixedEffects) const
{
    u32 renderedObjects = 0;
    u32 renderedFixedEffects = 0;
    const double renderStartMs = WorldNowMs();
    for (CGameObject* object : m_gameObjectList) {
        if (!object) {
            continue;
        }
        if (!ShouldRenderGameObject(*object, viewMatrix)) {
            continue;
        }
        renderedObjects += 1;
        if (dynamic_cast<CFixedWorldEffect*>(object)) {
            renderedFixedEffects += 1;
        }
        object->Render(const_cast<matrix*>(&viewMatrix));
    }
    if (outRenderedObjects) {
        *outRenderedObjects = renderedObjects;
    }
    if (outRenderedFixedEffects) {
        *outRenderedFixedEffects = renderedFixedEffects;
    }
    m_lastRenderStats.gameObjectRenderMs = WorldNowMs() - renderStartMs;
}

void CWorld::UpdateBackgroundObjects(const matrix* viewMatrix)
{
    static u32 s_backgroundUpdateFrame = 0;
    static u64 s_profileFrames = 0;
    static u64 s_animatedActors = 0;
    static u64 s_animatedUpdated = 0;
    static u64 s_animatedSkipped = 0;
    static u64 s_staticRelit = 0;
    ++s_backgroundUpdateFrame;

    const vector3d* focusPos = m_player ? &m_player->m_pos : nullptr;
    for (size_t index = 0; index < m_bgObjList.size(); ++index) {
        C3dActor* actor = m_bgObjList[index];
        if (!actor) {
            continue;
        }

        if (actor->m_animType != 0) {
            s_animatedActors += 1;
            const u32 updateInterval = ResolveBackgroundActorUpdateInterval(*actor, focusPos, viewMatrix);
            if (updateInterval > 1 && ((s_backgroundUpdateFrame + static_cast<u32>(index)) % updateInterval) != 0) {
                s_animatedSkipped += 1;
                continue;
            }
            actor->AdvanceFrame();
            actor->UpdateVertexColor(m_bgLightDir, m_bgDiffuseCol, m_bgAmbientCol);
            s_animatedUpdated += 1;
        } else if (actor->m_isMatrixNeedUpdate) {
            actor->UpdateVertexColor(m_bgLightDir, m_bgDiffuseCol, m_bgAmbientCol);
            s_staticRelit += 1;
        }
    }

    s_profileFrames += 1;
    if ((s_profileFrames % 120u) == 0) {
        s_animatedActors = 0;
        s_animatedUpdated = 0;
        s_animatedSkipped = 0;
        s_staticRelit = 0;
    }
}

void CWorld::UpdateActors()
{
    UpdateGameObjects();

    for (CItem* item : m_itemList) {
        if (!item) {
            continue;
        }
        item->OnProcess();
    }

    if (m_player) {
        m_player->ProcessStatusEffects();
    }

    for (CGameActor* actor : m_actorList) {
        if (!actor || actor == m_player) {
            continue;
        }
        actor->ProcessStatusEffects();
    }
}

void CWorld::UpdateActorStates()
{
    // Fractional poses can change without advancing m_curMotion. Rebuild hover
    // entries once per rendered frame so they use the displayed silhouette.
    if (GetCachedGraphicsSettings().spriteInterpolation) {
        InvalidateBillboardFrameCache();
    }
    if (m_player) {
        m_player->ProcessState();
    }

    for (CGameActor* actor : m_actorList) {
        if (actor && actor != m_player) {
            actor->ProcessState();
        }
    }

    UpdateBillboardActorFingerprint();
}

void CWorld::ProcessActorSkillRechargeGages(const matrix& viewMatrix, float cameraLongitude)
{
    int clientHeight = 480;
    if (g_hMainWnd) {
        RECT clientRect{};
        if (GetClientRect(g_hMainWnd, &clientRect)) {
            clientHeight = clientRect.bottom - clientRect.top;
            if (clientHeight <= 0) {
                clientHeight = 480;
            }
        }
    }

    auto updateForActor = [&](CGameActor* actor) {
        if (!actor) {
            return;
        }

        int centerX = 0;
        int topY = 0;
        int labelY = 0;
        if (!GetActorScreenMarker(viewMatrix, cameraLongitude, actor->m_gid, &centerX, &topY, &labelY)) {
            if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
                if (pcActor->m_gage) {
                    pcActor->m_gage->Move(-100, -100);
                }
            }
            return;
        }

        if (actor->m_skillRechargeGage) {
            actor->ProcessSkillRechargeGageOverlay(centerX, topY);
        }

        if (CPc* pcActor = dynamic_cast<CPc*>(actor)) {
            if (pcActor->m_gage) {
                const float scale = (actor->m_lastPixelRatio > 0.0f) ? actor->m_lastPixelRatio : 1.0f;
                const int yOffset = static_cast<int>((12.0f * static_cast<float>(clientHeight) / 480.0f) * scale);
                pcActor->m_gage->Move(centerX - 30, labelY + yOffset);
            }
        }
    };

    if (m_player) {
        updateForActor(m_player);
    }
    for (CGameActor* actor : m_actorList) {
        updateForActor(actor);
    }
}

void CWorld::RenderSky(const matrix& viewMatrix, const vector3d& cameraPos, float cameraLongitude, float cameraLatitude)
{
    if (!EnsureSkyActor() || !m_skyActor) {
        RenderSkyFallbackFaces(viewMatrix, cameraPos, cameraLongitude, cameraLatitude);
        return;
    }

    m_skyActor->AdvanceFrame();
    m_skyActor->m_pos = vector3d{
        cameraPos.x,
        cameraPos.y + kSkyboxCameraHeightOffset,
        cameraPos.z
    };
    m_skyActor->m_rot = vector3d{ 0.0f, 0.0f, 0.0f };
    m_skyActor->m_isMatrixNeedUpdate = 1;
    m_skyActor->UpdateMatrix();
    m_skyActor->Render(viewMatrix);
}

void CWorld::RenderActors(const matrix& viewMatrix, float cameraLongitude)
{
    m_lastRenderStats = RenderDebugStats{};

    u32 renderedObjects = 0;
    u32 renderedFixedEffects = 0;
    RenderGameObjects(viewMatrix, &renderedObjects, &renderedFixedEffects);
    m_lastRenderStats.renderedGameObjects = renderedObjects;
    m_lastRenderStats.renderedFixedEffects = renderedFixedEffects;

    auto ensurePortalActorEffect = [](CPc* pc) {
        if (!pc || !IsPortalActorJob(pc->m_job)) {
            return;
        }

        const int desiredEffectId = pc->m_job == kJobPreWarpPortal
            ? kRagEffectReadyPortal
            : ((pc->m_job == kJobWarpPortal || pc->m_job == kJobWarpNpc) ? 321 : kRagEffectPortal);

        for (CRagEffect* effect : pc->m_effectList) {
            if (effect && effect->GetEffectType() == desiredEffectId) {
                return;
            }
        }

        DbgLog("[World] portal effect bootstrap gid=%u job=%d visible=%d effect=%d pos=(%.2f,%.2f,%.2f)\n",
            pc->m_gid,
            pc->m_job,
            pc->m_isVisible,
            desiredEffectId,
            pc->m_pos.x,
            pc->m_pos.y,
            pc->m_pos.z);
        pc->LaunchEffect(desiredEffectId, vector3d{ 0.0f, 0.0f, 0.0f }, 0.0f);
    };

    const double itemRenderStartMs = WorldNowMs();
    u32 renderedItems = 0;
    for (CItem* item : m_itemList) {
        if (!item) {
            continue;
        }
        item->Render(const_cast<matrix*>(&viewMatrix));
        renderedItems += 1;
    }
    m_lastRenderStats.renderedItems = renderedItems;
    m_lastRenderStats.itemRenderMs = WorldNowMs() - itemRenderStartMs;

    const double portalBootstrapStartMs = WorldNowMs();
    u32 portalBootstrapActors = 0;
    for (CGameActor* actor : m_actorList) {
        if (!actor) {
            continue;
        }
        CPc* pc = dynamic_cast<CPc*>(actor);
        if (pc) {
            portalBootstrapActors += 1;
            ensurePortalActorEffect(pc);
        }
        if (!actor->m_isVisible) {
            continue;
        }
        if (actor == m_player) {
            continue;
        }
        if (!pc) {
            continue;
        }
    }

    if (m_player) {
        CPc* pc = dynamic_cast<CPc*>(m_player);
        if (pc) {
            portalBootstrapActors += 1;
        }
        ensurePortalActorEffect(pc);
    }
    m_lastRenderStats.portalBootstrapActors = portalBootstrapActors;
    m_lastRenderStats.portalBootstrapMs = WorldNowMs() - portalBootstrapStartMs;

    const float zoom = m_ground ? m_ground->m_zoom : static_cast<float>(m_attr ? m_attr->m_zoom : 5);
    // Use exact current-view billboard projections for visible rendering so
    // moving-camera smoothing does not reuse coarse cached quads long enough to
    // visibly "stick then snap" NPC sprites. The shared coarse cache is still
    // kept for hover/label queries where tiny projection error is acceptable.
    std::vector<BillboardScreenEntry> renderEntries;
    renderEntries.reserve(m_actorList.size() + (m_player ? 1u : 0u));
    const double billboardBuildStartMs = WorldNowMs();

    auto enqueueRenderActor = [&](CGameActor* actor) {
        CPc* pc = dynamic_cast<CPc*>(actor);
        if (!pc || IsPortalActorJob(pc->m_job)) {
            return;
        }

        BillboardScreenEntry entry{};
        if (!BuildBillboardRenderEntry(pc, viewMatrix, cameraLongitude, zoom, &entry)) {
            pc->m_hallucinationWalkTrail.reset();
            return;
        }

        renderEntries.push_back(entry);
    };

    enqueueRenderActor(m_player);
    for (CGameActor* actor : m_actorList) {
        if (!actor || actor == m_player) {
            continue;
        }
        enqueueRenderActor(actor);
    }
    m_lastRenderStats.billboardBuildMs = WorldNowMs() - billboardBuildStartMs;

    const double billboardSortStartMs = WorldNowMs();
    std::stable_sort(renderEntries.begin(), renderEntries.end(), CompareBillboardRenderEntry);
    m_lastRenderStats.billboardSortMs = WorldNowMs() - billboardSortStartMs;
    m_lastRenderStats.renderedBillboards = static_cast<u32>(renderEntries.size());

    const double billboardRenderStartMs = WorldNowMs();
    const u32 now = timeGetTime();
    static u32 s_attachedActorRenderFrame = 0;
    ++s_attachedActorRenderFrame;
    for (const BillboardScreenEntry& entry : renderEntries) {
        RenderActorShadow(*this, entry, viewMatrix, zoom);
        RenderHallucinationWalkTrail(*entry.actor, viewMatrix, zoom, now);
        if (entry.actor && entry.actor->m_cartEffect) {
            static std::map<u32, int> s_cartRenderLoopLogs;
            if (entry.actor->m_gid != g_session.m_gid && s_cartRenderLoopLogs[entry.actor->m_gid] < 8) {
                ++s_cartRenderLoopLogs[entry.actor->m_gid];
                DbgLog("[CartEffect] render loop gid=%u actor=%p effect=%p depth=%.4f screenY=%.2f visible=%d\n",
                    static_cast<unsigned int>(entry.actor->m_gid),
                    static_cast<void*>(entry.actor),
                    static_cast<void*>(entry.actor->m_cartEffect),
                    entry.depthKey,
                    entry.screenY,
                    entry.actor->m_isVisible);
            }
            RenderAttachedActorEffectPass(*entry.actor->m_cartEffect,
                const_cast<matrix*>(&viewMatrix),
                entry.depthKey,
                entry.screenY,
                false,
                s_attachedActorRenderFrame);
        }
        if (RenderCachedBillboard(entry)) {
            entry.actor->RenderStunStars(entry.baseX, entry.top, now);
            entry.actor->RenderEmotion(entry.baseX, entry.top, now);
        }
        if (entry.actor && entry.actor->m_cartEffect) {
            RenderAttachedActorEffectPass(*entry.actor->m_cartEffect,
                const_cast<matrix*>(&viewMatrix),
                entry.depthKey,
                entry.screenY,
                true,
                s_attachedActorRenderFrame);
        }
    }
    m_lastRenderStats.billboardRenderMs = WorldNowMs() - billboardRenderStartMs;
}

bool CWorld::GetPlayerScreenLabel(const matrix& viewMatrix,
    float cameraLongitude,
    int* outLabelX,
    int* outLabelY) const
{
    (void)cameraLongitude;

    if (outLabelX) {
        *outLabelX = 0;
    }
    if (outLabelY) {
        *outLabelY = 0;
    }

    CPc* pc = dynamic_cast<CPc*>(m_player);
    if (!pc) {
        return false;
    }

    tlvertex3d projectedBase{};
    if (!ProjectPoint(g_renderer, viewMatrix, pc->m_pos, &projectedBase)) {
        return false;
    }

    if (outLabelX) {
        *outLabelX = static_cast<int>(std::lround(projectedBase.x));
    }
    if (outLabelY) {
        *outLabelY = static_cast<int>(std::lround(projectedBase.y)) + kPlayerLabelBaseYOffset;
    }
    return true;
}

bool CWorld::GetActorScreenMarker(const matrix& viewMatrix,
    float cameraLongitude,
    u32 gid,
    int* outCenterX,
    int* outTopY,
    int* outLabelY,
    bool showHiddenPosition) const
{
    if (outCenterX) {
        *outCenterX = 0;
    }
    if (outTopY) {
        *outTopY = 0;
    }
    if (outLabelY) {
        *outLabelY = 0;
    }

    CGameActor* actor = nullptr;
    if (m_player && m_player->m_gid == gid) {
        actor = m_player;
    } else {
        for (CGameActor* entry : m_actorList) {
            if (entry && entry->m_gid == gid) {
                actor = entry;
                break;
            }
        }
    }

    if (!actor || (actor->IsHidingOrCloaked() ? !showHiddenPosition : !actor->m_isVisible)) {
        return false;
    }

    if (CPc* pc = dynamic_cast<CPc*>(actor)) {
        BillboardScreenEntry liveEntry{};
        const float zoom = m_ground ? m_ground->m_zoom : static_cast<float>(m_attr ? m_attr->m_zoom : 5);
        if (BuildBillboardRenderEntry(pc, viewMatrix, cameraLongitude, zoom, &liveEntry)) {
            if (outCenterX) {
                *outCenterX = static_cast<int>(std::lround(liveEntry.baseX));
            }
            if (outTopY) {
                *outTopY = static_cast<int>(std::lround(liveEntry.top));
            }
            if (outLabelY) {
                *outLabelY = static_cast<int>(std::lround(liveEntry.baseY)) + kActorLabelBaseYOffset;
            }
            return true;
        }
    }

    tlvertex3d projectedBase{};
    if (!ProjectPoint(g_renderer, viewMatrix, actor->m_pos, &projectedBase)) {
        return false;
    }

    if (outCenterX) {
        *outCenterX = static_cast<int>(std::lround(projectedBase.x));
    }
    if (outTopY) {
        *outTopY = static_cast<int>(std::lround(projectedBase.y)) - 48;
    }
    if (outLabelY) {
        *outLabelY = static_cast<int>(std::lround(projectedBase.y)) + kActorLabelBaseYOffset;
    }
    return true;
}

bool CWorld::GetActorSpeechBubbleAnchor(const matrix& viewMatrix,
    u32 gid,
    int* outCenterX,
    int* outBottomY) const
{
    if (outCenterX) {
        *outCenterX = 0;
    }
    if (outBottomY) {
        *outBottomY = 0;
    }

    CGameActor* actor = nullptr;
    if (m_player && m_player->m_gid == gid) {
        actor = m_player;
    } else {
        for (CGameActor* entry : m_actorList) {
            if (entry && entry->m_gid == gid) {
                actor = entry;
                break;
            }
        }
    }

    if (!actor || !actor->m_isVisible) {
        return false;
    }

    tlvertex3d projectedBase{};
    if (!ProjectPoint(g_renderer, viewMatrix, actor->m_pos, &projectedBase)) {
        return false;
    }

    const int actorSize = actor->m_ySize > 0 ? actor->m_ySize : 5;
    int verticalOffsetPx = 72 + actorSize * 6;
    if (actor->m_isPc) {
        verticalOffsetPx += 6;
    }
    verticalOffsetPx = (std::min)(kActorSpeechBubbleMaxOffsetPx,
        (std::max)(kActorSpeechBubbleMinOffsetPx, verticalOffsetPx));

    if (outCenterX) {
        *outCenterX = static_cast<int>(std::lround(projectedBase.x));
    }
    if (outBottomY) {
        *outBottomY = static_cast<int>(std::lround(projectedBase.y))
            - verticalOffsetPx
            - kActorSpeechBubbleHeadGapPx;
    }
    return true;
}

bool CWorld::FindHoveredActorScreen(const matrix& viewMatrix,
    float cameraLongitude,
    int screenX,
    int screenY,
    CGameActor** outActor,
    int* outLabelX,
    int* outLabelY) const
{
    if (outActor) {
        *outActor = nullptr;
    }
    if (outLabelX) {
        *outLabelX = 0;
    }
    if (outLabelY) {
        *outLabelY = 0;
    }

    const float mouseX = static_cast<float>(screenX);
    const float mouseY = static_cast<float>(screenY);

    if (CPc* playerPc = dynamic_cast<CPc*>(m_player)) {
        const float zoom = m_ground ? m_ground->m_zoom : static_cast<float>(m_attr ? m_attr->m_zoom : 5);
        BillboardScreenEntry playerEntry{};
        if (BuildBillboardRenderEntry(playerPc, viewMatrix, cameraLongitude, zoom, &playerEntry)
            && mouseX >= playerEntry.left
            && mouseX <= playerEntry.right
            && mouseY >= playerEntry.top
            && mouseY <= playerEntry.bottom) {
            if (outActor) {
                *outActor = playerPc;
            }
            if (outLabelX) {
                *outLabelX = static_cast<int>(std::lround(playerEntry.baseX));
            }
            if (outLabelY) {
                *outLabelY = static_cast<int>(std::lround(playerEntry.baseY)) + kActorLabelBaseYOffset;
            }
            return true;
        }
    }

    EnsureBillboardFrameCache(viewMatrix, cameraLongitude);
    const BillboardScreenEntry* stickyEntry = nullptr;
    CPc* stickyActor = nullptr;
    float stickyDistanceSq = 0.0f;
    bool hasStickyCandidate = false;
    for (auto it = m_billboardFrameEntries.rbegin(); it != m_billboardFrameEntries.rend(); ++it) {
        CPc* liveActor = it->actor;
        if (!liveActor || !liveActor->m_isVisible) {
            continue;
        }

        if (IsUntargetableDeadHoverActor(liveActor)) {
            continue;
        }

        if (mouseX >= it->left && mouseX <= it->right && mouseY >= it->top && mouseY <= it->bottom) {
            if (outActor) {
                *outActor = liveActor;
            }
            if (outLabelX) {
                *outLabelX = static_cast<int>(std::lround(it->baseX));
            }
            if (outLabelY) {
                *outLabelY = static_cast<int>(std::lround(it->baseY)) + kActorLabelBaseYOffset;
            }
            return true;
        }

        if (!IsMonsterLikeHoverActor(liveActor)) {
            continue;
        }

        const float stickyLeft = it->left - kEnemyHoverStickyPadding;
        const float stickyTop = it->top - kEnemyHoverStickyPadding;
        const float stickyRight = it->right + kEnemyHoverStickyPadding;
        const float stickyBottom = it->bottom + kEnemyHoverStickyPadding;
        if (mouseX < stickyLeft || mouseX > stickyRight || mouseY < stickyTop || mouseY > stickyBottom) {
            continue;
        }

        const float distanceSq = ComputePointToRectDistanceSq(mouseX, mouseY, it->left, it->top, it->right, it->bottom);
        if (!hasStickyCandidate || distanceSq < stickyDistanceSq) {
            stickyEntry = &(*it);
            stickyActor = liveActor;
            stickyDistanceSq = distanceSq;
            hasStickyCandidate = true;
        }
    }

    if (hasStickyCandidate && stickyEntry && stickyActor) {
        if (outActor) {
            *outActor = stickyActor;
        }
        if (outLabelX) {
            *outLabelX = static_cast<int>(std::lround(stickyEntry->baseX));
        }
        if (outLabelY) {
            *outLabelY = static_cast<int>(std::lround(stickyEntry->baseY)) + kActorLabelBaseYOffset;
        }
        return true;
    }

    return false;
}

bool CWorld::GetGroundItemScreenMarker(const matrix& viewMatrix,
    u32 aid,
    int* outCenterX,
    int* outTopY,
    int* outLabelY) const
{
    if (outCenterX) {
        *outCenterX = 0;
    }
    if (outTopY) {
        *outTopY = 0;
    }
    if (outLabelY) {
        *outLabelY = 0;
    }

    for (CItem* item : m_itemList) {
        if (!item || item->m_aid != aid) {
            continue;
        }

        return GetGroundItemScreenRect(viewMatrix, *item, nullptr, outCenterX, outTopY, outLabelY, nullptr);
    }

    return false;
}

bool CWorld::FindHoveredGroundItemScreen(const matrix& viewMatrix,
    int screenX,
    int screenY,
    CItem** outItem,
    int* outLabelX,
    int* outLabelY) const
{
    if (outItem) {
        *outItem = nullptr;
    }
    if (outLabelX) {
        *outLabelX = 0;
    }
    if (outLabelY) {
        *outLabelY = 0;
    }

    const POINT mousePoint{ screenX, screenY };
    float bestDepth = 1.0f;
    CItem* bestItem = nullptr;
    int bestLabelX = 0;
    int bestLabelY = 0;
    for (CItem* item : m_itemList) {
        if (!item) {
            continue;
        }

        RECT rect{};
        int centerX = 0;
        int topY = 0;
        float depth = 1.0f;
        if (!GetGroundItemScreenRect(viewMatrix, *item, &rect, &centerX, &topY, &topY, &depth)) {
            continue;
        }
        if (!PtInRect(&rect, mousePoint)) {
            continue;
        }

        if (!bestItem || depth < bestDepth) {
            bestItem = item;
            bestDepth = depth;
            bestLabelX = centerX;
            bestLabelY = topY;
        }
    }

    if (!bestItem) {
        return false;
    }

    if (outItem) {
        *outItem = bestItem;
    }
    if (outLabelX) {
        *outLabelX = bestLabelX;
    }
    if (outLabelY) {
        *outLabelY = bestLabelY;
    }
    return true;
}

bool CWorld::HasWarpAtAttrCell(int attrX, int attrY) const
{
    if (!m_attr || attrX < 0 || attrY < 0 || attrX >= m_attr->m_width || attrY >= m_attr->m_height) {
        return false;
    }

    auto actorCoversCell = [&](const CGameActor* actor) -> bool {
        const CPc* pc = dynamic_cast<const CPc*>(actor);
        if (!pc || !pc->m_isVisible || !IsPortalActorJob(pc->m_job)) {
            return false;
        }

        const float radius = pc->m_job == kJobWarpNpc ? 6.5f : 5.0f;
        return DoesWorldPositionCoverAttrCell(*m_attr, pc->m_pos, radius, attrX, attrY);
    };

    if (actorCoversCell(m_player)) {
        return true;
    }

    for (const CGameActor* actor : m_actorList) {
        if (actorCoversCell(actor)) {
            return true;
        }
    }

    for (const CGameObject* object : m_gameObjectList) {
        const CFixedWorldEffect* effect = dynamic_cast<const CFixedWorldEffect*>(object);
        if (effect && effect->CoversAttrCell(*m_attr, attrX, attrY)) {
            return true;
        }
    }

    return false;
}

void CWorld::SpawnProjectileEffect(const vector3d& startPos,
    const vector3d& targetPos,
    u32 targetGid,
    WorldProjectileVisual visual,
    float travelFrames,
    float delayFrames,
    u32 sourceGid)
{
    DbgLog("[Projectile] spawn visual=%d start=(%.2f,%.2f,%.2f) target=(%.2f,%.2f,%.2f) targetGid=%u travel=%.2f delay=%.2f\n",
        static_cast<int>(visual),
        startPos.x,
        startPos.y,
        startPos.z,
        targetPos.x,
        targetPos.y,
        targetPos.z,
        static_cast<unsigned int>(targetGid),
        travelFrames,
        delayFrames);
    m_gameObjectList.push_back(new CWorldProjectile(startPos,
        targetPos,
        targetGid,
        visual,
        travelFrames,
        delayFrames,
        sourceGid));
}

void CWorld::SpawnSoulStrikeProjectiles(const vector3d& sourcePos, const vector3d& targetPos,
    u32 sourceGid, u32 targetGid, const std::vector<u32>& hitDelays, u32 tint)
{
    const u32 startTick = timeGetTime();
    for (size_t hit = 0; hit < hitDelays.size(); ++hit) {
        const float fanPosition = hitDelays.size() > 1
            ? 2.0f * static_cast<float>(hit) / static_cast<float>(hitDelays.size() - 1) - 1.0f : 0.0f;
        // Leave a gap at the center of the fan: even a single or middle ball
        // needs a visible sideways bend instead of following the direct line.
        const float pathOffset = (fanPosition < 0.0f ? -1.0f : 1.0f)
            * (0.35f + std::fabs(fanPosition) * 0.65f);
        // Launch every ball together. Different flight times retain the hit
        // cadence while the per-ball offsets fan their paths out from the caster.
        const float travelFrames = static_cast<float>((std::max)(1u, hitDelays[hit])) / kWorldProjectileFrameMs;
        m_gameObjectList.push_back(new CWorldProjectile(sourcePos, targetPos, targetGid,
            WorldProjectileVisual::SoulStrike, travelFrames, 0.0f, sourceGid, pathOffset, startTick, tint));
    }
}

void CWorld::SpawnShieldChainEffect(const vector3d& sourcePos, const vector3d& targetPos,
    u32 sourceGid, u32 targetGid, bool beginChain)
{
    if (sourceGid == 0) {
        return;
    }
    for (CGameObject* object : m_gameObjectList) {
        CShieldChainEffect* chain = dynamic_cast<CShieldChainEffect*>(object);
        if (!chain || !chain->IsFromCaster(sourceGid)) {
            continue;
        }
        if (!beginChain && chain->QueueBounce(targetPos, targetGid)) {
            return;
        }
        chain->Cancel();
    }
    m_gameObjectList.push_back(new CShieldChainEffect(sourcePos, targetPos,
        sourceGid, targetGid, beginChain));
}

void CWorld::SpawnShieldSlamEffect(CGameActor* targetActor, const vector3d& targetPos, u32 impactDelayMs)
{
    m_gameObjectList.push_back(new CShieldSlamEffect(targetActor, targetPos, impactDelayMs));
}

void CWorld::SpawnRapidSmitingEffects(CGameActor* targetActor,
    const vector3d& targetPos, u16 hitCount, u32 impactDelayMs)
{
    const int count = (std::max)(1, (std::min)(32, static_cast<int>(hitCount)));
    const u32 delayMs = impactDelayMs > CRapidSmitingShieldEffect::kImpactTimeMs
        ? impactDelayMs - CRapidSmitingShieldEffect::kImpactTimeMs : 0;
    const u32 startTick = timeGetTime();
    for (int hit = 0; hit < count; ++hit) {
        m_gameObjectList.push_back(new CRapidSmitingShieldEffect(targetActor,
            targetPos, startTick, delayMs, hit, count));
    }
}

void CWorld::RenderBackgroundObjects(const matrix& viewMatrix) const
{
    u32 renderedBackgroundObjects = 0;
    u32 skippedTinyBackgroundObjects = 0;
    const double renderStartMs = WorldNowMs();
    for (const C3dActor* actor : m_bgObjList) {
        if (!actor) {
            continue;
        }
        float projectedRadius = 0.0f;
        float clipZ = 0.0f;
        if (!IsBackgroundActorVisible(*actor, viewMatrix, &projectedRadius, &clipZ)) {
            continue;
        }

        if (actor->m_animType == 0 && clipZ > 0.0f) {
            float nearZ = 0.0f;
            float farZ = 0.0f;
            float minProjectedRadiusNear = 0.0f;
            float minProjectedRadiusFar = 0.0f;
            if (actor->m_boundRadius <= 24.0f) {
                nearZ = kBackgroundTinyPropCullNearZ;
                farZ = kBackgroundTinyPropCullFarZ;
                minProjectedRadiusNear = kBackgroundTinyPropMinProjectedRadiusNear;
                minProjectedRadiusFar = kBackgroundTinyPropMinProjectedRadiusFar;
            } else if (actor->m_boundRadius <= 48.0f) {
                nearZ = kBackgroundSmallPropCullNearZ;
                farZ = kBackgroundSmallPropCullFarZ;
                minProjectedRadiusNear = kBackgroundSmallPropMinProjectedRadiusNear;
                minProjectedRadiusFar = kBackgroundSmallPropMinProjectedRadiusFar;
            } else if (actor->m_boundRadius <= 72.0f) {
                nearZ = kBackgroundMediumPropCullNearZ;
                farZ = kBackgroundMediumPropCullFarZ;
                minProjectedRadiusNear = kBackgroundMediumPropMinProjectedRadiusNear;
                minProjectedRadiusFar = kBackgroundMediumPropMinProjectedRadiusFar;
            }

            if (nearZ > 0.0f && clipZ >= nearZ) {
                const float t = (std::min)(1.0f,
                    (std::max)(0.0f, (clipZ - nearZ) / (farZ - nearZ)));
                const float minProjectedRadius = minProjectedRadiusNear
                    + (minProjectedRadiusFar - minProjectedRadiusNear) * t;
                if (projectedRadius < minProjectedRadius) {
                    skippedTinyBackgroundObjects += 1;
                    continue;
                }
            }
        }

        renderedBackgroundObjects += 1;
        actor->Render(viewMatrix);
    }
    m_lastRenderStats.renderedBackgroundObjects = renderedBackgroundObjects;
    m_lastRenderStats.skippedTinyBackgroundObjects = skippedTinyBackgroundObjects;
    m_lastRenderStats.backgroundRenderMs = WorldNowMs() - renderStartMs;
}

void LaunchLevelUpEffect(CGameActor* actor, u32 effectId)
{
    if (!actor) {
        return;
    }

    if (actor->LaunchEffect(static_cast<int>(effectId))) {
        return;
    }

    if (effectId == kRagEffectJobLevelUp) {
        // Level-up effects still display when regular effects are disabled.
        auto* effect = new CRagEffect();
        effect->Init(actor, kRagEffectJobLevelUp, vector3d{});
        g_world.m_gameObjectList.push_back(effect);
        actor->m_effectList.push_back(effect);
        return;
    }

    g_world.m_gameObjectList.push_back(new CLevelUpEffect(actor, effectId));
}
