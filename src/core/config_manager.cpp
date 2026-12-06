#include "core/config_manager.h"
#include "core/map_rule_resolver.h"
#include "core/weapon_catalog.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace fs = std::filesystem;

namespace sourcesystem
{

namespace
{

bool TryGetBool(const JsonValue* v, bool& out)
{
    if (!v || v->IsNull())
        return false;
    if (v->IsBool())
    {
        out = v->AsBool();
        return true;
    }
    if (v->IsString())
    {
        std::string s = ToLowerAscii(TrimAscii(v->AsString()));
        if (s == "true" || s == "1") { out = true; return true; }
        if (s == "false" || s == "0") { out = false; return true; }
    }
    if (v->IsNumber())
    {
        out = v->AsDouble() != 0.0;
        return true;
    }
    return false;
}

bool TryGetInt(const JsonValue* v, int& out)
{
    if (!v || v->IsNull())
        return false;
    if (v->IsNumber())
    {
        out = static_cast<int>(std::llround(v->AsDouble()));
        return true;
    }
    if (v->IsString())
    {
        std::string s = TrimAscii(v->AsString());
        if (s.empty())
            return false;
        char* end = nullptr;
        long val = std::strtol(s.c_str(), &end, 10);
        if (end == s.c_str() + s.size())
        {
            out = static_cast<int>(val);
            return true;
        }
    }
    return false;
}

bool TryGetFloat(const JsonValue* v, float& out)
{
    if (!v || v->IsNull())
        return false;
    if (v->IsNumber())
    {
        double d = v->AsDouble();
        if (std::isfinite(d))
        {
            out = static_cast<float>(d);
            return true;
        }
        return false;
    }
    if (v->IsString())
    {
        std::string s = TrimAscii(v->AsString());
        if (s.empty())
            return false;
        char* end = nullptr;
        float val = std::strtof(s.c_str(), &end);
        if (end == s.c_str() + s.size() && std::isfinite(val))
        {
            out = val;
            return true;
        }
    }
    return false;
}

std::vector<std::string> ParseStringList(const JsonValue* v)
{
    std::vector<std::string> out;
    if (!v || !v->IsArray())
        return out;
    for (const auto& item : v->AsArray())
    {
        if (item.IsString())
        {
            std::string t = TrimAscii(item.AsString());
            if (!t.empty())
                out.push_back(std::move(t));
        }
    }
    return out;
}

QuotaTable ParseQuotaTable(const JsonValue* v)
{
    QuotaTable out;
    if (!v || !v->IsObject())
        return out;
    for (const auto& kv : v->AsObject())
    {
        std::string k = TrimAscii(kv.first);
        char* end = nullptr;
        long threshold = std::strtol(k.c_str(), &end, 10);
        int limit = 0;
        if (!k.empty() && end == k.c_str() + k.size() && TryGetInt(&kv.second, limit))
            out[static_cast<int>(threshold)] = limit;
    }
    return out;
}

void ParseIntOptWithMin(const JsonValue* obj, std::string_view key, int minAllowed, std::optional<int>& field, bool& hasFlag)
{
    const JsonValue* v = obj->FindCI(key);
    if (!v)
        return;
    hasFlag = true;
    if (IsResetToken(*v))
    {
        field.reset();
        return;
    }
    int parsed = 0;
    if (TryGetInt(v, parsed) && parsed >= minAllowed)
        field = parsed;
    else
        field.reset();
}

void ParseFloatOptWithMin(const JsonValue* obj, std::string_view key, float minAllowed, std::optional<float>& field, bool& hasFlag)
{
    const JsonValue* v = obj->FindCI(key);
    if (!v)
        return;
    hasFlag = true;
    if (IsResetToken(*v))
    {
        field.reset();
        return;
    }
    float parsed = 0.0f;
    if (TryGetFloat(v, parsed) && parsed >= minAllowed)
        field = parsed;
    else
        field.reset();
}

void ParseStringOpt(const JsonValue* obj, std::string_view key, std::optional<std::string>& field, bool& hasFlag)
{
    const JsonValue* v = obj->FindCI(key);
    if (!v)
        return;
    hasFlag = true;
    if (IsResetToken(*v))
    {
        field.reset();
        return;
    }
    if (v->IsString())
    {
        std::string s = TrimAscii(v->AsString());
        if (s.empty()) field.reset();
        else field = std::move(s);
    }
    else if (v->IsNumber())
    {
        char buf[32];
        double d = v->AsDouble();
        if (std::floor(d) == d)
            std::snprintf(buf, sizeof(buf), "%.0f", d);
        else
            std::snprintf(buf, sizeof(buf), "%.4g", d);
        field = std::string(buf);
    }
}

void ParseBoolOpt(const JsonValue* obj, std::string_view key, std::optional<bool>& field)
{
    const JsonValue* v = obj->FindCI(key);
    if (!v)
        return;
    if (v->IsNull())
    {
        field.reset();
        return;
    }
    bool b = false;
    if (TryGetBool(v, b))
        field = b;
}

GeneralSettings ParseGeneralSettings(const JsonValue& obj)
{
    GeneralSettings s;
    if (const auto* v = obj.FindCI("Prefix"); v && v->IsString()) s.prefix = v->AsString();
    if (const auto* v = obj.FindCI("AnnounceMapRulesOnRoundStart"))
    {
        bool b = false;
        if (TryGetBool(v, b)) s.announceMapRulesOnRoundStart = b;
    }
    if (const auto* v = obj.FindCI("AnnouncementMode"); v && v->IsString()) s.announcementMode = TrimAscii(v->AsString());
    if (const auto* v = obj.FindCI("ApplyLoadoutToBots"))
    {
        bool b = false;
        if (TryGetBool(v, b)) s.applyLoadoutToBots = b;
    }
    if (const auto* v = obj.FindCI("UseCustomHudMenu"))
    {
        bool b = false;
        if (TryGetBool(v, b)) s.useCustomHudMenu = b;
    }
    if (const auto* v = obj.FindCI("HudMenuPosition"); v && v->IsString()) s.hudMenuPosition = TrimAscii(v->AsString());
    if (const auto* v = obj.FindCI("WarmupPreset"); v && v->IsString()) s.warmupPreset = TrimAscii(v->AsString());
    if (const auto* v = obj.FindCI("EnableQuickWeaponShortcuts"))
    {
        bool b = false;
        if (TryGetBool(v, b)) s.enableQuickWeaponShortcuts = b;
    }
    if (const auto* v = obj.FindCI("EnableCookiesPersistence"))
    {
        bool b = false;
        if (TryGetBool(v, b)) s.enableCookiesPersistence = b;
    }
    if (const auto* v = obj.FindCI("DefaultLanguage"); v && v->IsString()) s.defaultLanguage = TrimAscii(v->AsString());
    return s;
}

WeaponRule ParseWeaponRule(const JsonValue& obj)
{
    WeaponRule r;
    if (!obj.IsObject())
        return r;

    ParseBoolOpt(&obj, "Enabled", r.enabled);

    if (const auto* v = obj.FindCI("Team"))
    {
        if (IsResetToken(*v)) r.clearTeam = true;
        else if (v->IsString()) r.team = TrimAscii(v->AsString());
    }
    ParseBoolOpt(&obj, "AllowInWarmup", r.allowInWarmup);
    ParseBoolOpt(&obj, "WarmupOnly", r.warmupOnly);

    if (const auto* v = obj.FindCI("MinRound"))
    {
        if (IsResetToken(*v)) r.clearMinRound = true;
        else { int x = 0; if (TryGetInt(v, x)) r.minRound = x; }
    }
    if (const auto* v = obj.FindCI("MaxRound"))
    {
        if (IsResetToken(*v)) r.clearMaxRound = true;
        else { int x = 0; if (TryGetInt(v, x)) r.maxRound = x; }
    }
    ParseBoolOpt(&obj, "DisableInPistolRound", r.disableInPistolRound);
    ParseBoolOpt(&obj, "PistolRoundOnly", r.pistolRoundOnly);

    ParseIntOptWithMin(&obj, "Clip", 0, r.clip, r.hasClip);
    ParseIntOptWithMin(&obj, "Ammo", 0, r.ammo, r.hasAmmo);
    ParseBoolOpt(&obj, "UnlimitedAmmo", r.unlimitedAmmo);
    ParseBoolOpt(&obj, "UnlimitedClip", r.unlimitedClip);
    ParseBoolOpt(&obj, "ReloadAfterShoot", r.reloadAfterShoot);

    ParseIntOptWithMin(&obj, "Price", 0, r.price, r.hasPrice);
    ParseIntOptWithMin(&obj, "KillAward", 0, r.killAward, r.hasKillAward);
    ParseFloatOptWithMin(&obj, "CycleTime", 0.01f, r.cycleTime, r.hasCycleTime);
    ParseFloatOptWithMin(&obj, "MaxSpeed", 1.0f, r.maxSpeed, r.hasMaxSpeed);
    ParseFloatOptWithMin(&obj, "AttackMovespeedFactor", 0.0f, r.attackMovespeedFactor, r.hasAttackMovespeedFactor);
    ParseFloatOptWithMin(&obj, "HeadshotMultiplier", 0.0f, r.headshotMultiplier, r.hasHeadshotMultiplier);
    ParseFloatOptWithMin(&obj, "ArmorRatio", 0.0f, r.armorRatio, r.hasArmorRatio);
    ParseFloatOptWithMin(&obj, "Penetration", 0.0f, r.penetration, r.hasPenetration);
    ParseFloatOptWithMin(&obj, "Range", 1.0f, r.range, r.hasRange);
    ParseFloatOptWithMin(&obj, "RangeModifier", 0.0f, r.rangeModifier, r.hasRangeModifier);
    ParseIntOptWithMin(&obj, "NumBullets", 1, r.numBullets, r.hasNumBullets);
    ParseFloatOptWithMin(&obj, "Spread", 0.0f, r.spread, r.hasSpread);
    ParseFloatOptWithMin(&obj, "InaccuracyStand", 0.0f, r.inaccuracyStand, r.hasInaccuracyStand);
    ParseFloatOptWithMin(&obj, "InaccuracyCrouch", 0.0f, r.inaccuracyCrouch, r.hasInaccuracyCrouch);
    ParseFloatOptWithMin(&obj, "InaccuracyJump", 0.0f, r.inaccuracyJump, r.hasInaccuracyJump);
    ParseFloatOptWithMin(&obj, "InaccuracyMove", 0.0f, r.inaccuracyMove, r.hasInaccuracyMove);
    ParseFloatOptWithMin(&obj, "RecoilMagnitude", 0.0f, r.recoilMagnitude, r.hasRecoilMagnitude);
    ParseFloatOptWithMin(&obj, "RecoilAngle", -360.0f, r.recoilAngle, r.hasRecoilAngle);
    ParseFloatOptWithMin(&obj, "DeployDuration", 0.0f, r.deployDuration, r.hasDeployDuration);
    ParseBoolOpt(&obj, "IsFullAuto", r.isFullAuto);
    ParseBoolOpt(&obj, "UnzoomsAfterShot", r.unzoomsAfterShot);
    ParseFloatOptWithMin(&obj, "ThrowVelocity", 1.0f, r.throwVelocity, r.hasThrowVelocity);
    ParseStringOpt(&obj, "SmokeColor", r.smokeColor, r.hasSmokeColor);

    ParseBoolOpt(&obj, "BlockUsing", r.blockUsing);
    ParseBoolOpt(&obj, "IgnorePickUpFromBlockUsing", r.ignorePickUpFromBlockUsing);
    ParseBoolOpt(&obj, "BlockBuy", r.blockBuy);
    ParseBoolOpt(&obj, "BlockPickUp", r.blockPickUp);
    ParseBoolOpt(&obj, "BlockDrop", r.blockDrop);
    ParseFloatOptWithMin(&obj, "AutoRemoveDroppedAfterSeconds", 0.0f, r.autoRemoveDroppedAfterSeconds, r.hasAutoRemoveDropped);

    if (const auto* v = obj.FindCI("AdminFlagsToIgnoreBlockUsing"))
    {
        r.hasAdminFlags = true;
        if (!IsResetToken(*v))
            r.adminFlagsToIgnoreBlockUsing = ParseStringList(v);
    }

    if (const auto* v = obj.FindCI("WeaponQuota"))
    {
        r.hasWeaponQuota = true;
        if (!IsResetToken(*v))
            r.weaponQuota = ParseQuotaTable(v);
    }

    if (const auto* v = obj.FindCI("GlobalQuota"))
    {
        r.hasGlobalQuota = true;
        if (!IsResetToken(*v))
            r.globalQuota = ParseQuotaTable(v);
    }

    if (const auto* v = obj.FindCI("MapSpecificQuota"); v && v->IsObject())
    {
        for (const auto& kv : v->AsObject())
        {
            std::string m = MapRuleResolver::NormalizeMapName(kv.first);
            if (!m.empty())
                r.mapSpecificQuota[m] = ParseQuotaTable(&kv.second);
        }
    }

    ParseBoolOpt(&obj, "OnlyHeadshot", r.onlyHeadshot);
    ParseBoolOpt(&obj, "OneTapHeadshot", r.oneTapHeadshot);
    ParseBoolOpt(&obj, "NoScopeOnly", r.noScopeOnly);
    ParseBoolOpt(&obj, "RequireScope", r.requireScope);
    ParseStringOpt(&obj, "NoScopeDamage", r.noScopeDamage, r.hasNoScopeDamage);
    ParseStringOpt(&obj, "Damage", r.damage, r.hasDamage);
    ParseStringOpt(&obj, "HeadDamage", r.headDamage, r.hasHeadDamage);
    ParseStringOpt(&obj, "ChestDamage", r.chestDamage, r.hasChestDamage);
    ParseStringOpt(&obj, "StomachDamage", r.stomachDamage, r.hasStomachDamage);
    ParseStringOpt(&obj, "LimbDamage", r.limbDamage, r.hasLimbDamage);
    ParseStringOpt(&obj, "DistanceDamage", r.distanceDamage, r.hasDistanceDamage);
    ParseBoolOpt(&obj, "FriendlyFire", r.friendlyFire);
    ParseBoolOpt(&obj, "SelfDamage", r.selfDamage);
    ParseBoolOpt(&obj, "DisableTagging", r.disableTagging);

    ParseBoolOpt(&obj, "RefillClipOnKill", r.refillClipOnKill);
    ParseBoolOpt(&obj, "RefillAmmoOnKill", r.refillAmmoOnKill);
    ParseBoolOpt(&obj, "RefillOnHeadshotOnly", r.refillOnHeadshotOnly);
    ParseIntOptWithMin(&obj, "HealOnKill", 0, r.healOnKill, r.hasHealOnKill);
    ParseIntOptWithMin(&obj, "ArmorOnKill", 0, r.armorOnKill, r.hasArmorOnKill);

    return r;
}

WeaponGroupQuotaRule ParseGroupQuota(const std::string& groupName, const JsonValue& obj)
{
    WeaponGroupQuotaRule g;
    g.groupName = groupName;
    if (!obj.IsObject())
        return g;

    bool hasExplicitSubfields = obj.FindCI("TeamQuota") || obj.FindCI("GlobalQuota") ||
                                obj.FindCI("Weapons") || obj.FindCI("Enabled") ||
                                obj.FindCI("AdminFlagsToBypass");

    if (!hasExplicitSubfields)
    {
        // Shorthand: {"heavy": {"0": 1}}
        g.hasTeamQuota = true;
        g.teamQuota = ParseQuotaTable(&obj);
        return g;
    }

    ParseBoolOpt(&obj, "Enabled", g.enabled);
    if (const auto* v = obj.FindCI("Weapons"))
    {
        g.hasWeapons = true;
        if (!IsResetToken(*v))
            g.weapons = ParseStringList(v);
    }
    if (const auto* v = obj.FindCI("TeamQuota"))
    {
        g.hasTeamQuota = true;
        if (!IsResetToken(*v))
            g.teamQuota = ParseQuotaTable(v);
    }
    if (const auto* v = obj.FindCI("GlobalQuota"))
    {
        g.hasGlobalQuota = true;
        if (!IsResetToken(*v))
            g.globalQuota = ParseQuotaTable(v);
    }
    if (const auto* v = obj.FindCI("AdminFlagsToBypass"))
    {
        g.hasAdminFlags = true;
        if (!IsResetToken(*v))
            g.adminFlagsToBypass = ParseStringList(v);
    }
    return g;
}

LoadoutRule ParseLoadoutRule(const JsonValue& obj)
{
    LoadoutRule l;
    if (!obj.IsObject())
        return l;
    ParseBoolOpt(&obj, "Enabled", l.enabled);
    ParseBoolOpt(&obj, "StripWeaponsOnSpawn", l.stripWeaponsOnSpawn);
    ParseBoolOpt(&obj, "PreserveKnife", l.preserveKnife);
    ParseBoolOpt(&obj, "PreserveC4", l.preserveC4);
    if (const auto* v = obj.FindCI("GiveWeapons")) { l.hasGiveWeapons = true; if (!IsResetToken(*v)) l.giveWeapons = ParseStringList(v); }
    if (const auto* v = obj.FindCI("GiveWeaponsT")) { l.hasGiveWeaponsT = true; if (!IsResetToken(*v)) l.giveWeaponsT = ParseStringList(v); }
    if (const auto* v = obj.FindCI("GiveWeaponsCT")) { l.hasGiveWeaponsCT = true; if (!IsResetToken(*v)) l.giveWeaponsCT = ParseStringList(v); }
    if (const auto* v = obj.FindCI("GiveWeaponsVip")) { l.hasGiveWeaponsVip = true; if (!IsResetToken(*v)) l.giveWeaponsVip = ParseStringList(v); }
    if (const auto* v = obj.FindCI("VipFlags")) { l.hasVipFlags = true; if (!IsResetToken(*v)) l.vipFlags = ParseStringList(v); }
    ParseBoolOpt(&obj, "SelectPrimaryOnSpawn", l.selectPrimaryOnSpawn);
    ParseBoolOpt(&obj, "RespectPlayerMenuSelection", l.respectPlayerMenuSelection);
    return l;
}

PlayerRule ParsePlayerRule(const JsonValue& obj)
{
    PlayerRule p;
    if (!obj.IsObject())
        return p;
    ParseBoolOpt(&obj, "Enabled", p.enabled);
    ParseIntOptWithMin(&obj, "Health", 1, p.health, p.hasHealth);
    ParseIntOptWithMin(&obj, "MaxHealth", 1, p.maxHealth, p.hasMaxHealth);
    ParseIntOptWithMin(&obj, "Armor", 0, p.armor, p.hasArmor);
    ParseBoolOpt(&obj, "Helmet", p.helmet);
    ParseBoolOpt(&obj, "Defuser", p.defuser);
    ParseFloatOptWithMin(&obj, "GravityScale", 0.0f, p.gravityScale, p.hasGravityScale);
    ParseFloatOptWithMin(&obj, "VelocityModifier", 0.0f, p.velocityModifier, p.hasVelocityModifier);
    ParseFloatOptWithMin(&obj, "FallDamageMultiplier", 0.0f, p.fallDamageMultiplier, p.hasFallDamageMultiplier);
    ParseBoolOpt(&obj, "SelfDamage", p.selfDamage);
    ParseBoolOpt(&obj, "FriendlyFire", p.friendlyFire);
    ParseBoolOpt(&obj, "BlockAllDrops", p.blockAllDrops);
    ParseFloatOptWithMin(&obj, "AutoRemoveDroppedAfterSeconds", 0.0f, p.autoRemoveDroppedAfterSeconds, p.hasAutoRemoveDropped);
    ParseIntOptWithMin(&obj, "HealOnKill", 0, p.healOnKill, p.hasHealOnKill);
    ParseIntOptWithMin(&obj, "ArmorOnKill", 0, p.armorOnKill, p.hasArmorOnKill);
    ParseIntOptWithMin(&obj, "MaxHealOnKill", 1, p.maxHealOnKill, p.hasMaxHealOnKill);
    ParseBoolOpt(&obj, "RefillClipOnKill", p.refillClipOnKill);
    ParseBoolOpt(&obj, "RefillAmmoOnKill", p.refillAmmoOnKill);
    ParseBoolOpt(&obj, "RefillOnHeadshotOnly", p.refillOnHeadshotOnly);
    ParseBoolOpt(&obj, "KillStreakAnnounce", p.killStreakAnnounce);
    ParseFloatOptWithMin(&obj, "KillStreakSpeedBonus", 0.0f, p.killStreakSpeedBonus, p.hasKillStreakSpeedBonus);
    return p;
}

UtilityRule ParseUtilityRule(const JsonValue& obj)
{
    UtilityRule u;
    if (!obj.IsObject())
        return u;
    ParseBoolOpt(&obj, "Enabled", u.enabled);
    ParseBoolOpt(&obj, "NoTeamFlash", u.noTeamFlash);
    ParseBoolOpt(&obj, "NoSelfFlash", u.noSelfFlash);
    ParseFloatOptWithMin(&obj, "FlashDurationMultiplier", 0.0f, u.flashDurationMultiplier, u.hasFlashDurationMultiplier);
    ParseStringOpt(&obj, "SmokeColor", u.smokeColor, u.hasSmokeColor);
    ParseFloatOptWithMin(&obj, "ThrowVelocity", 1.0f, u.throwVelocity, u.hasThrowVelocity);
    ParseFloatOptWithMin(&obj, "RefillGrenadesAfterSeconds", 0.0f, u.refillGrenadesAfterSeconds, u.hasRefillGrenadesAfterSeconds);
    if (const auto* v = obj.FindCI("RefillGrenadesList"))
    {
        u.hasRefillGrenadesList = true;
        if (!IsResetToken(*v))
            u.refillGrenadesList = ParseStringList(v);
    }
    if (const auto* v = obj.FindCI("GrenadeQuotas"))
    {
        u.hasGrenadeQuotas = true;
        if (v->IsObject())
        {
            for (const auto& kv : v->AsObject())
            {
                int limit = 0;
                if (TryGetInt(&kv.second, limit) && limit >= 0)
                    u.grenadeQuotas[ToLowerAscii(TrimAscii(kv.first))] = limit;
            }
        }
    }
    return u;
}

WeaponMenuRule ParseWeaponMenuRule(const JsonValue& obj)
{
    WeaponMenuRule m;
    if (!obj.IsObject())
        return m;
    ParseBoolOpt(&obj, "Enabled", m.enabled);
    if (const auto* v = obj.FindCI("Mode"); v && v->IsString())
        m.mode = TrimAscii(v->AsString());
    ParseBoolOpt(&obj, "OpenOnSpawn", m.openOnSpawn);
    ParseBoolOpt(&obj, "GiveImmediatelyOnSelect", m.giveImmediatelyOnSelect);
    ParseFloatOptWithMin(&obj, "GiveImmediatelyGraceSeconds", 0.0f, m.giveImmediatelyGraceSeconds, m.hasGiveImmediatelyGraceSeconds);
    ParseBoolOpt(&obj, "StripBeforeGive", m.stripBeforeGive);
    ParseBoolOpt(&obj, "ShowSameAndRandomOptions", m.showSameAndRandomOptions);
    ParseBoolOpt(&obj, "RestrictOtherWeapons", m.restrictOtherWeapons);
    ParseStringOpt(&obj, "DefaultPrimary", m.defaultPrimary, m.hasDefaultPrimary);
    ParseStringOpt(&obj, "DefaultPistol", m.defaultPistol, m.hasDefaultPistol);
    if (const auto* v = obj.FindCI("AllowedCategories")) { m.hasAllowedCategories = true; if (!IsResetToken(*v)) m.allowedCategories = ParseStringList(v); }
    if (const auto* v = obj.FindCI("AllowedWeapons")) { m.hasAllowedWeapons = true; if (!IsResetToken(*v)) m.allowedWeapons = ParseStringList(v); }
    if (const auto* v = obj.FindCI("ExcludedWeapons")) { m.hasExcludedWeapons = true; if (!IsResetToken(*v)) m.excludedWeapons = ParseStringList(v); }
    return m;
}

AntiSpamRule ParseAntiSpamRule(const JsonValue& obj)
{
    AntiSpamRule a;
    if (!obj.IsObject())
        return a;
    ParseBoolOpt(&obj, "Enabled", a.enabled);
    ParseBoolOpt(&obj, "EnableDropSpamProtection", a.enableDropSpamProtection);
    ParseFloatOptWithMin(&obj, "DropCooldownSeconds", 0.0f, a.dropCooldownSeconds, a.hasDropCooldownSeconds);
    ParseIntOptWithMin(&obj, "MaxDropsInWindow", 1, a.maxDropsInWindow, a.hasMaxDropsInWindow);
    ParseFloatOptWithMin(&obj, "DropWindowSeconds", 0.1f, a.dropWindowSeconds, a.hasDropWindowSeconds);
    ParseFloatOptWithMin(&obj, "DropPenaltySeconds", 0.0f, a.dropPenaltySeconds, a.hasDropPenaltySeconds);
    ParseBoolOpt(&obj, "AllowC4DropAlways", a.allowC4DropAlways);

    ParseBoolOpt(&obj, "EnableBuySpamProtection", a.enableBuySpamProtection);
    ParseFloatOptWithMin(&obj, "BuyCooldownSeconds", 0.0f, a.buyCooldownSeconds, a.hasBuyCooldownSeconds);
    ParseIntOptWithMin(&obj, "MaxBuysInWindow", 1, a.maxBuysInWindow, a.hasMaxBuysInWindow);
    ParseFloatOptWithMin(&obj, "BuyWindowSeconds", 0.1f, a.buyWindowSeconds, a.hasBuyWindowSeconds);
    ParseFloatOptWithMin(&obj, "BuyPenaltySeconds", 0.0f, a.buyPenaltySeconds, a.hasBuyPenaltySeconds);

    ParseBoolOpt(&obj, "EnableGroundCleaner", a.enableGroundCleaner);
    ParseFloatOptWithMin(&obj, "GroundCleanerIntervalSeconds", 0.2f, a.groundCleanerIntervalSeconds, a.hasGroundCleanerIntervalSeconds);
    ParseFloatOptWithMin(&obj, "GroundItemLifetimeSeconds", 0.5f, a.groundItemLifetimeSeconds, a.hasGroundItemLifetimeSeconds);
    ParseFloatOptWithMin(&obj, "GrenadeGroundLifetimeSeconds", 0.5f, a.grenadeGroundLifetimeSeconds, a.hasGrenadeGroundLifetimeSeconds);
    ParseIntOptWithMin(&obj, "MaxGroundItemsLimit", 0, a.maxGroundItemsLimit, a.hasMaxGroundItemsLimit);
    ParseBoolOpt(&obj, "CleanOnRoundStart", a.cleanOnRoundStart);
    ParseBoolOpt(&obj, "CleanOnRoundEnd", a.cleanOnRoundEnd);
    ParseBoolOpt(&obj, "CleanDecoyProjectiles", a.cleanDecoyProjectiles);
    ParseIntOptWithMin(&obj, "MaxDecoyProjectilesLimit", 0, a.maxDecoyProjectilesLimit, a.hasMaxDecoyProjectilesLimit);
    if (const auto* v = obj.FindCI("ProtectedWeapons"))
    {
        a.hasProtectedWeapons = true;
        if (!IsResetToken(*v))
            a.protectedWeapons = ParseStringList(v);
    }

    ParseBoolOpt(&obj, "NotifyPlayerOnBlock", a.notifyPlayerOnBlock);
    ParseFloatOptWithMin(&obj, "WarningCooldownSeconds", 0.0f, a.warningCooldownSeconds, a.hasWarningCooldownSeconds);
    if (const auto* v = obj.FindCI("DropSpamWarningMessage"); v && v->IsString()) a.dropSpamWarningMessage = v->AsString();
    if (const auto* v = obj.FindCI("BuySpamWarningMessage"); v && v->IsString()) a.buySpamWarningMessage = v->AsString();
    if (const auto* v = obj.FindCI("AdminPermission"); v && v->IsString()) a.adminPermission = TrimAscii(v->AsString());
    return a;
}

ParachuteRule ParseParachuteRule(const JsonValue& obj)
{
    ParachuteRule p;
    if (!obj.IsObject())
        return p;
    ParseBoolOpt(&obj, "Enabled", p.enabled);
    ParseFloatOptWithMin(&obj, "FallSpeed", 1.0f, p.fallSpeed, p.hasFallSpeed);
    ParseBoolOpt(&obj, "Linear", p.linear);
    ParseStringOpt(&obj, "Model", p.model, p.hasModel);
    ParseFloatOptWithMin(&obj, "Decrease", 0.0f, p.decrease, p.hasDecrease);
    ParseStringOpt(&obj, "AdminFlag", p.adminFlag, p.hasAdminFlag);
    ParseBoolOpt(&obj, "DisableWhenCarryingHostage", p.disableWhenCarryingHostage);
    return p;
}

void ParseRuleBundleInto(const JsonValue& obj, RuleBundle& target)
{
    if (!obj.IsObject())
        return;

    if (const auto* v = obj.FindCI("Presets"); v && v->IsArray())
        target.presets = ParseStringList(v);
    else if (const auto* vSingle = obj.FindCI("Preset"); vSingle && vSingle->IsString())
    {
        std::string s = TrimAscii(vSingle->AsString());
        if (!s.empty())
            target.presets.push_back(std::move(s));
    }

    if (const auto* v = obj.FindCI("Settings"); v && v->IsObject())
        target.settings = ParseGeneralSettings(*v);

    if (const auto* v = obj.FindCI("WeaponDatas"); v && v->IsObject())
    {
        for (const auto& kv : v->AsObject())
        {
            std::string wName = TrimAscii(kv.first);
            if (!wName.empty() && kv.second.IsObject())
                target.weaponDatas[ToLowerAscii(wName)] = ParseWeaponRule(kv.second);
        }
    }

    if (const auto* v = obj.FindCI("WeaponGroupQuotas"); v && v->IsObject())
    {
        for (const auto& kv : v->AsObject())
        {
            std::string gName = TrimAscii(kv.first);
            if (!gName.empty() && kv.second.IsObject())
                target.weaponGroupQuotas[ToLowerAscii(gName)] = ParseGroupQuota(gName, kv.second);
        }
    }

    if (const auto* v = obj.FindCI("Loadout"); v && v->IsObject())
        target.loadout = ParseLoadoutRule(*v);

    if (const auto* v = obj.FindCI("Player"); v && v->IsObject())
        target.player = ParsePlayerRule(*v);

    if (const auto* v = obj.FindCI("Utility"); v && v->IsObject())
        target.utility = ParseUtilityRule(*v);

    if (const auto* v = obj.FindCI("WeaponMenu"); v && v->IsObject())
        target.weaponMenu = ParseWeaponMenuRule(*v);

    if (const auto* v = obj.FindCI("AntiSpam"); v && v->IsObject())
        target.antiSpam = ParseAntiSpamRule(*v);

    if (const auto* v = obj.FindCI("Parachute"); v && v->IsObject())
        target.parachute = ParseParachuteRule(*v);
}

std::string InferPatternFromFilename(std::string_view fileName)
{
    std::string stem(fileName);
    size_t slash = stem.find_last_of("/\\");
    if (slash != std::string::npos)
        stem = stem.substr(slash + 1);
    size_t dot = stem.find_last_of('.');
    if (dot != std::string::npos)
        stem = stem.substr(0, dot);
    return TrimAscii(stem);
}

std::string ReadFileText(const fs::path& p)
{
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open())
        return {};
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
}

std::vector<NamedFileContent> ReadJsonFilesFromDir(const fs::path& dir)
{
    std::vector<NamedFileContent> out;
    if (!fs::exists(dir) || !fs::is_directory(dir))
        return out;

    std::vector<fs::path> paths;
    for (const auto& entry : fs::directory_iterator(dir))
    {
        if (!entry.is_regular_file())
            continue;
        std::string ext = ToLowerAscii(entry.path().extension().string());
        if (ext == ".json" || ext == ".jsonc")
            paths.push_back(entry.path());
    }
    std::sort(paths.begin(), paths.end());

    for (const auto& p : paths)
        out.push_back({p.filename().string(), ReadFileText(p)});
    return out;
}

} // namespace

