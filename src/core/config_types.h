#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace sourcesystem
{

struct GeneralSettings
{
    std::optional<std::string> prefix;
    std::optional<bool> announceMapRulesOnRoundStart;
    std::optional<std::string> announcementMode; // chat, centerhtml, hud, both
    std::optional<bool> applyLoadoutToBots;
    std::optional<bool> useCustomHudMenu;
    std::optional<std::string> hudMenuPosition; // left, center, right
    std::optional<std::string> warmupPreset;
    std::optional<bool> enableQuickWeaponShortcuts;
    std::optional<bool> enableCookiesPersistence;
    std::optional<std::string> defaultLanguage;

    GeneralSettings MergeWith(const GeneralSettings& other) const
    {
        GeneralSettings res = *this;
        if (other.prefix.has_value()) res.prefix = other.prefix;
        if (other.announceMapRulesOnRoundStart.has_value()) res.announceMapRulesOnRoundStart = other.announceMapRulesOnRoundStart;
        if (other.announcementMode.has_value()) res.announcementMode = other.announcementMode;
        if (other.applyLoadoutToBots.has_value()) res.applyLoadoutToBots = other.applyLoadoutToBots;
        if (other.useCustomHudMenu.has_value()) res.useCustomHudMenu = other.useCustomHudMenu;
        if (other.hudMenuPosition.has_value()) res.hudMenuPosition = other.hudMenuPosition;
        if (other.warmupPreset.has_value()) res.warmupPreset = other.warmupPreset;
        if (other.enableQuickWeaponShortcuts.has_value()) res.enableQuickWeaponShortcuts = other.enableQuickWeaponShortcuts;
        if (other.enableCookiesPersistence.has_value()) res.enableCookiesPersistence = other.enableCookiesPersistence;
        if (other.defaultLanguage.has_value()) res.defaultLanguage = other.defaultLanguage;
        return res;
    }
};

using QuotaTable = std::map<int, int>;

struct WeaponRule
{
    // Lifecycle & scope
    std::optional<bool> enabled;
    std::optional<std::string> team;
    bool clearTeam = false;
    std::optional<bool> allowInWarmup;
    std::optional<bool> warmupOnly;
    std::optional<int> minRound;
    bool clearMinRound = false;
    std::optional<int> maxRound;
    bool clearMaxRound = false;
    std::optional<bool> disableInPistolRound;
    std::optional<bool> pistolRoundOnly;

    // Clip, ammo & reload
    std::optional<int> clip;
    bool hasClip = false;
    std::optional<int> ammo;
    bool hasAmmo = false;
    std::optional<bool> unlimitedAmmo;
    std::optional<bool> unlimitedClip;
    std::optional<bool> reloadAfterShoot;

    // Extended CCSWeaponBaseVData properties
    std::optional<int> price;
    bool hasPrice = false;
    std::optional<int> killAward;
    bool hasKillAward = false;
    std::optional<float> cycleTime;
    bool hasCycleTime = false;
    std::optional<float> maxSpeed;
    bool hasMaxSpeed = false;
    std::optional<float> attackMovespeedFactor;
    bool hasAttackMovespeedFactor = false;
    std::optional<float> headshotMultiplier;
    bool hasHeadshotMultiplier = false;
    std::optional<float> armorRatio;
    bool hasArmorRatio = false;
    std::optional<float> penetration;
    bool hasPenetration = false;
    std::optional<float> range;
    bool hasRange = false;
    std::optional<float> rangeModifier;
    bool hasRangeModifier = false;
    std::optional<int> numBullets;
    bool hasNumBullets = false;
    std::optional<float> spread;
    bool hasSpread = false;
    std::optional<float> inaccuracyStand;
    bool hasInaccuracyStand = false;
    std::optional<float> inaccuracyCrouch;
    bool hasInaccuracyCrouch = false;
    std::optional<float> inaccuracyJump;
    bool hasInaccuracyJump = false;
    std::optional<float> inaccuracyMove;
    bool hasInaccuracyMove = false;
    std::optional<float> recoilMagnitude;
    bool hasRecoilMagnitude = false;
    std::optional<float> recoilAngle;
    bool hasRecoilAngle = false;
    std::optional<float> deployDuration;
    bool hasDeployDuration = false;
    std::optional<bool> isFullAuto;
    std::optional<bool> unzoomsAfterShot;
    std::optional<float> throwVelocity;
    bool hasThrowVelocity = false;
    std::optional<std::string> smokeColor;
    bool hasSmokeColor = false;

    // Acquisition, quota & drop
    std::optional<bool> blockUsing;
    std::optional<bool> ignorePickUpFromBlockUsing;
    std::optional<bool> blockBuy;
    std::optional<bool> blockPickUp;
    std::optional<bool> blockDrop;
    std::optional<float> autoRemoveDroppedAfterSeconds;
    bool hasAutoRemoveDropped = false;
    std::vector<std::string> adminFlagsToIgnoreBlockUsing;
    bool hasAdminFlags = false;
    QuotaTable weaponQuota;
    bool hasWeaponQuota = false;
    QuotaTable globalQuota;
    bool hasGlobalQuota = false;
    std::map<std::string, QuotaTable> mapSpecificQuota;

    // Damage & combat rules
    std::optional<bool> onlyHeadshot;
    std::optional<bool> oneTapHeadshot;
    std::optional<bool> noScopeOnly;
    std::optional<bool> requireScope;
    std::optional<std::string> noScopeDamage;
    bool hasNoScopeDamage = false;
    std::optional<std::string> damage;
    bool hasDamage = false;
    std::optional<std::string> headDamage;
    bool hasHeadDamage = false;
    std::optional<std::string> chestDamage;
    bool hasChestDamage = false;
    std::optional<std::string> stomachDamage;
    bool hasStomachDamage = false;
    std::optional<std::string> limbDamage;
    bool hasLimbDamage = false;
    std::optional<std::string> distanceDamage;
    bool hasDistanceDamage = false;
    std::optional<bool> friendlyFire;
    std::optional<bool> selfDamage;
    std::optional<bool> disableTagging;

    // Kill rewards (weapon-specific)
    std::optional<bool> refillClipOnKill;
    std::optional<bool> refillAmmoOnKill;
    std::optional<bool> refillOnHeadshotOnly;
    std::optional<int> healOnKill;
    bool hasHealOnKill = false;
    std::optional<int> armorOnKill;
    bool hasArmorOnKill = false;

    bool HasAnyVDataOverride() const
    {
        return clip.has_value() || ammo.has_value() || price.has_value() || killAward.has_value() ||
               cycleTime.has_value() || maxSpeed.has_value() || attackMovespeedFactor.has_value() ||
               headshotMultiplier.has_value() || armorRatio.has_value() || penetration.has_value() ||
               range.has_value() || rangeModifier.has_value() || numBullets.has_value() ||
               spread.has_value() || inaccuracyStand.has_value() || inaccuracyCrouch.has_value() ||
               inaccuracyJump.has_value() || inaccuracyMove.has_value() || recoilMagnitude.has_value() ||
               recoilAngle.has_value() || deployDuration.has_value() || isFullAuto.has_value() ||
               unzoomsAfterShot.has_value() || throwVelocity.has_value() ||
               (smokeColor.has_value() && !smokeColor->empty());
    }
};

struct WeaponGroupQuotaRule
{
    std::string groupName;
    std::optional<bool> enabled;
    std::vector<std::string> weapons;
    bool hasWeapons = false;
    QuotaTable teamQuota;
    bool hasTeamQuota = false;
    QuotaTable globalQuota;
    bool hasGlobalQuota = false;
    std::vector<std::string> adminFlagsToBypass;
    bool hasAdminFlags = false;
};

struct LoadoutRule
{
    std::optional<bool> enabled;
    std::optional<bool> stripWeaponsOnSpawn;
    std::optional<bool> preserveKnife;
    std::optional<bool> preserveC4;
    std::vector<std::string> giveWeapons;
    bool hasGiveWeapons = false;
    std::vector<std::string> giveWeaponsT;
    bool hasGiveWeaponsT = false;
    std::vector<std::string> giveWeaponsCT;
    bool hasGiveWeaponsCT = false;
    std::vector<std::string> giveWeaponsVip;
    bool hasGiveWeaponsVip = false;
    std::vector<std::string> vipFlags;
    bool hasVipFlags = false;
    std::optional<bool> selectPrimaryOnSpawn;
    std::optional<bool> respectPlayerMenuSelection;
};

struct PlayerRule
{
    std::optional<bool> enabled;
    std::optional<int> health;
    bool hasHealth = false;
    std::optional<int> maxHealth;
    bool hasMaxHealth = false;
    std::optional<int> armor;
    bool hasArmor = false;
    std::optional<bool> helmet;
    std::optional<bool> defuser;
    std::optional<float> gravityScale;
    bool hasGravityScale = false;
    std::optional<float> velocityModifier;
    bool hasVelocityModifier = false;
    std::optional<float> fallDamageMultiplier;
    bool hasFallDamageMultiplier = false;
    std::optional<bool> selfDamage;
    std::optional<bool> friendlyFire;
    std::optional<bool> blockAllDrops;
    std::optional<float> autoRemoveDroppedAfterSeconds;
    bool hasAutoRemoveDropped = false;
    std::optional<int> healOnKill;
    bool hasHealOnKill = false;
    std::optional<int> armorOnKill;
    bool hasArmorOnKill = false;
    std::optional<int> maxHealOnKill;
    bool hasMaxHealOnKill = false;
    std::optional<bool> refillClipOnKill;
    std::optional<bool> refillAmmoOnKill;
    std::optional<bool> refillOnHeadshotOnly;
    std::optional<bool> killStreakAnnounce;
    std::optional<float> killStreakSpeedBonus;
    bool hasKillStreakSpeedBonus = false;
};

struct UtilityRule
{
    std::optional<bool> enabled;
    std::optional<bool> noTeamFlash;
    std::optional<bool> noSelfFlash;
    std::optional<float> flashDurationMultiplier;
    bool hasFlashDurationMultiplier = false;
    std::optional<std::string> smokeColor;
    bool hasSmokeColor = false;
    std::optional<float> throwVelocity;
    bool hasThrowVelocity = false;
    std::optional<float> refillGrenadesAfterSeconds;
    bool hasRefillGrenadesAfterSeconds = false;
    std::vector<std::string> refillGrenadesList;
    bool hasRefillGrenadesList = false;
    std::map<std::string, int> grenadeQuotas; // per-team grenade quota e.g. {"weapon_flashbang": 2}
    bool hasGrenadeQuotas = false;
};

struct WeaponMenuRule
{
    std::optional<bool> enabled;
    std::optional<std::string> mode; // Full, PistolOnly, PrimaryOnly
    std::optional<bool> openOnSpawn;
    std::optional<bool> giveImmediatelyOnSelect;
    std::optional<float> giveImmediatelyGraceSeconds;
    bool hasGiveImmediatelyGraceSeconds = false;
    std::optional<bool> stripBeforeGive;
    std::optional<bool> showSameAndRandomOptions;
    std::optional<bool> restrictOtherWeapons;
    std::optional<std::string> defaultPrimary;
    bool hasDefaultPrimary = false;
    std::optional<std::string> defaultPistol;
    bool hasDefaultPistol = false;
    std::vector<std::string> allowedCategories;
    bool hasAllowedCategories = false;
    std::vector<std::string> allowedWeapons;
    bool hasAllowedWeapons = false;
    std::vector<std::string> excludedWeapons;
    bool hasExcludedWeapons = false;
};

struct AntiSpamRule
{
    std::optional<bool> enabled;
    std::optional<bool> enableDropSpamProtection;
    std::optional<float> dropCooldownSeconds;
    bool hasDropCooldownSeconds = false;
    std::optional<int> maxDropsInWindow;
    bool hasMaxDropsInWindow = false;
    std::optional<float> dropWindowSeconds;
    bool hasDropWindowSeconds = false;
    std::optional<float> dropPenaltySeconds;
    bool hasDropPenaltySeconds = false;
    std::optional<bool> allowC4DropAlways;

    std::optional<bool> enableBuySpamProtection;
    std::optional<float> buyCooldownSeconds;
    bool hasBuyCooldownSeconds = false;
    std::optional<int> maxBuysInWindow;
    bool hasMaxBuysInWindow = false;
    std::optional<float> buyWindowSeconds;
    bool hasBuyWindowSeconds = false;
    std::optional<float> buyPenaltySeconds;
    bool hasBuyPenaltySeconds = false;

    std::optional<bool> enableGroundCleaner;
    std::optional<float> groundCleanerIntervalSeconds;
    bool hasGroundCleanerIntervalSeconds = false;
    std::optional<float> groundItemLifetimeSeconds;
    bool hasGroundItemLifetimeSeconds = false;
    std::optional<float> grenadeGroundLifetimeSeconds;
    bool hasGrenadeGroundLifetimeSeconds = false;
    std::optional<int> maxGroundItemsLimit;
    bool hasMaxGroundItemsLimit = false;
    std::optional<bool> cleanOnRoundStart;
    std::optional<bool> cleanOnRoundEnd;
    std::optional<bool> cleanDecoyProjectiles;
    std::optional<int> maxDecoyProjectilesLimit;
    bool hasMaxDecoyProjectilesLimit = false;
    std::vector<std::string> protectedWeapons;
    bool hasProtectedWeapons = false;

    std::optional<bool> notifyPlayerOnBlock;
    std::optional<float> warningCooldownSeconds;
    bool hasWarningCooldownSeconds = false;
    std::optional<std::string> dropSpamWarningMessage;
    std::optional<std::string> buySpamWarningMessage;
    std::optional<std::string> adminPermission;
};

struct ParachuteRule
{
    std::optional<bool> enabled;
    std::optional<float> fallSpeed;
    bool hasFallSpeed = false;
    std::optional<bool> linear;
    std::optional<std::string> model;
    bool hasModel = false;
    std::optional<float> decrease;
    bool hasDecrease = false;
    std::optional<std::string> adminFlag;
    bool hasAdminFlag = false;
    std::optional<bool> disableWhenCarryingHostage;
};

struct RuleBundle
{
    std::vector<std::string> presets;
    std::optional<GeneralSettings> settings;
    std::map<std::string, WeaponRule> weaponDatas;
    std::map<std::string, WeaponGroupQuotaRule> weaponGroupQuotas;
    std::optional<LoadoutRule> loadout;
    std::optional<PlayerRule> player;
    std::optional<UtilityRule> utility;
    std::optional<WeaponMenuRule> weaponMenu;
    std::optional<AntiSpamRule> antiSpam;
    std::optional<ParachuteRule> parachute;
};

struct MapWeaponProfile : public RuleBundle
{
    std::string pattern;
    std::string sourceName;
    bool enabled = true;
    bool inheritGlobal = true;
    std::optional<int> priority;
    bool isExternalFile = false;
};

struct PluginConfig
{
    RuleBundle main;
    std::map<std::string, RuleBundle> presets;
    std::vector<MapWeaponProfile> mapProfiles;
};

struct ResolvedMapConfig
{
    std::string normalizedMapName;
    std::string workshopId;
    std::vector<std::string> appliedLayers;
    GeneralSettings settings;
    std::map<std::string, WeaponRule> weaponDatas;
    std::map<std::string, WeaponGroupQuotaRule> weaponGroupQuotas;
    std::optional<LoadoutRule> loadout;
    std::optional<PlayerRule> player;
    std::optional<UtilityRule> utility;
    std::optional<WeaponMenuRule> weaponMenu;
    std::optional<AntiSpamRule> antiSpam;
    std::optional<ParachuteRule> parachute;

    const WeaponRule* FindWeaponRule(const std::string& classname) const;
    WeaponRule* FindWeaponRuleMut(const std::string& classname);
};

} // namespace sourcesystem
