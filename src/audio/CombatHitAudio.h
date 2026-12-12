#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

// Element and weapon numbers match the server's ELE_* and W_* values.
// Unknown properties stay silent rather than producing an unrelated hit sound.
enum class CombatDamageKind { Unknown, Physical, Magic };

struct CombatHitAudio {
    CombatDamageKind kind = CombatDamageKind::Unknown;
    int element = -1;
    int weaponType = -1;
    bool player = false;
    bool longRange = false;
    int weaponImpactElement = -1; // Resolved property for the additional neutral impact.
    const char* waveOverride = nullptr; // Replaces all default hit-audio layers.
    std::uint8_t magicSquaredHitAudioCount = 0;
};

inline int CombatImpactWeaponType(const CombatHitAudio& hit)
{
    // Musical instruments use the bow impact for long-range damage.
    return hit.weaponType == 13 && hit.longRange ? 11 : hit.weaponType;
}

inline constexpr std::uint16_t kActorDamageAudioPacket = 0x7F10;
inline constexpr std::uint16_t kSkillDamageAudioPacket = 0x7F11;
inline constexpr int kDamageAudioPacketSize = 38;
inline constexpr std::uint8_t kMeleeInstrumentElementFlag = 0x10;
inline constexpr std::uint8_t kRangedMagicArrowElementFlag = 0x20;
inline constexpr std::uint8_t kMagicSquaredHitAudioCountFlag = 0x40;
inline constexpr std::uint16_t kSkillIdPoisonReact = 139;
inline constexpr std::uint16_t kSkillIdThrowStone = 152;
inline constexpr std::uint16_t kSpellFistAttackSkillId = 158;
inline constexpr std::uint16_t kSkillIdSandAttack = 803;
inline constexpr std::uint16_t kSkillIdMetallicFury = 864;
inline constexpr std::uint16_t kSkillIdVenomKnife = 1004;
inline constexpr std::uint16_t kSkillIdMetallicSound = 2413;
inline constexpr std::uint16_t kSkillIdReverberation = 2414;
inline constexpr std::uint16_t kSkillIdSevereRainstorm = 2418;
inline constexpr std::uint16_t kSkillIdSevereRainstormMelee = 2516;
inline constexpr std::uint16_t kGreatEchoSkillId = 2426;
inline constexpr char kArrowHitWave[] = "data\\wav\\_hit_arrow.wav";
inline constexpr char kDaggerHitWave[] = "data\\wav\\_hit_dagger.wav";

struct CombatWeaponInfo {
    int firstItemId;
    int lastItemId;
    int weaponType;
    int element;
};

inline const CombatWeaponInfo* FindCombatWeaponInfo(int itemId)
{
    static constexpr CombatWeaponInfo weapons[] = {
#include "audio/WeaponDamageAudio.generated.inc"
    };
    for (const CombatWeaponInfo& weapon : weapons) {
        if (itemId < weapon.firstItemId) break;
        if (itemId <= weapon.lastItemId) return &weapon;
    }
    return nullptr;
}

inline const char* CombatElementWave(int element, bool weaponHit = false)
{
    switch (element) {
    case 0: return "data\\wav\\effect\\cd_reparatio1.wav";
    case 1: return "data\\wav\\effect\\bo_acidified_zone_water.wav";
    case 2: return weaponHit ? "data\\wav\\_stonecurse.wav" : "data\\wav\\_stone_explosion.wav";
    case 3: return "data\\wav\\effect\\ef_fireball.wav";
    case 4: return "data\\wav\\effect\\s\xC0\xCF\xB7\xBA\xC6\xAE\xB8\xAF\xBF\xF6\xC5\xA9.wav";
    case 5: return "data\\wav\\_poison.wav";
    case 6: return "data\\wav\\effect\\dk_chargingpierce2.wav";
    case 7: return "data\\wav\\effect\\ef_firearrow1.wav";
    case 8: return "data\\wav\\effect\\dk_servant_w_demol.wav";
    default: return nullptr;
    }
}

inline const char* CombatElementalAttackWave(int actorJob)
{
    switch (actorJob) {
    case 2116: return CombatElementWave(3); // Agni.
    case 2119: return "data\\wav\\effect\\wizard_icewall.wav"; // Aqua.
    case 2122: return CombatElementWave(4); // Ventus; preserve the legacy filename bytes.
    case 2125: return CombatElementWave(2); // Tera.
    default: return nullptr;
    }
}