bool ConfigManager::LoadFromFiles(
    std::string_view configText,
    const std::vector<NamedFileContent>& mapFiles,
    const std::vector<NamedFileContent>& presetFiles,
    PluginConfig& outConfig,
    std::string& outError)
{
    outConfig = PluginConfig{};
    JsonValue root;
    if (!ParseJsonc(configText, root, outError))
        return false;

    if (!root.IsObject())
    {
        outError = "Config root must be a JSON object";
        return false;
    }

    if (const auto* mainNode = root.FindCI("Main"); mainNode && mainNode->IsObject())
    {
        ParseRuleBundleInto(*mainNode, outConfig.main);
    }
    else if (root.FindCI("WeaponDatas") || root.FindCI("Settings") || root.FindCI("Player") ||
             root.FindCI("Loadout") || root.FindCI("Utility") || root.FindCI("WeaponMenu") ||
             root.FindCI("AntiSpam") || root.FindCI("Parachute"))
    {
        ParseRuleBundleInto(root, outConfig.main);
    }

    if (const auto* presetsNode = root.FindCI("Presets"); presetsNode && presetsNode->IsObject())
    {
        for (const auto& kv : presetsNode->AsObject())
        {
            if (kv.second.IsObject())
            {
                RuleBundle b;
                ParseRuleBundleInto(kv.second, b);
                outConfig.presets[ToLowerAscii(TrimAscii(kv.first))] = std::move(b);
            }
        }
    }

    for (const auto& pf : presetFiles)
    {
        JsonValue pRoot;
        std::string err;
        if (!ParseJsonc(pf.content, pRoot, err) || !pRoot.IsObject())
            continue;
        std::string presetName = ToLowerAscii(InferPatternFromFilename(pf.fileName));
        if (presetName.empty())
            continue;
        RuleBundle b;
        ParseRuleBundleInto(pRoot, b);
        outConfig.presets[presetName] = std::move(b);
    }

    if (const auto* mapsNode = root.FindCI("Maps"); mapsNode && mapsNode->IsObject())
    {
        for (const auto& kv : mapsNode->AsObject())
        {
            if (!kv.second.IsObject())
                continue;
            MapWeaponProfile prof;
            prof.pattern = TrimAscii(kv.first);
            prof.sourceName = "Maps [" + prof.pattern + "]";
            prof.isExternalFile = false;
            if (const auto* en = kv.second.FindCI("Enabled"))
            {
                bool b = true;
                if (TryGetBool(en, b)) prof.enabled = b;
            }
            if (const auto* inh = kv.second.FindCI("InheritGlobal"))
            {
                bool b = true;
                if (TryGetBool(inh, b)) prof.inheritGlobal = b;
            }
            if (const auto* pri = kv.second.FindCI("Priority"))
            {
                int p = 0;
                if (TryGetInt(pri, p)) prof.priority = p;
            }
            if (const auto* pat = kv.second.FindCI("Pattern"); pat && pat->IsString())
                prof.pattern = TrimAscii(pat->AsString());
            ParseRuleBundleInto(kv.second, prof);
            outConfig.mapProfiles.push_back(std::move(prof));
        }
    }

    for (const auto& mf : mapFiles)
    {
        JsonValue mRoot;
        std::string err;
        if (!ParseJsonc(mf.content, mRoot, err) || !mRoot.IsObject())
            continue;

        MapWeaponProfile prof;
        prof.pattern = InferPatternFromFilename(mf.fileName);
        if (const auto* pat = mRoot.FindCI("Pattern"); pat && pat->IsString() && !TrimAscii(pat->AsString()).empty())
            prof.pattern = TrimAscii(pat->AsString());
        if (prof.pattern.empty())
            continue;

        prof.sourceName = "maps/" + mf.fileName;
        prof.isExternalFile = true;
        if (const auto* en = mRoot.FindCI("Enabled"))
        {
            bool b = true;
            if (TryGetBool(en, b)) prof.enabled = b;
        }
        if (const auto* inh = mRoot.FindCI("InheritGlobal"))
        {
            bool b = true;
            if (TryGetBool(inh, b)) prof.inheritGlobal = b;
        }
        if (const auto* pri = mRoot.FindCI("Priority"))
        {
            int p = 0;
            if (TryGetInt(pri, p)) prof.priority = p;
        }
        ParseRuleBundleInto(mRoot, prof);
        outConfig.mapProfiles.push_back(std::move(prof));
    }

    return true;
}

