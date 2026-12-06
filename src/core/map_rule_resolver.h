#pragma once

#include "core/config_types.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sourcesystem
{

enum class MapPatternKind
{
    Default = 0,
    Regex = 1,
    Contains = 2,
    Prefix = 3,
    Exact = 4
};

struct RgbColor
{
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
};

struct DamageEvaluationResult
{
    bool block = false;
    float newDamage = 0.0f;
};

struct MenuWeaponListsResult
{
    std::vector<std::string> primaries;
    std::vector<std::string> pistols;
    std::string effectiveMode;
};

namespace TeamConst
{
constexpr int None = 0;
constexpr int Spectator = 1;
constexpr int T = 2;
constexpr int CT = 3;
} // namespace TeamConst

namespace HitGroupConst
{
constexpr int Invalid = -1;
constexpr int Generic = 0;
constexpr int Head = 1;
constexpr int Chest = 2;
constexpr int Stomach = 3;
constexpr int LeftArm = 4;
constexpr int RightArm = 5;
constexpr int LeftLeg = 6;
constexpr int RightLeg = 7;
} // namespace HitGroupConst

class ParachuteKinematics
{
public:
    static constexpr float kGlidingGravityScale = 0.1f;
    static constexpr float kNormalGravityScale = 1.0f;

    static float ComputeTargetFallSpeed(float configuredFallSpeed);
    static float ComputeNextFallVelocity(float currentVelocityZ, float configuredFallSpeed, float decrease, bool linear);
    static bool AreGravityScalesEqual(float current, float target);
    static std::string NormalizeTrimmedSetting(std::string_view value);
};

class MapRuleResolver
{
public:
    static std::string NormalizeMapName(std::string_view mapName);

    static bool MatchesMapPattern(
        std::string_view pattern,
        std::string_view mapName,
        std::string_view workshopId,
        MapPatternKind& outKind,
        int& outSpecificity);

    static ResolvedMapConfig ResolveForMap(
        const PluginConfig& config,
        std::string_view mapName,
        std::string_view workshopId = "",
        bool isWarmup = false,
        std::string_view runtimePresetOverride = "");

    static WeaponRule MergeWeaponRule(const WeaponRule& base, const WeaponRule& over);
    static WeaponGroupQuotaRule MergeGroupQuota(const WeaponGroupQuotaRule& base, const WeaponGroupQuotaRule& over);
    static LoadoutRule MergeLoadout(const LoadoutRule& base, const LoadoutRule& over);
    static PlayerRule MergePlayerRule(const PlayerRule& base, const PlayerRule& over);
    static UtilityRule MergeUtilityRule(const UtilityRule& base, const UtilityRule& over);
    static WeaponMenuRule MergeWeaponMenuRule(const WeaponMenuRule& base, const WeaponMenuRule& over);
    static AntiSpamRule MergeAntiSpamRule(const AntiSpamRule& base, const AntiSpamRule& over);
    static ParachuteRule MergeParachuteRule(const ParachuteRule& base, const ParachuteRule& over);

    static bool IsRuleActiveForContext(
        const WeaponRule& rule,
        int playerTeam,
        bool isWarmup,
        int roundNumber,
        bool isPistolRound);

    static bool TryParseDamageFormula(std::string_view formula, char& outOp, float& outOperand);
    static float ApplyDamageFormula(float baseDamage, std::string_view formula);
    static float ApplyDistanceDamage(float baseDamage, std::string_view distanceSpec, float distanceMeters);

    static bool ShouldBlockDamageForHeadshotOnly(std::optional<bool> onlyHeadshot, int actualHitGroup);
    static std::optional<std::string> SelectHitGroupFormula(const WeaponRule& rule, int hitGroup);

    static DamageEvaluationResult EvaluateWeaponDamage(
        const WeaponRule* weaponRule,
        const PlayerRule* playerRule,
        float currentDamage,
        int hitGroup,
        bool isSelfDamage,
        bool isTeammate,
        bool attackerIsScoped,
        float distanceMeters,
        bool isFallDamage);

    static std::optional<int> ResolveThresholdQuota(const QuotaTable& quotaTable, int playerCount);
    static std::optional<int> ResolveQuotaLimit(
        const QuotaTable& globalQuota,
        const std::map<std::string, QuotaTable>& mapSpecificQuota,
        std::string_view mapName,
        int teamPlayerCount);

    static bool EvaluateAcquireRestriction(
        bool hasBypassPermission,
        bool blockUsing,
        bool ignorePickUpFromBlockUsing,
        bool isPickUp,
        std::optional<int> activeTeamQuotaLimit,
        int currentTeamWeaponCount,
        bool blockBuy = false,
        bool blockPickUp = false,
        std::optional<int> activeGlobalQuotaLimit = std::nullopt,
        int currentGlobalWeaponCount = 0,
        bool groupQuotaExceeded = false,
        bool menuRestricted = false);

    static bool TryParseColorRgb(std::string_view spec, int ownerTeam, RgbColor& outColor);

    static MenuWeaponListsResult ResolveMenuWeaponLists(
        const WeaponMenuRule* menu,
        const ResolvedMapConfig& resolved,
        bool hasBypass);

    static bool IsWeaponAllowedByMenu(
        const WeaponMenuRule* menu,
        const ResolvedMapConfig& resolved,
        std::string_view weaponName);
};

} // namespace sourcesystem