inline const char* CombatWeaponWave(int weaponType, std::uint32_t randomValue, std::uint16_t skillId = 0)
{
    switch (weaponType) {
    case 0: { // Bare hands.
        static constexpr const char* waves[] = {
            "data\\wav\\_enemy_hit1.wav",
            "data\\wav\\_enemy_hit2.wav",
            "data\\wav\\_enemy_hit3.wav",
            "data\\wav\\_enemy_hit4.wav",
        };
        return waves[randomValue % 4];
    }
    case 12: return "data\\wav\\attack_fist.wav";
    case 1: return "data\\wav\\_attack_dagger.wav";
    case 2: return "data\\wav\\attack_sword.wav";
    case 3: return "data\\wav\\attack_twohand_sword.wav";
    case 4: return "data\\wav\\_attack_spear.wav";
    case 5: return "data\\wav\\attack_spear.wav";
    case 6: return "data\\wav\\_attack_axe.wav";
    case 7: return "data\\wav\\attack_axe.wav";
    case 8: // One/two-handed maces share their impact.
    case 9: return "data\\wav\\attack_mace.wav";
    case 10:
    case 23: return "data\\wav\\_attack_sword.wav";
    case 11: return "data\\wav\\attack_bow2.wav";
    case 13: {
        if (skillId == kSkillIdMetallicFury || skillId == kSkillIdMetallicSound
            || skillId == kSkillIdReverberation || skillId == kSkillIdSevereRainstorm
            || skillId == kSkillIdSevereRainstormMelee) return nullptr;
        static constexpr const char* waves[] = {
            "data\\wav\\effect\\sign_center.wav",
            "data\\wav\\effect\\sign_down.wav",
            "data\\wav\\effect\\sign_left.wav",
        };
        return waves[randomValue % 3];
    }
    case 15: return "data\\wav\\_attack_book.wav";
    case 16: return "data\\wav\\attack_katar.wav";
    default: return nullptr; // No unrequested fallback for other weapon families.
    }
}

// Extra impact layer for the requested player weapons. Keep the existing
// weapon/element recipe, and require a known neutral physical property.
inline const char* CombatNeutralWeaponWave(const CombatHitAudio& hit, std::uint32_t randomValue)
{
    if (!hit.player || hit.kind != CombatDamageKind::Physical
        || hit.weaponImpactElement != 0) return nullptr;

    switch (CombatImpactWeaponType(hit)) {
    case 1: // Dagger / katar.
    case 16: return kDaggerHitWave;
    case 2: // One/two-handed swords.
    case 3: return "data\\wav\\_hit_sword.wav";
    case 4: // One/two-handed spears.
    case 5: return "data\\wav\\_hit_spear.wav";
    case 6: // One/two-handed axes.
    case 7: return "data\\wav\\_hit_axe.wav";
    case 8: // Maces.
    case 9: return "data\\wav\\_hit_mace.wav";
    case 10: // One/two-handed staves.
    case 23: return "data\\wav\\_enemy_hit4.wav";
    case 11: return kArrowHitWave;
    case 12: {
        static constexpr const char* waves[] = {
            "data\\wav\\_hit_fist1.wav",
            "data\\wav\\_hit_fist2.wav",
            "data\\wav\\_hit_fist3.wav",
            "data\\wav\\_hit_fist4.wav",
        };
        return waves[randomValue % 4];
    }
    case 13: return "data\\wav\\_enemy_hit1.wav"; // Stored outside effect in the installed GRFs.
    case 15: return "data\\wav\\_hit_fist3.wav";
    default: return nullptr;
    }
}

struct SkillDamageAudio {
    int skillId;
    CombatDamageKind kind;
    int element; // -1 inherits the weapon/ammunition property; -2 is unknown/dynamic.
    bool singleHit; // One impact at every level; ground/area/persistent skills are excluded.
    bool longRange;
    bool consumesArrows = false;
};

inline const SkillDamageAudio* FindSkillDamageAudio(int skillId)
{
    static constexpr SkillDamageAudio skills[] = {
#include "skill/SkillDamageAudio.generated.inc"
    };
    // Sorted, generated metadata also provides a fallback for legacy servers.
    std::size_t first = 0, last = sizeof(skills) / sizeof(skills[0]);
    while (first < last) {
        const std::size_t middle = first + (last - first) / 2;
        if (skills[middle].skillId < skillId) first = middle + 1;
        else last = middle;
    }
    return first < sizeof(skills) / sizeof(skills[0]) && skills[first].skillId == skillId
        ? &skills[first] : nullptr;
}