std::vector<ValidationIssue> ConfigManager::ValidateConfig(const PluginConfig& config)
{
    std::vector<ValidationIssue> issues;

    auto checkBundle = [&](const RuleBundle& b, const std::string& src) {
        for (const auto& p : b.presets)
        {
            std::string key = ToLowerAscii(TrimAscii(p));
            if (config.presets.find(key) == config.presets.end())
                issues.push_back({true, src, "Referenced preset '" + p + "' does not exist"});
        }

        if (b.settings.has_value() && b.settings->warmupPreset.has_value() && !b.settings->warmupPreset->empty())
        {
            std::string wp = ToLowerAscii(TrimAscii(*b.settings->warmupPreset));
            if (config.presets.find(wp) == config.presets.end())
                issues.push_back({true, src, "WarmupPreset '" + *b.settings->warmupPreset + "' does not exist"});
        }

        for (const auto& kv : b.weaponDatas)
        {
            if (!WeaponCatalog::IsKnownWeapon(kv.first))
                issues.push_back({false, src, "Unknown weapon classname '" + kv.first + "'"});

            const auto& r = kv.second;
            auto checkFormula = [&](const std::optional<std::string>& f, const char* fname) {
                if (f.has_value() && !f->empty())
                {
                    char op = 0;
                    float val = 0.0f;
                    if (!MapRuleResolver::TryParseDamageFormula(*f, op, val))
                        issues.push_back({true, src, kv.first + " invalid " + fname + " formula: '" + *f + "'"});
                }
            };
            checkFormula(r.damage, "Damage");
            checkFormula(r.noScopeDamage, "NoScopeDamage");
            checkFormula(r.headDamage, "HeadDamage");
            checkFormula(r.chestDamage, "ChestDamage");
            checkFormula(r.stomachDamage, "StomachDamage");
            checkFormula(r.limbDamage, "LimbDamage");
        }
    };

    checkBundle(config.main, "Main");
    for (const auto& kv : config.presets)
        checkBundle(kv.second, "presets/" + kv.first);

    for (const auto& mp : config.mapProfiles)
    {
        if (StartsWithIgnoreCase(mp.pattern, "regex:"))
        {
            std::string rx = TrimAscii(std::string_view(mp.pattern).substr(6));
            try
            {
                std::regex re(rx, std::regex_constants::icase | std::regex_constants::ECMAScript);
                (void)re;
            }
            catch (const std::regex_error& e)
            {
                issues.push_back({true, mp.sourceName, std::string("Invalid regex pattern: ") + e.what()});
            }
        }
        checkBundle(mp, mp.sourceName);
    }

    return issues;
}

