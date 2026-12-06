#include "core/map_rule_resolver.h"
#include "core/jsonc.h"
#include "core/weapon_catalog.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <random>
#include <regex>
#include <set>

namespace sourcesystem
{

const WeaponRule* ResolvedMapConfig::FindWeaponRule(const std::string& classname) const
{
    for (const auto& kv : weaponDatas)
    {
        if (EqualsIgnoreCase(kv.first, classname))
            return &kv.second;
    }
    return nullptr;
}

WeaponRule* ResolvedMapConfig::FindWeaponRuleMut(const std::string& classname)
{
    for (auto& kv : weaponDatas)
    {
        if (EqualsIgnoreCase(kv.first, classname))
            return &kv.second;
    }
    return nullptr;
}

float ParachuteKinematics::ComputeTargetFallSpeed(float configuredFallSpeed)
{
    if (configuredFallSpeed > 0.0f)
        return -configuredFallSpeed;
    return configuredFallSpeed;
}

float ParachuteKinematics::ComputeNextFallVelocity(
    float currentVelocityZ,
    float configuredFallSpeed,
    float decrease,
    bool linear)
{
    const float targetFallSpeed = ComputeTargetFallSpeed(configuredFallSpeed);
    const float step = std::max(0.0f, decrease);
    if (step == 0.0f)
        return targetFallSpeed;
    if (linear && currentVelocityZ >= targetFallSpeed)
        return targetFallSpeed;
    return currentVelocityZ + step;
}

bool ParachuteKinematics::AreGravityScalesEqual(float current, float target)
{
    return std::fabs(current - target) < 0.001f;
}

std::string ParachuteKinematics::NormalizeTrimmedSetting(std::string_view value)
{
    return TrimAscii(value);
}

namespace
{

bool AllDigits(std::string_view s)
{
    if (s.empty())
        return false;
    for (unsigned char c : s)
    {
        if (!std::isdigit(c))
            return false;
    }
    return true;
}

std::string EscapeRegexLiteral(std::string_view s)
{
    std::string out;
    out.reserve(s.size() * 2);
    for (char c : s)
    {
        switch (c)
        {
            case '.': case '^': case '$': case '|': case '(': case ')':
            case '[': case ']': case '{': case '}': case '+': case '\\':
                out.push_back('\\');
                out.push_back(c);
                break;
            case '*':
                out += ".*";
                break;
            case '?':
                out.push_back('.');
                break;
            default:
                out.push_back(c);
                break;
        }
    }
    return out;
}

bool HasAnyContent(const RuleBundle& bundle)
{
    return !bundle.presets.empty() ||
           bundle.settings.has_value() ||
           !bundle.weaponDatas.empty() ||
           !bundle.weaponGroupQuotas.empty() ||
           bundle.loadout.has_value() ||
           bundle.player.has_value() ||
           bundle.utility.has_value() ||
           bundle.weaponMenu.has_value() ||
           bundle.antiSpam.has_value() ||
           bundle.parachute.has_value();
}

template <typename MapT>
void UpsertCaseInsensitive(MapT& targetMap, const std::string& key, typename MapT::mapped_type value)
{
    for (auto it = targetMap.begin(); it != targetMap.end(); ++it)
    {
        if (EqualsIgnoreCase(it->first, key))
        {
            it->second = std::move(value);
            return;
        }
    }
    targetMap.emplace(ToLowerAscii(key), std::move(value));
}

template <typename MapT>
void EraseCaseInsensitive(MapT& targetMap, const std::string& key)
{
    for (auto it = targetMap.begin(); it != targetMap.end(); ++it)
    {
        if (EqualsIgnoreCase(it->first, key))
        {
            targetMap.erase(it);
            return;
        }
    }
}

template <typename MapT>
const typename MapT::mapped_type* FindCaseInsensitive(const MapT& targetMap, std::string_view key)
{
    for (const auto& kv : targetMap)
    {
        if (EqualsIgnoreCase(kv.first, key))
            return &kv.second;
    }
    return nullptr;
}

void ApplyBundle(
    ResolvedMapConfig& resolved,
    const RuleBundle& bundle,
    const PluginConfig& config,
    std::set<std::string>& activePresetStack,
    int depth)
{
    if (depth < 8)
    {
        for (const std::string& presetName : bundle.presets)
        {
            std::string trimmed = TrimAscii(presetName);
            std::string lower = ToLowerAscii(trimmed);
            if (lower.empty() || !activePresetStack.insert(lower).second)
                continue;

            if (const auto* presetBundle = FindCaseInsensitive(config.presets, trimmed))
            {
                ApplyBundle(resolved, *presetBundle, config, activePresetStack, depth + 1);
            }

            activePresetStack.erase(lower);
        }
    }

    if (bundle.settings.has_value())
        resolved.settings = resolved.settings.MergeWith(*bundle.settings);

    for (const auto& kv : bundle.weaponDatas)
    {
        if (kv.second.enabled == false)
        {
            EraseCaseInsensitive(resolved.weaponDatas, kv.first);
            continue;
        }

        if (const auto* existing = FindCaseInsensitive(resolved.weaponDatas, kv.first))
            UpsertCaseInsensitive(resolved.weaponDatas, kv.first, MapRuleResolver::MergeWeaponRule(*existing, kv.second));
        else
            UpsertCaseInsensitive(resolved.weaponDatas, kv.first, kv.second);
    }

    for (const auto& kv : bundle.weaponGroupQuotas)
    {
        if (kv.second.enabled == false)
        {
            EraseCaseInsensitive(resolved.weaponGroupQuotas, kv.first);
            continue;
        }

        if (const auto* existingGroup = FindCaseInsensitive(resolved.weaponGroupQuotas, kv.first))
            UpsertCaseInsensitive(resolved.weaponGroupQuotas, kv.first, MapRuleResolver::MergeGroupQuota(*existingGroup, kv.second));
        else
            UpsertCaseInsensitive(resolved.weaponGroupQuotas, kv.first, kv.second);
    }

    if (bundle.loadout.has_value())
        resolved.loadout = resolved.loadout.has_value()
                               ? MapRuleResolver::MergeLoadout(*resolved.loadout, *bundle.loadout)
                               : *bundle.loadout;

    if (bundle.player.has_value())
        resolved.player = resolved.player.has_value()
                              ? MapRuleResolver::MergePlayerRule(*resolved.player, *bundle.player)
                              : *bundle.player;

    if (bundle.utility.has_value())
        resolved.utility = resolved.utility.has_value()
                               ? MapRuleResolver::MergeUtilityRule(*resolved.utility, *bundle.utility)
                               : *bundle.utility;

    if (bundle.weaponMenu.has_value())
        resolved.weaponMenu = resolved.weaponMenu.has_value()
                                  ? MapRuleResolver::MergeWeaponMenuRule(*resolved.weaponMenu, *bundle.weaponMenu)
                                  : *bundle.weaponMenu;

    if (bundle.antiSpam.has_value())
        resolved.antiSpam = resolved.antiSpam.has_value()
                                ? MapRuleResolver::MergeAntiSpamRule(*resolved.antiSpam, *bundle.antiSpam)
                                : *bundle.antiSpam;

    if (bundle.parachute.has_value())
        resolved.parachute = resolved.parachute.has_value()
                                 ? MapRuleResolver::MergeParachuteRule(*resolved.parachute, *bundle.parachute)
                                 : *bundle.parachute;
}

bool MatchesDistanceRange(std::string_view rangePart, float distanceMeters)
{
    std::string clean = TrimAscii(rangePart);
    if (clean.empty())
        return false;

    if (clean.back() == '+')
    {
        std::string num = TrimAscii(std::string_view(clean).substr(0, clean.size() - 1));
        if (num.empty())
            return false;
        char* end = nullptr;
        float minVal = std::strtof(num.c_str(), &end);
        return end == num.c_str() + num.size() && std::isfinite(minVal) && distanceMeters >= minVal;
    }

    size_t dash = clean.find('-');
    if (dash != std::string::npos && dash > 0 && dash + 1 < clean.size())
    {
        std::string left = TrimAscii(std::string_view(clean).substr(0, dash));
        std::string right = TrimAscii(std::string_view(clean).substr(dash + 1));
        char* endL = nullptr;
        char* endR = nullptr;
        float minVal = std::strtof(left.c_str(), &endL);
        float maxVal = std::strtof(right.c_str(), &endR);
        return endL == left.c_str() + left.size() &&
               endR == right.c_str() + right.size() &&
               std::isfinite(minVal) && std::isfinite(maxVal) &&
               distanceMeters >= minVal && distanceMeters <= maxVal;
    }
    return false;
}

bool ContainsStringCI(const std::vector<std::string>& vec, std::string_view target)
{
    for (const auto& s : vec)
    {
        if (EqualsIgnoreCase(s, target))
            return true;
    }
    return false;
}

} // namespace

std::string MapRuleResolver::NormalizeMapName(std::string_view mapName)
{
    std::string cleaned = TrimAscii(mapName);
    if (cleaned.empty())
        return {};

    for (char& c : cleaned)
    {
        if (c == '\\')
            c = '/';
    }
    size_t lastSlash = cleaned.find_last_of('/');
    if (lastSlash != std::string::npos && lastSlash + 1 < cleaned.size())
        cleaned = TrimAscii(cleaned.substr(lastSlash + 1));

    if (EndsWithIgnoreCase(cleaned, ".vpk") || EndsWithIgnoreCase(cleaned, ".bsp"))
        cleaned.resize(cleaned.size() - 4);

    cleaned = ToLowerAscii(TrimAscii(cleaned));
    if (cleaned == "unknown" || cleaned == "<empty>" || cleaned == "none" || cleaned == "null")
        return {};
    return cleaned;
}

bool MapRuleResolver::MatchesMapPattern(
    std::string_view pattern,
    std::string_view mapName,
    std::string_view workshopId,
    MapPatternKind& outKind,
    int& outSpecificity)
{
    outKind = MapPatternKind::Exact;
    outSpecificity = 0;

    std::string p = TrimAscii(pattern);
    if (p.empty())
        return false;

    if (p == "*")
    {
        outKind = MapPatternKind::Default;
        outSpecificity = 0;
        return true;
    }

    std::string normalizedMap = NormalizeMapName(mapName);
    std::string cleanWorkshopId = TrimAscii(workshopId);

    if (StartsWithIgnoreCase(p, "workshop:"))
    {
        std::string targetId = TrimAscii(std::string_view(p).substr(9));
        if (targetId.empty() || cleanWorkshopId.empty())
            return false;
        outKind = MapPatternKind::Exact;
        outSpecificity = static_cast<int>(targetId.size());
        return EqualsIgnoreCase(cleanWorkshopId, targetId);
    }

    if (AllDigits(p) && !cleanWorkshopId.empty() && EqualsIgnoreCase(cleanWorkshopId, p))
    {
        outKind = MapPatternKind::Exact;
        outSpecificity = static_cast<int>(p.size());
        return true;
    }

    if (normalizedMap.empty())
        return false;

    if (StartsWithIgnoreCase(p, "regex:"))
    {
        std::string regexPattern = TrimAscii(std::string_view(p).substr(6));
        if (regexPattern.empty())
            return false;
        try
        {
            std::regex re(regexPattern, std::regex_constants::icase | std::regex_constants::ECMAScript);
            if (!std::regex_search(normalizedMap, re))
                return false;
            outKind = MapPatternKind::Regex;
            outSpecificity = static_cast<int>(regexPattern.size());
            return true;
        }
        catch (const std::regex_error&)
        {
            return false;
        }
    }

    if (p.find('*') != std::string::npos || p.find('?') != std::string::npos)
    {
        std::string lower = ToLowerAscii(p);
        if (lower.size() > 1 && lower.back() == '*' &&
            lower.find('*') == lower.size() - 1 &&
            lower.find('?') == std::string::npos)
        {
            std::string prefix = lower.substr(0, lower.size() - 1);
            if (!StartsWithIgnoreCase(normalizedMap, prefix))
                return false;
            outKind = MapPatternKind::Prefix;
            outSpecificity = static_cast<int>(prefix.size());
            return true;
        }

        std::string globRegex = "^" + EscapeRegexLiteral(lower) + "$";
        try
        {
            std::regex re(globRegex, std::regex_constants::icase | std::regex_constants::ECMAScript);
            if (!std::regex_match(normalizedMap, re))
                return false;
            outKind = MapPatternKind::Contains;
            int spec = 0;
            for (char c : lower)
            {
                if (c != '*' && c != '?')
                    ++spec;
            }
            outSpecificity = spec;
            return true;
        }
        catch (const std::regex_error&)
        {
            return false;
        }
    }

    if (p.size() > 2 && p.front() == '_' && p.back() == '_')
    {
        size_t s = 0;
        while (s < p.size() && p[s] == '_') ++s;
        size_t e = p.size();
        while (e > s && p[e - 1] == '_') --e;
        std::string inner = ToLowerAscii(p.substr(s, e - s));
        if (inner.empty() || normalizedMap.find(inner) == std::string::npos)
            return false;
        outKind = MapPatternKind::Contains;
        outSpecificity = static_cast<int>(inner.size());
        return true;
    }

    if (p.size() > 1 && p.back() == '_')
    {
        std::string prefix = ToLowerAscii(p);
        if (!StartsWithIgnoreCase(normalizedMap, prefix))
            return false;
        outKind = MapPatternKind::Prefix;
        outSpecificity = static_cast<int>(prefix.size());
        return true;
    }

    std::string normPattern = NormalizeMapName(p);
    if (normPattern.empty() || !EqualsIgnoreCase(normalizedMap, normPattern))
        return false;

    outKind = MapPatternKind::Exact;
    outSpecificity = static_cast<int>(normPattern.size());
    return true;
}

ResolvedMapConfig MapRuleResolver::ResolveForMap(
    const PluginConfig& config,
    std::string_view mapName,
    std::string_view workshopId,
    bool isWarmup,
    std::string_view runtimePresetOverride)
{
    ResolvedMapConfig resolved;
    resolved.normalizedMapName = NormalizeMapName(mapName);
    resolved.workshopId = TrimAscii(workshopId);

    std::set<std::string> presetStack;
    if (HasAnyContent(config.main))
    {
        ApplyBundle(resolved, config.main, config, presetStack, 0);
        resolved.appliedLayers.push_back("Global [Main]");
    }

    struct MatchEntry
    {
        const MapWeaponProfile* profile;
        MapPatternKind kind;
        int specificity;
        size_t index;
    };

    std::vector<MatchEntry> matched;
    for (size_t i = 0; i < config.mapProfiles.size(); ++i)
    {
        const auto& profile = config.mapProfiles[i];
        if (!profile.enabled)
            continue;
        MapPatternKind kind{};
        int specificity = 0;
        if (MatchesMapPattern(profile.pattern, resolved.normalizedMapName, resolved.workshopId, kind, specificity))
            matched.push_back({&profile, kind, specificity, i});
    }

    std::sort(matched.begin(), matched.end(), [](const MatchEntry& a, const MatchEntry& b) {
        int pa = a.profile->priority.value_or(0);
        int pb = b.profile->priority.value_or(0);
        if (pa != pb) return pa < pb;
        if (static_cast<int>(a.kind) != static_cast<int>(b.kind))
            return static_cast<int>(a.kind) < static_cast<int>(b.kind);
        if (a.specificity != b.specificity) return a.specificity < b.specificity;
        if (a.profile->isExternalFile != b.profile->isExternalFile)
            return !a.profile->isExternalFile && b.profile->isExternalFile;
        return a.index < b.index;
    });

    for (const auto& entry : matched)
    {
        const auto& profile = *entry.profile;
        if (!profile.inheritGlobal)
        {
            resolved.weaponDatas.clear();
            resolved.weaponGroupQuotas.clear();
            resolved.loadout.reset();
            resolved.player.reset();
            resolved.utility.reset();
            resolved.weaponMenu.reset();
            resolved.antiSpam.reset();
            resolved.parachute.reset();
            resolved.appliedLayers.clear();
        }

        presetStack.clear();
        ApplyBundle(resolved, profile, config, presetStack, 0);
        resolved.appliedLayers.push_back(profile.sourceName);
    }

    // QoL: WarmupPreset automatic overlay
    if (isWarmup && resolved.settings.warmupPreset.has_value() && !TrimAscii(*resolved.settings.warmupPreset).empty())
    {
        std::string wp = TrimAscii(*resolved.settings.warmupPreset);
        if (const auto* presetBundle = FindCaseInsensitive(config.presets, wp))
        {
            presetStack.clear();
            ApplyBundle(resolved, *presetBundle, config, presetStack, 0);
            resolved.appliedLayers.push_back("WarmupPreset [" + wp + "]");
        }
    }

    // QoL: Live runtime preset override (!ss_preset <name>)
    std::string livePreset = TrimAscii(runtimePresetOverride);
    if (!livePreset.empty())
    {
        if (const auto* presetBundle = FindCaseInsensitive(config.presets, livePreset))
        {
            presetStack.clear();
            ApplyBundle(resolved, *presetBundle, config, presetStack, 0);
            resolved.appliedLayers.push_back("LivePreset [" + livePreset + "]");
        }
    }

    return resolved;
}

WeaponRule MapRuleResolver::MergeWeaponRule(const WeaponRule& b, const WeaponRule& o)
{
    WeaponRule m;
    m.enabled = o.enabled.has_value() ? o.enabled : b.enabled;
    m.team = o.clearTeam ? std::nullopt : (o.team.has_value() ? o.team : b.team);
    m.allowInWarmup = o.allowInWarmup.has_value() ? o.allowInWarmup : b.allowInWarmup;
    m.warmupOnly = o.warmupOnly.has_value() ? o.warmupOnly : b.warmupOnly;
    m.minRound = o.clearMinRound ? std::nullopt : (o.minRound.has_value() ? o.minRound : b.minRound);
    m.maxRound = o.clearMaxRound ? std::nullopt : (o.maxRound.has_value() ? o.maxRound : b.maxRound);
    m.disableInPistolRound = o.disableInPistolRound.has_value() ? o.disableInPistolRound : b.disableInPistolRound;
    m.pistolRoundOnly = o.pistolRoundOnly.has_value() ? o.pistolRoundOnly : b.pistolRoundOnly;

    m.clip = o.hasClip ? o.clip : b.clip;
    m.hasClip = b.hasClip || o.hasClip;
    m.ammo = o.hasAmmo ? o.ammo : b.ammo;
    m.hasAmmo = b.hasAmmo || o.hasAmmo;
    m.unlimitedAmmo = o.unlimitedAmmo.has_value() ? o.unlimitedAmmo : b.unlimitedAmmo;
    m.unlimitedClip = o.unlimitedClip.has_value() ? o.unlimitedClip : b.unlimitedClip;
    m.reloadAfterShoot = o.reloadAfterShoot.has_value() ? o.reloadAfterShoot : b.reloadAfterShoot;

    m.price = o.hasPrice ? o.price : b.price;
    m.hasPrice = b.hasPrice || o.hasPrice;
    m.killAward = o.hasKillAward ? o.killAward : b.killAward;
    m.hasKillAward = b.hasKillAward || o.hasKillAward;
    m.cycleTime = o.hasCycleTime ? o.cycleTime : b.cycleTime;
    m.hasCycleTime = b.hasCycleTime || o.hasCycleTime;
    m.maxSpeed = o.hasMaxSpeed ? o.maxSpeed : b.maxSpeed;
    m.hasMaxSpeed = b.hasMaxSpeed || o.hasMaxSpeed;
    m.attackMovespeedFactor = o.hasAttackMovespeedFactor ? o.attackMovespeedFactor : b.attackMovespeedFactor;
    m.hasAttackMovespeedFactor = b.hasAttackMovespeedFactor || o.hasAttackMovespeedFactor;
    m.headshotMultiplier = o.hasHeadshotMultiplier ? o.headshotMultiplier : b.headshotMultiplier;
    m.hasHeadshotMultiplier = b.hasHeadshotMultiplier || o.hasHeadshotMultiplier;
    m.armorRatio = o.hasArmorRatio ? o.armorRatio : b.armorRatio;
    m.hasArmorRatio = b.hasArmorRatio || o.hasArmorRatio;
    m.penetration = o.hasPenetration ? o.penetration : b.penetration;
    m.hasPenetration = b.hasPenetration || o.hasPenetration;
    m.range = o.hasRange ? o.range : b.range;
    m.hasRange = b.hasRange || o.hasRange;
    m.rangeModifier = o.hasRangeModifier ? o.rangeModifier : b.rangeModifier;
    m.hasRangeModifier = b.hasRangeModifier || o.hasRangeModifier;
    m.numBullets = o.hasNumBullets ? o.numBullets : b.numBullets;
    m.hasNumBullets = b.hasNumBullets || o.hasNumBullets;
    m.spread = o.hasSpread ? o.spread : b.spread;
    m.hasSpread = b.hasSpread || o.hasSpread;
    m.inaccuracyStand = o.hasInaccuracyStand ? o.inaccuracyStand : b.inaccuracyStand;
    m.hasInaccuracyStand = b.hasInaccuracyStand || o.hasInaccuracyStand;
    m.inaccuracyCrouch = o.hasInaccuracyCrouch ? o.inaccuracyCrouch : b.inaccuracyCrouch;
    m.hasInaccuracyCrouch = b.hasInaccuracyCrouch || o.hasInaccuracyCrouch;
    m.inaccuracyJump = o.hasInaccuracyJump ? o.inaccuracyJump : b.inaccuracyJump;
    m.hasInaccuracyJump = b.hasInaccuracyJump || o.hasInaccuracyJump;
    m.inaccuracyMove = o.hasInaccuracyMove ? o.inaccuracyMove : b.inaccuracyMove;
    m.hasInaccuracyMove = b.hasInaccuracyMove || o.hasInaccuracyMove;
    m.recoilMagnitude = o.hasRecoilMagnitude ? o.recoilMagnitude : b.recoilMagnitude;
    m.hasRecoilMagnitude = b.hasRecoilMagnitude || o.hasRecoilMagnitude;
    m.recoilAngle = o.hasRecoilAngle ? o.recoilAngle : b.recoilAngle;
    m.hasRecoilAngle = b.hasRecoilAngle || o.hasRecoilAngle;
    m.deployDuration = o.hasDeployDuration ? o.deployDuration : b.deployDuration;
    m.hasDeployDuration = b.hasDeployDuration || o.hasDeployDuration;
    m.isFullAuto = o.isFullAuto.has_value() ? o.isFullAuto : b.isFullAuto;
    m.unzoomsAfterShot = o.unzoomsAfterShot.has_value() ? o.unzoomsAfterShot : b.unzoomsAfterShot;
    m.throwVelocity = o.hasThrowVelocity ? o.throwVelocity : b.throwVelocity;
    m.hasThrowVelocity = b.hasThrowVelocity || o.hasThrowVelocity;
    m.smokeColor = o.hasSmokeColor ? o.smokeColor : b.smokeColor;
    m.hasSmokeColor = b.hasSmokeColor || o.hasSmokeColor;

    m.blockUsing = o.blockUsing.has_value() ? o.blockUsing : b.blockUsing;
    m.ignorePickUpFromBlockUsing = o.ignorePickUpFromBlockUsing.has_value() ? o.ignorePickUpFromBlockUsing : b.ignorePickUpFromBlockUsing;
    m.blockBuy = o.blockBuy.has_value() ? o.blockBuy : b.blockBuy;
    m.blockPickUp = o.blockPickUp.has_value() ? o.blockPickUp : b.blockPickUp;
    m.blockDrop = o.blockDrop.has_value() ? o.blockDrop : b.blockDrop;
    m.autoRemoveDroppedAfterSeconds = o.hasAutoRemoveDropped ? o.autoRemoveDroppedAfterSeconds : b.autoRemoveDroppedAfterSeconds;
    m.hasAutoRemoveDropped = b.hasAutoRemoveDropped || o.hasAutoRemoveDropped;
    m.adminFlagsToIgnoreBlockUsing = o.hasAdminFlags ? o.adminFlagsToIgnoreBlockUsing : b.adminFlagsToIgnoreBlockUsing;
    m.hasAdminFlags = b.hasAdminFlags || o.hasAdminFlags;
    m.weaponQuota = o.hasWeaponQuota ? o.weaponQuota : b.weaponQuota;
    m.hasWeaponQuota = b.hasWeaponQuota || o.hasWeaponQuota;
    m.globalQuota = o.hasGlobalQuota ? o.globalQuota : b.globalQuota;
    m.hasGlobalQuota = b.hasGlobalQuota || o.hasGlobalQuota;

    if (!o.hasWeaponQuota)
        m.mapSpecificQuota = b.mapSpecificQuota;
    for (const auto& kv : o.mapSpecificQuota)
        UpsertCaseInsensitive(m.mapSpecificQuota, kv.first, kv.second);

    m.onlyHeadshot = o.onlyHeadshot.has_value() ? o.onlyHeadshot : b.onlyHeadshot;
    m.oneTapHeadshot = o.oneTapHeadshot.has_value() ? o.oneTapHeadshot : b.oneTapHeadshot;
    m.noScopeOnly = o.noScopeOnly.has_value() ? o.noScopeOnly : b.noScopeOnly;
    m.requireScope = o.requireScope.has_value() ? o.requireScope : b.requireScope;
    m.noScopeDamage = o.hasNoScopeDamage ? o.noScopeDamage : b.noScopeDamage;
    m.hasNoScopeDamage = b.hasNoScopeDamage || o.hasNoScopeDamage;
    m.damage = o.hasDamage ? o.damage : b.damage;
    m.hasDamage = b.hasDamage || o.hasDamage;
    m.headDamage = o.hasHeadDamage ? o.headDamage : b.headDamage;
    m.hasHeadDamage = b.hasHeadDamage || o.hasHeadDamage;
    m.chestDamage = o.hasChestDamage ? o.chestDamage : b.chestDamage;
    m.hasChestDamage = b.hasChestDamage || o.hasChestDamage;
    m.stomachDamage = o.hasStomachDamage ? o.stomachDamage : b.stomachDamage;
    m.hasStomachDamage = b.hasStomachDamage || o.hasStomachDamage;
    m.limbDamage = o.hasLimbDamage ? o.limbDamage : b.limbDamage;
    m.hasLimbDamage = b.hasLimbDamage || o.hasLimbDamage;
    m.distanceDamage = o.hasDistanceDamage ? o.distanceDamage : b.distanceDamage;
    m.hasDistanceDamage = b.hasDistanceDamage || o.hasDistanceDamage;
    m.friendlyFire = o.friendlyFire.has_value() ? o.friendlyFire : b.friendlyFire;
    m.selfDamage = o.selfDamage.has_value() ? o.selfDamage : b.selfDamage;
    m.disableTagging = o.disableTagging.has_value() ? o.disableTagging : b.disableTagging;

    m.refillClipOnKill = o.refillClipOnKill.has_value() ? o.refillClipOnKill : b.refillClipOnKill;
    m.refillAmmoOnKill = o.refillAmmoOnKill.has_value() ? o.refillAmmoOnKill : b.refillAmmoOnKill;
    m.refillOnHeadshotOnly = o.refillOnHeadshotOnly.has_value() ? o.refillOnHeadshotOnly : b.refillOnHeadshotOnly;
    m.healOnKill = o.hasHealOnKill ? o.healOnKill : b.healOnKill;
    m.hasHealOnKill = b.hasHealOnKill || o.hasHealOnKill;
    m.armorOnKill = o.hasArmorOnKill ? o.armorOnKill : b.armorOnKill;
    m.hasArmorOnKill = b.hasArmorOnKill || o.hasArmorOnKill;

    return m;
}

WeaponGroupQuotaRule MapRuleResolver::MergeGroupQuota(const WeaponGroupQuotaRule& b, const WeaponGroupQuotaRule& o)
{
    WeaponGroupQuotaRule m;
    m.groupName = o.groupName.empty() ? b.groupName : o.groupName;
    m.enabled = o.enabled.has_value() ? o.enabled : b.enabled;
    m.weapons = o.hasWeapons ? o.weapons : b.weapons;
    m.hasWeapons = b.hasWeapons || o.hasWeapons;
    m.teamQuota = o.hasTeamQuota ? o.teamQuota : b.teamQuota;
    m.hasTeamQuota = b.hasTeamQuota || o.hasTeamQuota;
    m.globalQuota = o.hasGlobalQuota ? o.globalQuota : b.globalQuota;
    m.hasGlobalQuota = b.hasGlobalQuota || o.hasGlobalQuota;
    m.adminFlagsToBypass = o.hasAdminFlags ? o.adminFlagsToBypass : b.adminFlagsToBypass;
    m.hasAdminFlags = b.hasAdminFlags || o.hasAdminFlags;
    return m;
}

LoadoutRule MapRuleResolver::MergeLoadout(const LoadoutRule& b, const LoadoutRule& o)
{
    LoadoutRule m;
    m.enabled = o.enabled.has_value() ? o.enabled : b.enabled;
    m.stripWeaponsOnSpawn = o.stripWeaponsOnSpawn.has_value() ? o.stripWeaponsOnSpawn : b.stripWeaponsOnSpawn;
    m.preserveKnife = o.preserveKnife.has_value() ? o.preserveKnife : b.preserveKnife;
    m.preserveC4 = o.preserveC4.has_value() ? o.preserveC4 : b.preserveC4;
    m.giveWeapons = o.hasGiveWeapons ? o.giveWeapons : b.giveWeapons;
    m.hasGiveWeapons = b.hasGiveWeapons || o.hasGiveWeapons;
    m.giveWeaponsT = o.hasGiveWeaponsT ? o.giveWeaponsT : b.giveWeaponsT;
    m.hasGiveWeaponsT = b.hasGiveWeaponsT || o.hasGiveWeaponsT;
    m.giveWeaponsCT = o.hasGiveWeaponsCT ? o.giveWeaponsCT : b.giveWeaponsCT;
    m.hasGiveWeaponsCT = b.hasGiveWeaponsCT || o.hasGiveWeaponsCT;
    m.giveWeaponsVip = o.hasGiveWeaponsVip ? o.giveWeaponsVip : b.giveWeaponsVip;
    m.hasGiveWeaponsVip = b.hasGiveWeaponsVip || o.hasGiveWeaponsVip;
    m.vipFlags = o.hasVipFlags ? o.vipFlags : b.vipFlags;
    m.hasVipFlags = b.hasVipFlags || o.hasVipFlags;
    m.selectPrimaryOnSpawn = o.selectPrimaryOnSpawn.has_value() ? o.selectPrimaryOnSpawn : b.selectPrimaryOnSpawn;
    m.respectPlayerMenuSelection = o.respectPlayerMenuSelection.has_value() ? o.respectPlayerMenuSelection : b.respectPlayerMenuSelection;
    return m;
}

PlayerRule MapRuleResolver::MergePlayerRule(const PlayerRule& b, const PlayerRule& o)
{
    PlayerRule m;
    m.enabled = o.enabled.has_value() ? o.enabled : b.enabled;
    m.health = o.hasHealth ? o.health : b.health;
    m.hasHealth = b.hasHealth || o.hasHealth;
    m.maxHealth = o.hasMaxHealth ? o.maxHealth : b.maxHealth;
    m.hasMaxHealth = b.hasMaxHealth || o.hasMaxHealth;
    m.armor = o.hasArmor ? o.armor : b.armor;
    m.hasArmor = b.hasArmor || o.hasArmor;
    m.helmet = o.helmet.has_value() ? o.helmet : b.helmet;
    m.defuser = o.defuser.has_value() ? o.defuser : b.defuser;
    m.gravityScale = o.hasGravityScale ? o.gravityScale : b.gravityScale;
    m.hasGravityScale = b.hasGravityScale || o.hasGravityScale;
    m.velocityModifier = o.hasVelocityModifier ? o.velocityModifier : b.velocityModifier;
    m.hasVelocityModifier = b.hasVelocityModifier || o.hasVelocityModifier;
    m.fallDamageMultiplier = o.hasFallDamageMultiplier ? o.fallDamageMultiplier : b.fallDamageMultiplier;
    m.hasFallDamageMultiplier = b.hasFallDamageMultiplier || o.hasFallDamageMultiplier;
    m.selfDamage = o.selfDamage.has_value() ? o.selfDamage : b.selfDamage;
    m.friendlyFire = o.friendlyFire.has_value() ? o.friendlyFire : b.friendlyFire;
    m.blockAllDrops = o.blockAllDrops.has_value() ? o.blockAllDrops : b.blockAllDrops;
    m.autoRemoveDroppedAfterSeconds = o.hasAutoRemoveDropped ? o.autoRemoveDroppedAfterSeconds : b.autoRemoveDroppedAfterSeconds;
    m.hasAutoRemoveDropped = b.hasAutoRemoveDropped || o.hasAutoRemoveDropped;
    m.healOnKill = o.hasHealOnKill ? o.healOnKill : b.healOnKill;
    m.hasHealOnKill = b.hasHealOnKill || o.hasHealOnKill;
    m.armorOnKill = o.hasArmorOnKill ? o.armorOnKill : b.armorOnKill;
    m.hasArmorOnKill = b.hasArmorOnKill || o.hasArmorOnKill;
    m.maxHealOnKill = o.hasMaxHealOnKill ? o.maxHealOnKill : b.maxHealOnKill;
    m.hasMaxHealOnKill = b.hasMaxHealOnKill || o.hasMaxHealOnKill;
    m.refillClipOnKill = o.refillClipOnKill.has_value() ? o.refillClipOnKill : b.refillClipOnKill;
    m.refillAmmoOnKill = o.refillAmmoOnKill.has_value() ? o.refillAmmoOnKill : b.refillAmmoOnKill;
    m.refillOnHeadshotOnly = o.refillOnHeadshotOnly.has_value() ? o.refillOnHeadshotOnly : b.refillOnHeadshotOnly;
    m.killStreakAnnounce = o.killStreakAnnounce.has_value() ? o.killStreakAnnounce : b.killStreakAnnounce;
    m.killStreakSpeedBonus = o.hasKillStreakSpeedBonus ? o.killStreakSpeedBonus : b.killStreakSpeedBonus;
    m.hasKillStreakSpeedBonus = b.hasKillStreakSpeedBonus || o.hasKillStreakSpeedBonus;
    return m;
}

UtilityRule MapRuleResolver::MergeUtilityRule(const UtilityRule& b, const UtilityRule& o)
{
    UtilityRule m;
    m.enabled = o.enabled.has_value() ? o.enabled : b.enabled;
    m.noTeamFlash = o.noTeamFlash.has_value() ? o.noTeamFlash : b.noTeamFlash;
    m.noSelfFlash = o.noSelfFlash.has_value() ? o.noSelfFlash : b.noSelfFlash;
    m.flashDurationMultiplier = o.hasFlashDurationMultiplier ? o.flashDurationMultiplier : b.flashDurationMultiplier;
    m.hasFlashDurationMultiplier = b.hasFlashDurationMultiplier || o.hasFlashDurationMultiplier;
    m.smokeColor = o.hasSmokeColor ? o.smokeColor : b.smokeColor;
    m.hasSmokeColor = b.hasSmokeColor || o.hasSmokeColor;
    m.throwVelocity = o.hasThrowVelocity ? o.throwVelocity : b.throwVelocity;
    m.hasThrowVelocity = b.hasThrowVelocity || o.hasThrowVelocity;
    m.refillGrenadesAfterSeconds = o.hasRefillGrenadesAfterSeconds ? o.refillGrenadesAfterSeconds : b.refillGrenadesAfterSeconds;
    m.hasRefillGrenadesAfterSeconds = b.hasRefillGrenadesAfterSeconds || o.hasRefillGrenadesAfterSeconds;
    m.refillGrenadesList = o.hasRefillGrenadesList ? o.refillGrenadesList : b.refillGrenadesList;
    m.hasRefillGrenadesList = b.hasRefillGrenadesList || o.hasRefillGrenadesList;
    m.grenadeQuotas = o.hasGrenadeQuotas ? o.grenadeQuotas : b.grenadeQuotas;
    m.hasGrenadeQuotas = b.hasGrenadeQuotas || o.hasGrenadeQuotas;
    return m;
}

WeaponMenuRule MapRuleResolver::MergeWeaponMenuRule(const WeaponMenuRule& b, const WeaponMenuRule& o)
{
    WeaponMenuRule m;
    m.enabled = o.enabled.has_value() ? o.enabled : b.enabled;
    m.mode = o.mode.has_value() ? o.mode : b.mode;
    m.openOnSpawn = o.openOnSpawn.has_value() ? o.openOnSpawn : b.openOnSpawn;
    m.giveImmediatelyOnSelect = o.giveImmediatelyOnSelect.has_value() ? o.giveImmediatelyOnSelect : b.giveImmediatelyOnSelect;
    m.giveImmediatelyGraceSeconds = o.hasGiveImmediatelyGraceSeconds ? o.giveImmediatelyGraceSeconds : b.giveImmediatelyGraceSeconds;
    m.hasGiveImmediatelyGraceSeconds = b.hasGiveImmediatelyGraceSeconds || o.hasGiveImmediatelyGraceSeconds;
    m.stripBeforeGive = o.stripBeforeGive.has_value() ? o.stripBeforeGive : b.stripBeforeGive;
    m.showSameAndRandomOptions = o.showSameAndRandomOptions.has_value() ? o.showSameAndRandomOptions : b.showSameAndRandomOptions;
    m.restrictOtherWeapons = o.restrictOtherWeapons.has_value() ? o.restrictOtherWeapons : b.restrictOtherWeapons;
    m.defaultPrimary = o.hasDefaultPrimary ? o.defaultPrimary : b.defaultPrimary;
    m.hasDefaultPrimary = b.hasDefaultPrimary || o.hasDefaultPrimary;
    m.defaultPistol = o.hasDefaultPistol ? o.defaultPistol : b.defaultPistol;
    m.hasDefaultPistol = b.hasDefaultPistol || o.hasDefaultPistol;
    m.allowedCategories = o.hasAllowedCategories ? o.allowedCategories : b.allowedCategories;
    m.hasAllowedCategories = b.hasAllowedCategories || o.hasAllowedCategories;
    m.allowedWeapons = o.hasAllowedWeapons ? o.allowedWeapons : b.allowedWeapons;
    m.hasAllowedWeapons = b.hasAllowedWeapons || o.hasAllowedWeapons;
    m.excludedWeapons = o.hasExcludedWeapons ? o.excludedWeapons : b.excludedWeapons;
    m.hasExcludedWeapons = b.hasExcludedWeapons || o.hasExcludedWeapons;
    return m;
}

AntiSpamRule MapRuleResolver::MergeAntiSpamRule(const AntiSpamRule& b, const AntiSpamRule& o)
{
    AntiSpamRule m;
    m.enabled = o.enabled.has_value() ? o.enabled : b.enabled;
    m.enableDropSpamProtection = o.enableDropSpamProtection.has_value() ? o.enableDropSpamProtection : b.enableDropSpamProtection;
    m.dropCooldownSeconds = o.hasDropCooldownSeconds ? o.dropCooldownSeconds : b.dropCooldownSeconds;
    m.hasDropCooldownSeconds = b.hasDropCooldownSeconds || o.hasDropCooldownSeconds;
    m.maxDropsInWindow = o.hasMaxDropsInWindow ? o.maxDropsInWindow : b.maxDropsInWindow;
    m.hasMaxDropsInWindow = b.hasMaxDropsInWindow || o.hasMaxDropsInWindow;
    m.dropWindowSeconds = o.hasDropWindowSeconds ? o.dropWindowSeconds : b.dropWindowSeconds;
    m.hasDropWindowSeconds = b.hasDropWindowSeconds || o.hasDropWindowSeconds;
    m.dropPenaltySeconds = o.hasDropPenaltySeconds ? o.dropPenaltySeconds : b.dropPenaltySeconds;
    m.hasDropPenaltySeconds = b.hasDropPenaltySeconds || o.hasDropPenaltySeconds;
    m.allowC4DropAlways = o.allowC4DropAlways.has_value() ? o.allowC4DropAlways : b.allowC4DropAlways;

    m.enableBuySpamProtection = o.enableBuySpamProtection.has_value() ? o.enableBuySpamProtection : b.enableBuySpamProtection;
    m.buyCooldownSeconds = o.hasBuyCooldownSeconds ? o.buyCooldownSeconds : b.buyCooldownSeconds;
    m.hasBuyCooldownSeconds = b.hasBuyCooldownSeconds || o.hasBuyCooldownSeconds;
    m.maxBuysInWindow = o.hasMaxBuysInWindow ? o.maxBuysInWindow : b.maxBuysInWindow;
    m.hasMaxBuysInWindow = b.hasMaxBuysInWindow || o.hasMaxBuysInWindow;
    m.buyWindowSeconds = o.hasBuyWindowSeconds ? o.buyWindowSeconds : b.buyWindowSeconds;
    m.hasBuyWindowSeconds = b.hasBuyWindowSeconds || o.hasBuyWindowSeconds;
    m.buyPenaltySeconds = o.hasBuyPenaltySeconds ? o.buyPenaltySeconds : b.buyPenaltySeconds;
    m.hasBuyPenaltySeconds = b.hasBuyPenaltySeconds || o.hasBuyPenaltySeconds;

    m.enableGroundCleaner = o.enableGroundCleaner.has_value() ? o.enableGroundCleaner : b.enableGroundCleaner;
    m.groundCleanerIntervalSeconds = o.hasGroundCleanerIntervalSeconds ? o.groundCleanerIntervalSeconds : b.groundCleanerIntervalSeconds;
    m.hasGroundCleanerIntervalSeconds = b.hasGroundCleanerIntervalSeconds || o.hasGroundCleanerIntervalSeconds;
    m.groundItemLifetimeSeconds = o.hasGroundItemLifetimeSeconds ? o.groundItemLifetimeSeconds : b.groundItemLifetimeSeconds;
    m.hasGroundItemLifetimeSeconds = b.hasGroundItemLifetimeSeconds || o.hasGroundItemLifetimeSeconds;
    m.grenadeGroundLifetimeSeconds = o.hasGrenadeGroundLifetimeSeconds ? o.grenadeGroundLifetimeSeconds : b.grenadeGroundLifetimeSeconds;
    m.hasGrenadeGroundLifetimeSeconds = b.hasGrenadeGroundLifetimeSeconds || o.hasGrenadeGroundLifetimeSeconds;
    m.maxGroundItemsLimit = o.hasMaxGroundItemsLimit ? o.maxGroundItemsLimit : b.maxGroundItemsLimit;
    m.hasMaxGroundItemsLimit = b.hasMaxGroundItemsLimit || o.hasMaxGroundItemsLimit;
    m.cleanOnRoundStart = o.cleanOnRoundStart.has_value() ? o.cleanOnRoundStart : b.cleanOnRoundStart;
    m.cleanOnRoundEnd = o.cleanOnRoundEnd.has_value() ? o.cleanOnRoundEnd : b.cleanOnRoundEnd;
    m.cleanDecoyProjectiles = o.cleanDecoyProjectiles.has_value() ? o.cleanDecoyProjectiles : b.cleanDecoyProjectiles;
    m.maxDecoyProjectilesLimit = o.hasMaxDecoyProjectilesLimit ? o.maxDecoyProjectilesLimit : b.maxDecoyProjectilesLimit;
    m.hasMaxDecoyProjectilesLimit = b.hasMaxDecoyProjectilesLimit || o.hasMaxDecoyProjectilesLimit;
    m.protectedWeapons = o.hasProtectedWeapons ? o.protectedWeapons : b.protectedWeapons;
    m.hasProtectedWeapons = b.hasProtectedWeapons || o.hasProtectedWeapons;

    m.notifyPlayerOnBlock = o.notifyPlayerOnBlock.has_value() ? o.notifyPlayerOnBlock : b.notifyPlayerOnBlock;
    m.warningCooldownSeconds = o.hasWarningCooldownSeconds ? o.warningCooldownSeconds : b.warningCooldownSeconds;
    m.hasWarningCooldownSeconds = b.hasWarningCooldownSeconds || o.hasWarningCooldownSeconds;
    m.dropSpamWarningMessage = o.dropSpamWarningMessage.has_value() ? o.dropSpamWarningMessage : b.dropSpamWarningMessage;
    m.buySpamWarningMessage = o.buySpamWarningMessage.has_value() ? o.buySpamWarningMessage : b.buySpamWarningMessage;
    m.adminPermission = o.adminPermission.has_value() ? o.adminPermission : b.adminPermission;
    return m;
}

ParachuteRule MapRuleResolver::MergeParachuteRule(const ParachuteRule& b, const ParachuteRule& o)
{
    ParachuteRule m;
    m.enabled = o.enabled.has_value() ? o.enabled : b.enabled;
    m.fallSpeed = o.hasFallSpeed ? o.fallSpeed : b.fallSpeed;
    m.hasFallSpeed = b.hasFallSpeed || o.hasFallSpeed;
    m.linear = o.linear.has_value() ? o.linear : b.linear;
    m.model = o.hasModel ? o.model : b.model;
    m.hasModel = b.hasModel || o.hasModel;
    m.decrease = o.hasDecrease ? o.decrease : b.decrease;
    m.hasDecrease = b.hasDecrease || o.hasDecrease;
    m.adminFlag = o.hasAdminFlag ? o.adminFlag : b.adminFlag;
    m.hasAdminFlag = b.hasAdminFlag || o.hasAdminFlag;
    m.disableWhenCarryingHostage = o.disableWhenCarryingHostage.has_value()
                                       ? o.disableWhenCarryingHostage
                                       : b.disableWhenCarryingHostage;
    return m;
}

bool MapRuleResolver::IsRuleActiveForContext(
    const WeaponRule& rule,
    int playerTeam,
    bool isWarmup,
    int roundNumber,
    bool isPistolRound)
{
    if (rule.enabled == false)
        return false;

    if (rule.team.has_value() && !TrimAscii(*rule.team).empty())
    {
        std::string t = TrimAscii(*rule.team);
        if (EqualsIgnoreCase(t, "T") && playerTeam != TeamConst::T)
            return false;
        if (EqualsIgnoreCase(t, "CT") && playerTeam != TeamConst::CT)
            return false;
    }

    if (rule.warmupOnly == true && !isWarmup)
        return false;
    if (rule.allowInWarmup == false && isWarmup)
        return false;
    if (rule.pistolRoundOnly == true && !isPistolRound)
        return false;
    if (rule.disableInPistolRound == true && isPistolRound)
        return false;
    if (rule.minRound.has_value() && roundNumber < *rule.minRound)
        return false;
    if (rule.maxRound.has_value() && roundNumber > *rule.maxRound)
        return false;
    return true;
}

bool MapRuleResolver::TryParseDamageFormula(std::string_view formula, char& outOp, float& outOperand)
{
    outOp = 0;
    outOperand = 0.0f;
    std::string s = TrimAscii(formula);
    if (s.empty())
        return false;

    char first = s[0];
    if (first == '+' || first == '-' || first == '*' || first == '/' || first == '=')
    {
        std::string rest = TrimAscii(std::string_view(s).substr(1));
        if (rest.empty())
            return false;
        char* end = nullptr;
        float val = std::strtof(rest.c_str(), &end);
        if (end != rest.c_str() + rest.size() || !std::isfinite(val))
            return false;
        outOp = first;
        outOperand = val;
        return true;
    }

    if (std::isdigit(static_cast<unsigned char>(first)) || first == '.')
    {
        char* end = nullptr;
        float val = std::strtof(s.c_str(), &end);
        if (end == s.c_str() + s.size() && std::isfinite(val))
        {
            outOp = '=';
            outOperand = val;
            return true;
        }
    }

    return false;
}

float MapRuleResolver::ApplyDamageFormula(float baseDamage, std::string_view formula)
{
    char op = 0;
    float operand = 0.0f;
    if (!TryParseDamageFormula(formula, op, operand))
        return baseDamage;

    float computed = baseDamage;
    switch (op)
    {
        case '=': computed = operand; break;
        case '+': computed = baseDamage + operand; break;
        case '-': computed = baseDamage - operand; break;
        case '*': computed = baseDamage * operand; break;
        case '/': computed = std::fabs(operand) < 1e-6f ? baseDamage : baseDamage / operand; break;
        default: break;
    }

    return std::isfinite(computed) ? std::max(0.0f, computed) : baseDamage;
}

float MapRuleResolver::ApplyDistanceDamage(float baseDamage, std::string_view distanceSpec, float distanceMeters)
{
    std::string spec = TrimAscii(distanceSpec);
    if (spec.empty() || !std::isfinite(distanceMeters) || distanceMeters < 0.0f)
        return baseDamage;

    size_t pos = 0;
    while (pos < spec.size())
    {
        size_t sep = spec.find_first_of(";|", pos);
        std::string seg = TrimAscii(sep == std::string::npos
                                        ? std::string_view(spec).substr(pos)
                                        : std::string_view(spec).substr(pos, sep - pos));
        pos = (sep == std::string::npos) ? spec.size() : sep + 1;

        if (seg.empty())
            continue;

        size_t colon = seg.find(':');
        if (colon == std::string::npos || colon == 0 || colon + 1 >= seg.size())
            continue;

        std::string rangePart = TrimAscii(std::string_view(seg).substr(0, colon));
        std::string formulaPart = TrimAscii(std::string_view(seg).substr(colon + 1));
        if (MatchesDistanceRange(rangePart, distanceMeters))
            return ApplyDamageFormula(baseDamage, formulaPart);
    }

    return baseDamage;
}

bool MapRuleResolver::ShouldBlockDamageForHeadshotOnly(std::optional<bool> onlyHeadshot, int actualHitGroup)
{
    return onlyHeadshot == true && actualHitGroup != HitGroupConst::Head;
}

std::optional<std::string> MapRuleResolver::SelectHitGroupFormula(const WeaponRule& rule, int hitGroup)
{
    switch (hitGroup)
    {
        case HitGroupConst::Head: return rule.headDamage;
        case HitGroupConst::Chest: return rule.chestDamage;
        case HitGroupConst::Stomach: return rule.stomachDamage;
        case HitGroupConst::LeftArm:
        case HitGroupConst::RightArm:
        case HitGroupConst::LeftLeg:
        case HitGroupConst::RightLeg:
            return rule.limbDamage;
        default:
            return std::nullopt;
    }
}

DamageEvaluationResult MapRuleResolver::EvaluateWeaponDamage(
    const WeaponRule* weaponRule,
    const PlayerRule* playerRule,
    float currentDamage,
    int hitGroup,
    bool isSelfDamage,
    bool isTeammate,
    bool attackerIsScoped,
    float distanceMeters,
    bool isFallDamage)
{
    if (isFallDamage && (!playerRule || playerRule->enabled != false) && playerRule && playerRule->fallDamageMultiplier.has_value())
    {
        float scaledFall = std::max(0.0f, currentDamage * (*playerRule->fallDamageMultiplier));
        if (scaledFall <= 0.0001f)
            return {true, 0.0f};
        return {false, scaledFall};
    }

    std::optional<bool> effectiveSelf = weaponRule && weaponRule->selfDamage.has_value()
                                            ? weaponRule->selfDamage
                                            : ((playerRule && playerRule->enabled != false) ? playerRule->selfDamage : std::nullopt);
    if (isSelfDamage && effectiveSelf == false)
        return {true, 0.0f};

    std::optional<bool> effectiveFF = weaponRule && weaponRule->friendlyFire.has_value()
                                          ? weaponRule->friendlyFire
                                          : ((playerRule && playerRule->enabled != false) ? playerRule->friendlyFire : std::nullopt);
    if (!isSelfDamage && isTeammate && effectiveFF == false)
        return {true, 0.0f};

    if (!weaponRule)
        return {false, currentDamage};

    if (weaponRule->noScopeOnly == true && attackerIsScoped)
        return {true, 0.0f};

    if (weaponRule->requireScope == true && !attackerIsScoped)
        return {true, 0.0f};

    if (ShouldBlockDamageForHeadshotOnly(weaponRule->onlyHeadshot, hitGroup))
        return {true, 0.0f};

    float updated = currentDamage;
    if (weaponRule->damage.has_value() && !weaponRule->damage->empty())
        updated = ApplyDamageFormula(updated, *weaponRule->damage);

    if (auto hgFormula = SelectHitGroupFormula(*weaponRule, hitGroup); hgFormula.has_value() && !hgFormula->empty())
        updated = ApplyDamageFormula(updated, *hgFormula);

    if (!attackerIsScoped && weaponRule->noScopeDamage.has_value() && !weaponRule->noScopeDamage->empty())
        updated = ApplyDamageFormula(updated, *weaponRule->noScopeDamage);

    if (weaponRule->distanceDamage.has_value() && !weaponRule->distanceDamage->empty())
        updated = ApplyDistanceDamage(updated, *weaponRule->distanceDamage, distanceMeters);

    if (weaponRule->oneTapHeadshot == true && hitGroup == HitGroupConst::Head)
        updated = std::max(updated, 200.0f);

    return {false, std::max(0.0f, updated)};
}

std::optional<int> MapRuleResolver::ResolveThresholdQuota(const QuotaTable& quotaTable, int playerCount)
{
    if (quotaTable.empty())
        return std::nullopt;

    int maxAllowed = 0;
    bool matched = false;
    for (const auto& kv : quotaTable)
    {
        if (playerCount >= kv.first)
        {
            if (!matched || kv.second > maxAllowed)
            {
                maxAllowed = kv.second;
                matched = true;
            }
        }
    }
    return matched ? maxAllowed : 0;
}

std::optional<int> MapRuleResolver::ResolveQuotaLimit(
    const QuotaTable& globalQuota,
    const std::map<std::string, QuotaTable>& mapSpecificQuota,
    std::string_view mapName,
    int teamPlayerCount)
{
    std::string normalizedMap = NormalizeMapName(mapName);
    if (!normalizedMap.empty())
    {
        if (const auto* mapTable = FindCaseInsensitive(mapSpecificQuota, normalizedMap); mapTable && !mapTable->empty())
            return ResolveThresholdQuota(*mapTable, teamPlayerCount);
    }

    if (!globalQuota.empty())
        return ResolveThresholdQuota(globalQuota, teamPlayerCount);

    return std::nullopt;
}

bool MapRuleResolver::EvaluateAcquireRestriction(
    bool hasBypassPermission,
    bool blockUsing,
    bool ignorePickUpFromBlockUsing,
    bool isPickUp,
    std::optional<int> activeTeamQuotaLimit,
    int currentTeamWeaponCount,
    bool blockBuy,
    bool blockPickUp,
    std::optional<int> activeGlobalQuotaLimit,
    int currentGlobalWeaponCount,
    bool groupQuotaExceeded,
    bool menuRestricted)
{
    if (hasBypassPermission)
        return false;
    if (menuRestricted)
        return true;
    if (blockBuy && !isPickUp)
        return true;
    if (blockPickUp && isPickUp)
        return true;
    if (blockUsing)
        return !(ignorePickUpFromBlockUsing && isPickUp);
    if (activeTeamQuotaLimit.has_value() && currentTeamWeaponCount >= *activeTeamQuotaLimit)
        return true;
    if (activeGlobalQuotaLimit.has_value() && currentGlobalWeaponCount >= *activeGlobalQuotaLimit)
        return true;
    if (groupQuotaExceeded)
        return true;
    return false;
}

bool MapRuleResolver::TryParseColorRgb(std::string_view spec, int ownerTeam, RgbColor& outColor)
{
    std::string s = TrimAscii(spec);
    if (s.empty())
        return false;

    if (EqualsIgnoreCase(s, "team"))
    {
        if (ownerTeam == TeamConst::CT)
            outColor = {60.0f, 145.0f, 255.0f};
        else if (ownerTeam == TeamConst::T)
            outColor = {255.0f, 165.0f, 45.0f};
        else
            outColor = {200.0f, 200.0f, 200.0f};
        return true;
    }

    if (EqualsIgnoreCase(s, "random"))
    {
        static thread_local std::mt19937 rng{std::random_device{}()};
        std::uniform_int_distribution<int> dist(30, 255);
        outColor = {static_cast<float>(dist(rng)), static_cast<float>(dist(rng)), static_cast<float>(dist(rng))};
        return true;
    }

    if (s.size() == 7 && s[0] == '#')
    {
        auto parseHex = [](char hi, char lo, uint8_t& outByte) -> bool {
            auto hexVal = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            int h = hexVal(hi);
            int l = hexVal(lo);
            if (h < 0 || l < 0)
                return false;
            outByte = static_cast<uint8_t>((h << 4) | l);
            return true;
        };
        uint8_t r = 0, g = 0, b = 0;
        if (parseHex(s[1], s[2], r) && parseHex(s[3], s[4], g) && parseHex(s[5], s[6], b))
        {
            outColor = {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b)};
            return true;
        }
    }