inline bool UsesRangedInstrumentSkillImpact(int skillId, const CombatHitAudio& hit)
{
    return skillId != 0 && hit.player && hit.longRange && hit.weaponType == 13
        && (hit.kind == CombatDamageKind::Physical || hit.kind == CombatDamageKind::Magic);
}

inline std::array<const char*, 3> CombatHitWaves(const CombatHitAudio& hit,
    std::uint32_t randomValue, std::uint16_t skillId = 0)
{
    if (hit.waveOverride) return { hit.waveOverride, nullptr, nullptr };
    if (skillId == kSkillIdThrowStone) {
        return { CombatWeaponWave(0, randomValue), nullptr, nullptr };
    }
    if (skillId == kSkillIdPoisonReact || skillId == kSkillIdSandAttack || skillId == kSkillIdVenomKnife) {
        return { hit.element > 0 ? CombatElementWave(hit.element, true) : nullptr, nullptr, nullptr };
    }
    if (skillId == kSkillIdMetallicSound || skillId == kSkillIdMetallicFury
        || skillId == kSkillIdReverberation) {
        return { CombatElementWave(0), nullptr, nullptr };
    }
    // Great Echo has its own presentation and consumes no arrows.
    if (skillId == kGreatEchoSkillId) return {};
    const int impactWeaponType = CombatImpactWeaponType(hit);
    const bool rangedArrowSkill = skillId != 0 && hit.player && hit.longRange && impactWeaponType == 11;
    switch (skillId) {
    case 523: // SK_AS_SHURIKEN
    case 524: // SK_AS_TRIPLE_SHURIKEN
    case 379: // SK_EX_SOULDESTROYER
    case 940: // SK_EX_DEATH_BLOSSOM_INIT
    case 939: { // SK_EX_DEATH_BLOSSOM
        // Use one fixed weapon impact and retain the physical hit's elemental layer.
        const char* elementWave = hit.kind == CombatDamageKind::Physical && !rangedArrowSkill && hit.element > 0
            ? CombatElementWave(hit.element, true) : nullptr;
        return { kDaggerHitWave, elementWave, nullptr };
    }
    default:
        break;
    }
    if (UsesRangedInstrumentSkillImpact(skillId, hit)) {
        return { CombatWeaponWave(hit.weaponType, randomValue, skillId), kArrowHitWave, nullptr };
    }
    const bool spellFistAttack = skillId == kSpellFistAttackSkillId;
    if (hit.kind == CombatDamageKind::Magic) {
        const SkillDamageAudio* skill = FindSkillDamageAudio(skillId);
        // Arrow Rain and Spiritual Strafe inherit their attack property and
        // use the bow impact even though the server classifies them as magic.
        const bool bowSkill = hit.player && impactWeaponType == 11 && skill
            && skill->element == -1 && !spellFistAttack;
        if (bowSkill) {
            return { CombatWeaponWave(11, randomValue), kArrowHitWave, nullptr };
        }
        return { rangedArrowSkill ? nullptr : CombatElementWave(hit.element, spellFistAttack), nullptr, nullptr };
    }
    if (hit.kind != CombatDamageKind::Physical) return { nullptr, nullptr };
    if (!hit.player && hit.element == 0) {
        static constexpr const char* waves[] = {
            "data\\wav\\_enemy_hit1.wav",
            "data\\wav\\_enemy_hit2.wav",
            "data\\wav\\_enemy_hit3.wav",
        };
        return { waves[randomValue % 3], hit.longRange ? "data\\wav\\attack_bow2.wav" : nullptr };
    }
    const char* weaponWave = CombatWeaponWave(impactWeaponType, randomValue, skillId);
    const char* neutralWave = CombatNeutralWeaponWave(hit, randomValue);
    // The book already uses the requested WAV. Play it once per hit.
    if (weaponWave && neutralWave && std::strcmp(weaponWave, neutralWave) == 0) neutralWave = nullptr;
    const char* elementWave = !rangedArrowSkill && hit.element > 0 ? CombatElementWave(hit.element, true) : nullptr;
    return { weaponWave, elementWave, neutralWave };
}

inline bool UsesDedicatedMagicHitAudio(int skillId, const CombatHitAudio& hit, std::size_t hitCount)
{
    if (hit.kind != CombatDamageKind::Magic || skillId == kSpellFistAttackSkillId
        || UsesRangedInstrumentSkillImpact(skillId, hit)) return false;
    const SkillDamageAudio* skill = FindSkillDamageAudio(skillId);
    // Weapon-element magic uses the generic hit recipe even for single-hit skills.
    if (skill && skill->element == -1) return false;
    return hitCount == 1 && (!skill || skill->singleHit);
}