std::string ConfigManager::FormatWeaponRuleSummary(const WeaponRule& rule, std::string_view currentMap)
{
    std::vector<std::string> parts;
    if (rule.blockUsing == true)
        parts.push_back(rule.ignorePickUpFromBlockUsing == true ? "BlockBuy" : "Blocked");
    else
    {
        if (rule.blockBuy == true) parts.push_back("BlockBuy");
        if (rule.blockPickUp == true) parts.push_back("BlockPickUp");
    }

    if (rule.blockDrop == true) parts.push_back("BlockDrop");
    if (rule.clip.has_value()) parts.push_back("Clip=" + std::to_string(*rule.clip));
    if (rule.ammo.has_value()) parts.push_back("Ammo=" + std::to_string(*rule.ammo));
    if (rule.unlimitedClip == true) parts.push_back("UnlimitedClip");
    if (rule.unlimitedAmmo == true) parts.push_back("UnlimitedAmmo");
    if (rule.reloadAfterShoot == true) parts.push_back("ReloadAfterShoot");
    if (rule.onlyHeadshot == true) parts.push_back("OnlyHeadshot");
    if (rule.oneTapHeadshot == true) parts.push_back("OneTapHS");
    if (rule.noScopeOnly == true) parts.push_back("NoScopeOnly");
    if (rule.requireScope == true) parts.push_back("RequireScope");
    if (rule.refillClipOnKill == true) parts.push_back("RefillOnKill");
    if (rule.damage.has_value() && !rule.damage->empty()) parts.push_back("Damage=" + *rule.damage);
    if (rule.team.has_value() && !rule.team->empty()) parts.push_back("Team=" + *rule.team);

    if (!rule.weaponQuota.empty() || !rule.mapSpecificQuota.empty())
    {
        auto q = MapRuleResolver::ResolveQuotaLimit(rule.weaponQuota, rule.mapSpecificQuota, currentMap, 0);
        parts.push_back(q.has_value() ? ("Quota(min0=" + std::to_string(*q) + ")") : "Quota");
    }

    if (parts.empty())
        return "Configured";

    std::string out;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0) out += ", ";
        out += parts[i];
    }
    return out;
}