    std::vector<std::string> parts;
    size_t i = 0;
    while (i < s.size())
    {
        while (i < s.size() && (s[i] == ' ' || s[i] == ',' || s[i] == ';'))
            ++i;
        size_t start = i;
        while (i < s.size() && s[i] != ' ' && s[i] != ',' && s[i] != ';')
            ++i;
        if (i > start)
            parts.push_back(s.substr(start, i - start));
    }

    if (parts.size() == 3)
    {
        char* e0 = nullptr;
        char* e1 = nullptr;
        char* e2 = nullptr;
        float r = std::strtof(parts[0].c_str(), &e0);
        float g = std::strtof(parts[1].c_str(), &e1);
        float b = std::strtof(parts[2].c_str(), &e2);
        if (e0 == parts[0].c_str() + parts[0].size() &&
            e1 == parts[1].c_str() + parts[1].size() &&
            e2 == parts[2].c_str() + parts[2].size() &&
            std::isfinite(r) && std::isfinite(g) && std::isfinite(b))
        {
            outColor = {std::clamp(r, 0.0f, 255.0f), std::clamp(g, 0.0f, 255.0f), std::clamp(b, 0.0f, 255.0f)};
            return true;
        }
    }

    return false;
}

MenuWeaponListsResult MapRuleResolver::ResolveMenuWeaponLists(
    const WeaponMenuRule* menu,
    const ResolvedMapConfig& resolved,
    bool hasBypass)
{
    MenuWeaponListsResult res;
    if (!menu || menu->enabled == false)
    {
        res.effectiveMode = "Disabled";
        return res;
    }

    std::string mode = (!menu->mode.has_value() || TrimAscii(*menu->mode).empty())
                           ? "Full"
                           : TrimAscii(*menu->mode);
    res.effectiveMode = mode;

    bool includePrimary = !EqualsIgnoreCase(mode, "PistolOnly") && !EqualsIgnoreCase(mode, "PistolsOnly");
    bool includePistol = !EqualsIgnoreCase(mode, "PrimaryOnly") && !EqualsIgnoreCase(mode, "RiflesOnly");

    auto isBlockedByMapRule = [&](const std::string& classname) -> bool {
        if (hasBypass)
            return false;
        const WeaponRule* rule = resolved.FindWeaponRule(classname);
        if (!rule || rule->enabled == false)
            return false;
        if (rule->blockUsing == true)
            return true;
        if (rule->blockBuy == true && rule->blockPickUp == true)
            return true;
        return false;
    };

    if (!menu->allowedWeapons.empty())
    {
        for (const std::string& raw : menu->allowedWeapons)
        {
            std::string weapon = TrimAscii(raw);
            if (weapon.empty() || ContainsStringCI(menu->excludedWeapons, weapon) || isBlockedByMapRule(weapon))
                continue;

            if (WeaponCatalog::IsPistolWeapon(weapon))
            {
                if (includePistol && !ContainsStringCI(res.pistols, weapon))
                    res.pistols.push_back(weapon);
            }
            else
            {
                if (includePrimary && !ContainsStringCI(res.primaries, weapon))
                    res.primaries.push_back(weapon);
            }
        }
        return res;
    }

    bool filterByCategories = !menu->allowedCategories.empty();
    for (const auto& entry : WeaponCatalog::All())
    {
        if (entry.slotCategory != WeaponSlotCategory::Primary &&
            entry.slotCategory != WeaponSlotCategory::Pistol)
            continue;

        if (ContainsStringCI(menu->excludedWeapons, entry.classname) || isBlockedByMapRule(entry.classname))
            continue;

        if (filterByCategories)
        {
            bool catOk = ContainsStringCI(menu->allowedCategories, entry.groupName) ||
                         (entry.slotCategory == WeaponSlotCategory::Primary &&
                          ContainsStringCI(menu->allowedCategories, "primary"));
            if (!catOk)
                continue;
        }

        if (entry.slotCategory == WeaponSlotCategory::Primary && includePrimary)
            res.primaries.emplace_back(entry.classname);
        else if (entry.slotCategory == WeaponSlotCategory::Pistol && includePistol)
            res.pistols.emplace_back(entry.classname);
    }

    return res;
}

bool MapRuleResolver::IsWeaponAllowedByMenu(
    const WeaponMenuRule* menu,
    const ResolvedMapConfig& resolved,
    std::string_view weaponName)
{
    if (!menu || menu->enabled == false || menu->restrictOtherWeapons != true)
        return true;

    if (WeaponCatalog::IsKnifeClassname(weaponName) || EqualsIgnoreCase(weaponName, "weapon_c4"))
        return true;

    auto lists = ResolveMenuWeaponLists(menu, resolved, false);
    return ContainsStringCI(lists.primaries, weaponName) ||
           ContainsStringCI(lists.pistols, weaponName);
}

} // namespace sourcesystem