std::vector<std::string> ConfigManager::SimulateForMap(
    const PluginConfig& config,
    std::string_view mapName,
    std::string_view workshopId,
    std::string_view weaponFilter,
    bool isWarmup,
    std::string_view runtimePresetOverride)
{
    auto resolved = MapRuleResolver::ResolveForMap(config, mapName, workshopId, isWarmup, runtimePresetOverride);
    std::vector<std::string> lines;

    std::string layers;
    for (size_t i = 0; i < resolved.appliedLayers.size(); ++i)
    {
        if (i > 0) layers += " -> ";
        layers += resolved.appliedLayers[i];
    }
    if (layers.empty()) layers = "<none>";

    lines.push_back("[SourceSystem Simulate] Map='" +
                    (resolved.normalizedMapName.empty() ? std::string("<none>") : resolved.normalizedMapName) +
                    "' Warmup=" + (isWarmup ? "true" : "false") +
                    " Layers: " + layers);

    std::string menuMode = (resolved.weaponMenu.has_value() && resolved.weaponMenu->enabled == true)
                               ? resolved.weaponMenu->mode.value_or("Full")
                               : "Disabled";
    lines.push_back("Menu=" + menuMode +
                    " | WeaponRules=" + std::to_string(resolved.weaponDatas.size()) +
                    " | GroupQuotas=" + std::to_string(resolved.weaponGroupQuotas.size()));

    std::string filter = TrimAscii(weaponFilter);
    if (!filter.empty())
    {
        std::string aliasResolved = WeaponCatalog::ResolveShortAlias(filter);
        if (!aliasResolved.empty())
            filter = aliasResolved;

        if (const auto* rule = resolved.FindWeaponRule(filter))
            lines.push_back("  " + filter + ": " + FormatWeaponRuleSummary(*rule, resolved.normalizedMapName));
        else
            lines.push_back("  " + filter + ": <no active rule>");
        return lines;
    }

    for (const auto& kv : resolved.weaponDatas)
        lines.push_back("  - " + kv.first + ": " + FormatWeaponRuleSummary(kv.second, resolved.normalizedMapName));

    return lines;
}

JsonValue ConfigManager::SerializeResolvedMapOverride(const ResolvedMapConfig& resolved)
{
    JsonValue root = JsonValue::MakeObject();
    root.Set("InheritGlobal", JsonValue(true));

    if (resolved.player.has_value())
    {
        const auto& pr = *resolved.player;
        JsonValue pObj = JsonValue::MakeObject();
        if (pr.enabled.has_value()) pObj.Set("Enabled", JsonValue(*pr.enabled));
        if (pr.health.has_value()) pObj.Set("Health", JsonValue(static_cast<int64_t>(*pr.health)));
        if (pr.armor.has_value()) pObj.Set("Armor", JsonValue(static_cast<int64_t>(*pr.armor)));
        if (pr.helmet.has_value()) pObj.Set("Helmet", JsonValue(*pr.helmet));
        if (pr.blockAllDrops.has_value()) pObj.Set("BlockAllDrops", JsonValue(*pr.blockAllDrops));
        if (pr.refillClipOnKill.has_value()) pObj.Set("RefillClipOnKill", JsonValue(*pr.refillClipOnKill));
        if (pr.selfDamage.has_value()) pObj.Set("SelfDamage", JsonValue(*pr.selfDamage));
        if (pr.friendlyFire.has_value()) pObj.Set("FriendlyFire", JsonValue(*pr.friendlyFire));
        if (!pObj.AsObject().empty())
            root.Set("Player", std::move(pObj));
    }

    if (resolved.utility.has_value())
    {
        const auto& ur = *resolved.utility;
        JsonValue uObj = JsonValue::MakeObject();
        if (ur.enabled.has_value()) uObj.Set("Enabled", JsonValue(*ur.enabled));
        if (ur.noTeamFlash.has_value()) uObj.Set("NoTeamFlash", JsonValue(*ur.noTeamFlash));
        if (ur.noSelfFlash.has_value()) uObj.Set("NoSelfFlash", JsonValue(*ur.noSelfFlash));
        if (ur.smokeColor.has_value()) uObj.Set("SmokeColor", JsonValue(*ur.smokeColor));
        if (!uObj.AsObject().empty())
            root.Set("Utility", std::move(uObj));
    }

    if (resolved.weaponMenu.has_value())
    {
        const auto& wm = *resolved.weaponMenu;
        JsonValue wmObj = JsonValue::MakeObject();
        if (wm.enabled.has_value()) wmObj.Set("Enabled", JsonValue(*wm.enabled));
        if (wm.mode.has_value()) wmObj.Set("Mode", JsonValue(*wm.mode));
        if (wm.openOnSpawn.has_value()) wmObj.Set("OpenOnSpawn", JsonValue(*wm.openOnSpawn));
        if (!wmObj.AsObject().empty())
            root.Set("WeaponMenu", std::move(wmObj));
    }

    if (!resolved.weaponDatas.empty())
    {
        JsonValue wdObj = JsonValue::MakeObject();
        for (const auto& kv : resolved.weaponDatas)
        {
            const auto& wr = kv.second;
            JsonValue wObj = JsonValue::MakeObject();
            if (wr.enabled.has_value()) wObj.Set("Enabled", JsonValue(*wr.enabled));
            if (wr.onlyHeadshot.has_value()) wObj.Set("OnlyHeadshot", JsonValue(*wr.onlyHeadshot));
            if (wr.oneTapHeadshot.has_value()) wObj.Set("OneTapHeadshot", JsonValue(*wr.oneTapHeadshot));
            if (wr.unlimitedAmmo.has_value()) wObj.Set("UnlimitedAmmo", JsonValue(*wr.unlimitedAmmo));
            if (wr.unlimitedClip.has_value()) wObj.Set("UnlimitedClip", JsonValue(*wr.unlimitedClip));
            if (wr.reloadAfterShoot.has_value()) wObj.Set("ReloadAfterShoot", JsonValue(*wr.reloadAfterShoot));
            if (wr.blockUsing.has_value()) wObj.Set("BlockUsing", JsonValue(*wr.blockUsing));
            if (wr.blockDrop.has_value()) wObj.Set("BlockDrop", JsonValue(*wr.blockDrop));
            if (wr.noScopeOnly.has_value()) wObj.Set("NoScopeOnly", JsonValue(*wr.noScopeOnly));
            if (wr.requireScope.has_value()) wObj.Set("RequireScope", JsonValue(*wr.requireScope));
            if (wr.refillClipOnKill.has_value()) wObj.Set("RefillClipOnKill", JsonValue(*wr.refillClipOnKill));
            if (wr.damage.has_value()) wObj.Set("Damage", JsonValue(*wr.damage));
            if (wr.clip.has_value()) wObj.Set("Clip", JsonValue(static_cast<int64_t>(*wr.clip)));
            if (wr.ammo.has_value()) wObj.Set("Ammo", JsonValue(static_cast<int64_t>(*wr.ammo)));
            if (!wObj.AsObject().empty())
                wdObj.Set(kv.first, std::move(wObj));
        }
        if (!wdObj.AsObject().empty())
            root.Set("WeaponDatas", std::move(wdObj));
    }

    return root;
}

bool ConfigManager::LoadFromDirectory(const std::string& configDir, std::string& outError)
{
    fs::path base(configDir);
    std::error_code ec;
    fs::create_directories(base, ec);
    fs::create_directories(base / "maps", ec);
    fs::create_directories(base / "presets", ec);
    fs::create_directories(base / "translations", ec);

    m_mapsDir = (base / "maps").string();
    m_presetsDir = (base / "presets").string();

    fs::path jsoncPath = base / "config.jsonc";
    fs::path jsonPath = base / "config.json";
    if (fs::exists(jsoncPath))
        m_activeConfigPath = jsoncPath.string();
    else if (fs::exists(jsonPath))
        m_activeConfigPath = jsonPath.string();
    else
    {
        m_activeConfigPath = jsoncPath.string();
        std::ofstream ofs(jsoncPath, std::ios::binary);
        if (ofs.is_open())
        {
            ofs << "{\n"
                   "  \"Main\": {\n"
                   "    \"Settings\": {\n"
                   "      \"Prefix\": \"[gold][SourceSystem][default] \"\n"
                   "    }\n"
                   "  },\n"
                   "  \"Presets\": {},\n"
                   "  \"Maps\": {}\n"
                   "}\n";
        }
    }

    std::string configText = ReadFileText(fs::path(m_activeConfigPath));
    auto mapFiles = ReadJsonFilesFromDir(base / "maps");
    auto presetFiles = ReadJsonFilesFromDir(base / "presets");

    PluginConfig parsed;
    if (!LoadFromFiles(configText, mapFiles, presetFiles, parsed, outError))
        return false;

    m_config = std::move(parsed);
    LoadTranslationsFromDirectory(configDir);
    return true;
}

bool ConfigManager::SaveCurrentMapOverride(
    const std::string& configDir,
    const std::string& mapName,
    const ResolvedMapConfig& resolved,
    std::string& outSavedPath) const
{
    std::string cleanMap = MapRuleResolver::NormalizeMapName(mapName);
    if (cleanMap.empty())
        return false;

    fs::path mapsDir = fs::path(configDir) / "maps";
    std::error_code ec;
    fs::create_directories(mapsDir, ec);

    fs::path target = mapsDir / (cleanMap + ".jsonc");
    JsonValue obj = SerializeResolvedMapOverride(resolved);
    std::string text = SerializeJson(obj, 2);

    std::ofstream ofs(target, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open())
        return false;
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    outSavedPath = target.string();
    return ofs.good();
}

void ConfigManager::LoadTranslationsFromFiles(const std::vector<NamedFileContent>& translationFiles)
{
    m_translations.clear();
    for (const auto& tf : translationFiles)
    {
        JsonValue root;
        std::string err;
        if (!ParseJsonc(tf.content, root, err) || !root.IsObject())
            continue;
        std::string lang = ToLowerAscii(InferPatternFromFilename(tf.fileName));
        if (lang.empty())
            continue;
        auto& dict = m_translations[lang];
        for (const auto& kv : root.AsObject())
        {
            if (kv.second.IsString())
                dict[kv.first] = kv.second.AsString();
        }
    }
}

void ConfigManager::LoadTranslationsFromDirectory(const std::string& configDir)
{
    auto files = ReadJsonFilesFromDir(fs::path(configDir) / "translations");
    if (!files.empty())
        LoadTranslationsFromFiles(files);
}

std::string ConfigManager::Translate(std::string_view langCode, std::string_view key, const std::vector<std::string>& args) const
{
    std::string lang = ToLowerAscii(TrimAscii(langCode));
    std::string tmpl;

    auto lookupInLang = [&](const std::string& l) -> bool {
        auto it = m_translations.find(l);
        if (it == m_translations.end())
            return false;
        auto kt = it->second.find(std::string(key));
        if (kt != it->second.end())
        {
            tmpl = kt->second;
            return true;
        }
        return false;
    };

    if (!lang.empty() && !lookupInLang(lang))
    {
        // Try prefix match (e.g., "pt-br" vs "pt", "turkish" -> "tr")
        if (lang == "turkish") lang = "tr";
        else if (lang == "english") lang = "en";
        else if (lang == "brazilian" || lang == "portuguese") lang = "pt-br";
        if (!lookupInLang(lang) && !lookupInLang("en") && !lookupInLang("tr"))
            tmpl = std::string(key);
    }
    else if (lang.empty())
    {
        if (!lookupInLang("tr") && !lookupInLang("en"))
            tmpl = std::string(key);
    }

    for (size_t i = 0; i < args.size(); ++i)
    {
        std::string ph = "{" + std::to_string(i) + "}";
        size_t pos = 0;
        while ((pos = tmpl.find(ph, pos)) != std::string::npos)
        {
            tmpl.replace(pos, ph.size(), args[i]);
            pos += args[i].size();
        }
    }
    return tmpl;
}

std::string ConfigManager::FormatChatColors(std::string_view raw)
{
    static const std::pair<const char*, char> kTags[] = {
        {"[default]", '\x01'},
        {"[/]", '\x01'},
        {"[white]", '\x01'},
        {"[darkred]", '\x02'},
        {"[lightpurple]", '\x03'},
        {"[green]", '\x04'},
        {"[olive]", '\x05'},
        {"[lime]", '\x06'},
        {"[red]", '\x07'},
        {"[grey]", '\x08'},
        {"[gray]", '\x08'},
        {"[yellow]", '\x09'},
        {"[silver]", '\x0A'},
        {"[bluegrey]", '\x0A'},
        {"[blue]", '\x0B'},
        {"[darkblue]", '\x0C'},
        {"[purple]", '\x0E'},
        {"[magenta]", '\x0E'},
        {"[lightred]", '\x0F'},
        {"[gold]", '\x10'},
        {"[orange]", '\x10'},
    };

    std::string out(raw);
    for (const auto& kv : kTags)
    {
        std::string_view tag(kv.first);
        std::string lowerOut = ToLowerAscii(out);
        size_t pos = 0;
        while ((pos = lowerOut.find(tag, pos)) != std::string::npos)
        {
            out.replace(pos, tag.size(), 1, kv.second);
            lowerOut = ToLowerAscii(out);
            pos += 1;
        }
    }

    // CS2 drops the leading color byte unless preceded by a space or \x01
    if (!out.empty() && static_cast<unsigned char>(out[0]) >= 0x02 && static_cast<unsigned char>(out[0]) <= 0x10)
        out.insert(out.begin(), ' ');
    return out;
}

std::string ConfigManager::StripColorTags(std::string_view raw)
{
    static const char* kTags[] = {
        "[default]", "[/]", "[white]", "[darkred]", "[lightpurple]", "[green]",
        "[olive]", "[lime]", "[red]", "[grey]", "[gray]", "[yellow]", "[silver]",
        "[bluegrey]", "[blue]", "[darkblue]", "[purple]", "[magenta]", "[lightred]",
        "[gold]", "[orange]"
    };

    std::string out(raw);
    for (const char* t : kTags)
    {
        std::string_view tag(t);
        std::string lowerOut = ToLowerAscii(out);
        size_t pos = 0;
        while ((pos = lowerOut.find(tag, pos)) != std::string::npos)
        {
            out.erase(pos, tag.size());
            lowerOut = ToLowerAscii(out);
        }
    }
    return out;
}

} // namespace sourcesystem
