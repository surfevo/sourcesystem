#include "core/config_manager.h"
#include "core/jsonc.h"
#include "core/map_rule_resolver.h"
#include "core/weapon_catalog.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace sourcesystem;

namespace
{

int g_failures = 0;

void AssertTrue(bool cond, const char* label)
{
    if (!cond)
    {
        std::cerr << "[FAIL] " << label << "\n";
        ++g_failures;
    }
}

void AssertEqualStr(const std::string& expected, const std::string& actual, const char* label)
{
    if (expected != actual)
    {
        std::cerr << "[FAIL] " << label << ": expected '" << expected << "', got '" << actual << "'\n";
        ++g_failures;
    }
}

void AssertEqualInt(int expected, int actual, const char* label)
{
    if (expected != actual)
    {
        std::cerr << "[FAIL] " << label << ": expected " << expected << ", got " << actual << "\n";
        ++g_failures;
    }
}

void AssertFloatEqual(float expected, float actual, const char* label)
{
    if (std::fabs(expected - actual) > 0.01f)
    {
        std::cerr << "[FAIL] " << label << ": expected " << expected << ", got " << actual << "\n";
        ++g_failures;
    }
}

void TestFullJsoncParsingAndPresets()
{
    const char* jsonc = R"JSONC(
{
  // JSONC comments and trailing commas supported
  /* multi-line
     comment */
  "Main": {
    "Settings": {
      "Prefix": "[SS] ",
      "AnnounceMapRulesOnRoundStart": true,
      "AnnouncementMode": "hud",
      "HudMenuPosition": "right",
      "WarmupPreset": "warmup_dm",
    },
    "WeaponGroupQuotas": {
      "snipers": {
        "Weapons": ["weapon_awp", "weapon_ssg08"],
        "TeamQuota": { "0": 1, "5": 2 },
        "GlobalQuota": { "0": 2 },
        "AdminFlagsToBypass": ["sourcesystem.bypass"],
      },
      "heavy": { "0": 1 },
    },
    "WeaponDatas": {
      "weapon_awp": {
        "Clip": "10",
        "Ammo": 60,
        "Price": 4500,
        "CycleTime": 1.25,
        "MaxSpeed": 215.0,
        "NoScopeOnly": true,
        "NoScopeDamage": "*1.5",
        "WeaponQuota": { "0": 1, "5": 2 },
        "GlobalQuota": { "0": 2 },
        "BlockDrop": true,
        "AutoRemoveDroppedAfterSeconds": 3.5,
      },
      "weapon_ak47": {
        "Clip": -5,
        "Ammo": "-1",
      },
    },
  },
  "Presets": {
    "one_tap": {
      "Player": {
        "Armor": 100,
        "Helmet": true,
        "HealOnKill": 20,
        "RefillClipOnKill": true,
      },
      "Utility": {
        "NoTeamFlash": true,
        "SmokeColor": "team",
        "GrenadeQuotas": { "weapon_flashbang": 2 },
      },
    },
    "warmup_dm": {
      "Player": {
        "Enabled": true,
        "HealOnKill": 35,
      },
    },
  },
  "Maps": {
    "awp_*": {
      "Presets": ["one_tap"],
      "WeaponDatas": {
        "weapon_awp": {
          "UnlimitedClip": true,
          "WeaponQuota": {},
        },
      },
    },
  },
}
)JSONC";

    PluginConfig cfg;
    std::string err;
    AssertTrue(ConfigManager::LoadFromFiles(jsonc, {}, {}, cfg, err), "LoadFromFiles succeeds");
    AssertEqualStr("[SS] ", cfg.main.settings->prefix.value_or(""), "Prefix parsed");
    AssertTrue(cfg.main.settings->announceMapRulesOnRoundStart == true, "AnnounceMapRulesOnRoundStart");
    AssertEqualStr("hud", cfg.main.settings->announcementMode.value_or(""), "AnnouncementMode");
    AssertEqualStr("right", cfg.main.settings->hudMenuPosition.value_or(""), "HudMenuPosition");
    AssertEqualInt(2, static_cast<int>(cfg.main.weaponGroupQuotas.size()), "Group quotas count");
    AssertEqualInt(1, cfg.main.weaponGroupQuotas.at("snipers").teamQuota.at(0), "Sniper team quota");
    AssertEqualInt(2, cfg.main.weaponGroupQuotas.at("snipers").globalQuota.at(0), "Sniper global quota");
    AssertEqualInt(1, cfg.main.weaponGroupQuotas.at("heavy").teamQuota.at(0), "Shorthand group quota");
    AssertTrue(!cfg.main.weaponDatas.at("weapon_ak47").clip.has_value(), "Negative Clip ignored");
    AssertTrue(!cfg.main.weaponDatas.at("weapon_ak47").ammo.has_value(), "Negative Ammo ignored");

    auto resolved = MapRuleResolver::ResolveForMap(cfg, "awp_lego_2");
    AssertTrue(resolved.player.has_value() && resolved.player->armor == 100, "Preset applied Armor");
    AssertTrue(resolved.player->helmet == true, "Preset applied Helmet");
    AssertTrue(resolved.player->healOnKill == 20, "Preset applied HealOnKill");
    AssertTrue(resolved.utility.has_value() && resolved.utility->noTeamFlash == true, "Preset applied NoTeamFlash");
    AssertEqualStr("team", resolved.utility->smokeColor.value_or(""), "Preset applied SmokeColor");
    AssertEqualInt(2, resolved.utility->grenadeQuotas.at("weapon_flashbang"), "GrenadeQuotas parsed");

    const auto* awp = resolved.FindWeaponRule("weapon_awp");
    AssertTrue(awp != nullptr, "AWP rule exists");
    if (awp)
    {
        AssertTrue(awp->clip == 10, "AWP string Clip '10' parsed as 10");
        AssertTrue(awp->price == 4500, "AWP Price");
        AssertFloatEqual(1.25f, awp->cycleTime.value_or(0.0f), "AWP CycleTime");
        AssertFloatEqual(215.0f, awp->maxSpeed.value_or(0.0f), "AWP MaxSpeed");
        AssertTrue(awp->unlimitedClip == true, "AWP UnlimitedClip from awp_*");
        AssertTrue(awp->noScopeOnly == true, "AWP NoScopeOnly inherited");
        AssertTrue(awp->blockDrop == true, "AWP BlockDrop inherited");
        AssertFloatEqual(3.5f, awp->autoRemoveDroppedAfterSeconds.value_or(0.0f), "AWP AutoRemoveDropped");
        AssertTrue(!MapRuleResolver::ResolveQuotaLimit(awp->weaponQuota, awp->mapSpecificQuota, "awp_lego_2", 5).has_value(),
                   "Empty WeaponQuota={} clears quota");
    }

    // WarmupPreset overlay
    auto warmupResolved = MapRuleResolver::ResolveForMap(cfg, "awp_lego_2", "", true, "");
    AssertTrue(warmupResolved.player.has_value() && warmupResolved.player->healOnKill == 35, "WarmupPreset overrides HealOnKill");

    // Live runtime preset override
    auto liveResolved = MapRuleResolver::ResolveForMap(cfg, "de_dust2", "", false, "one_tap");
    AssertTrue(liveResolved.player.has_value() && liveResolved.player->armor == 100, "Runtime preset override applies");
}

void TestMapPatternMatching()
{
    MapPatternKind kind{};
    int spec = 0;

    AssertTrue(MapRuleResolver::MatchesMapPattern("*", "de_dust2", "", kind, spec), "* matches");
    AssertTrue(kind == MapPatternKind::Default, "* kind");

    AssertTrue(MapRuleResolver::MatchesMapPattern("aim_", "aim_redline", "", kind, spec), "aim_ prefix");
    AssertTrue(kind == MapPatternKind::Prefix, "aim_ kind");
    AssertEqualInt(4, spec, "aim_ spec");

    AssertTrue(MapRuleResolver::MatchesMapPattern("aim_pistol_", "aim_pistol_map", "", kind, spec), "aim_pistol_ prefix");
    AssertTrue(kind == MapPatternKind::Prefix, "aim_pistol_ kind");
    AssertEqualInt(11, spec, "aim_pistol_ spec");

    AssertTrue(MapRuleResolver::MatchesMapPattern("_lego_", "awp_lego_2", "", kind, spec), "_lego_ contains");
    AssertTrue(kind == MapPatternKind::Contains, "_lego_ kind");

    AssertTrue(MapRuleResolver::MatchesMapPattern("regex:^aim_.*pistol", "aim_pistol_2", "", kind, spec), "Regex matches");
    AssertTrue(kind == MapPatternKind::Regex, "Regex kind");

    AssertTrue(MapRuleResolver::MatchesMapPattern("workshop:3070244462", "surf_ski_2", "3070244462", kind, spec), "Workshop ID matches");
    AssertTrue(kind == MapPatternKind::Exact, "Workshop kind");

    AssertEqualStr("de_dust2", MapRuleResolver::NormalizeMapName("maps/de_dust2.vpk"), "NormalizeMapName strips path and .vpk");
}

void TestLayerInheritanceAndResets()
{
    const char* mainJson = R"JSON(
{
  "Main": {
    "WeaponDatas": {
      "weapon_deagle": {
        "OnlyHeadshot": true,
        "Damage": "=85",
        "Clip": 14
      }
    }
  },
  "Maps": {
    "de_*": {
      "WeaponDatas": {
        "weapon_deagle": {
          "OnlyHeadshot": false,
          "Damage": "default",
          "Clip": null
        }
      }
    }
  }
}
)JSON";

    std::vector<NamedFileContent> mapFiles = {
        {"de_dust2.json", R"JSON(
{
  "InheritGlobal": false,
  "WeaponDatas": {
    "weapon_awp": {
      "WeaponQuota": { "0": 1 }
    }
  },
  "Loadout": {
    "Enabled": true,
    "StripWeaponsOnSpawn": true,
    "GiveWeapons": ["weapon_knife", "weapon_glock"]
  }
}
)JSON"}};

    PluginConfig cfg;
    std::string err;
    AssertTrue(ConfigManager::LoadFromFiles(mainJson, mapFiles, {}, cfg, err), "LoadFromFiles layers");

    auto mirage = MapRuleResolver::ResolveForMap(cfg, "de_mirage");
    const auto* deagleMirage = mirage.FindWeaponRule("weapon_deagle");
    AssertTrue(deagleMirage != nullptr, "Mirage deagle exists");
    if (deagleMirage)
    {
        AssertTrue(deagleMirage->onlyHeadshot == false, "Explicit false overrides global true");
        AssertTrue(!deagleMirage->damage.has_value(), "Damage='default' clears inherited Damage");
        AssertTrue(!deagleMirage->clip.has_value(), "Clip=null clears inherited Clip");
    }

    auto dust2 = MapRuleResolver::ResolveForMap(cfg, "de_dust2");
    AssertTrue(dust2.FindWeaponRule("weapon_deagle") == nullptr, "InheritGlobal=false drops global deagle");
    AssertTrue(dust2.FindWeaponRule("weapon_awp") != nullptr, "de_dust2.json adds awp");
    AssertTrue(dust2.loadout.has_value() && dust2.loadout->stripWeaponsOnSpawn == true, "de_dust2.json Loadout");
}

void TestDamageEvaluation()
{
    WeaponRule wr;
    wr.damage = "=50";
    wr.headDamage = "*2";
    wr.limbDamage = "*0.5";
    wr.distanceDamage = "0-10:*1.2;10-30:*1.0;30+:*0.5";

    PlayerRule pr;
    pr.enabled = true;
    pr.fallDamageMultiplier = 0.0f;
    pr.selfDamage = false;
    pr.friendlyFire = false;

    auto res = MapRuleResolver::EvaluateWeaponDamage(&wr, &pr, 40.0f, HitGroupConst::Generic, false, false, false, 0.0f, true);
    AssertTrue(res.block && res.newDamage == 0.0f, "FallDamageMultiplier=0 blocks fall damage");

    res = MapRuleResolver::EvaluateWeaponDamage(&wr, &pr, 40.0f, HitGroupConst::Chest, true, false, false, 1.0f, false);
    AssertTrue(res.block, "SelfDamage=false blocks self damage");

    res = MapRuleResolver::EvaluateWeaponDamage(&wr, &pr, 40.0f, HitGroupConst::Chest, false, true, false, 5.0f, false);
    AssertTrue(res.block, "FriendlyFire=false blocks teammate damage");

    res = MapRuleResolver::EvaluateWeaponDamage(&wr, &pr, 33.0f, HitGroupConst::Head, false, false, false, 5.0f, false);
    AssertTrue(!res.block, "Headshot not blocked");
    AssertFloatEqual(120.0f, res.newDamage, "Headshot + Distance formula = 120");

    res = MapRuleResolver::EvaluateWeaponDamage(&wr, &pr, 33.0f, HitGroupConst::LeftLeg, false, false, false, 35.0f, false);
    AssertTrue(!res.block, "Limb not blocked");
    AssertFloatEqual(12.5f, res.newDamage, "Limb + Far distance = 12.5");

    WeaponRule awpNoScope;
    awpNoScope.noScopeOnly = true;
    awpNoScope.noScopeDamage = "*1.5";
    awpNoScope.oneTapHeadshot = true;

    res = MapRuleResolver::EvaluateWeaponDamage(&awpNoScope, nullptr, 115.0f, HitGroupConst::Chest, false, false, true, 10.0f, false);
    AssertTrue(res.block, "NoScopeOnly blocks scoped shot");

    res = MapRuleResolver::EvaluateWeaponDamage(&awpNoScope, nullptr, 115.0f, HitGroupConst::Chest, false, false, false, 10.0f, false);
    AssertTrue(!res.block, "NoScopeOnly allows noscope shot");
    AssertFloatEqual(172.5f, res.newDamage, "NoScopeDamage *1.5");

    WeaponRule hsOnly;
    hsOnly.onlyHeadshot = true;
    res = MapRuleResolver::EvaluateWeaponDamage(&hsOnly, nullptr, 35.0f, HitGroupConst::Chest, false, false, false, 10.0f, false);
    AssertTrue(res.block, "OnlyHeadshot blocks chest hit");
}

void TestAcquireRestrictions()
{
    AssertTrue(MapRuleResolver::EvaluateAcquireRestriction(false, true, false, false, std::nullopt, 0), "BlockUsing blocks buy");
    AssertTrue(!MapRuleResolver::EvaluateAcquireRestriction(false, true, true, true, std::nullopt, 0), "IgnorePickUpFromBlockUsing allows pickup");
    AssertTrue(!MapRuleResolver::EvaluateAcquireRestriction(true, true, false, false, std::optional<int>(0), 5), "Bypass ignores all blocks and quotas");
    AssertTrue(MapRuleResolver::EvaluateAcquireRestriction(false, false, false, false, std::optional<int>(1), 1), "Team quota blocks at limit");
    AssertTrue(MapRuleResolver::EvaluateAcquireRestriction(false, false, false, false, std::nullopt, 0, false, false, std::optional<int>(2), 2), "Global quota blocks at limit");
    AssertTrue(MapRuleResolver::EvaluateAcquireRestriction(false, false, false, false, std::nullopt, 0, false, false, std::nullopt, 0, true), "Group quota blocks");
    AssertTrue(MapRuleResolver::EvaluateAcquireRestriction(false, false, false, false, std::nullopt, 0, false, false, std::nullopt, 0, false, true), "Menu restriction blocks");
}

void TestColorAndCatalog()
{
    RgbColor c{};
    AssertTrue(MapRuleResolver::TryParseColorRgb("#FF8000", TeamConst::None, c), "Hex color parses");
    AssertFloatEqual(255.0f, c.r, "Hex R");
    AssertFloatEqual(128.0f, c.g, "Hex G");
    AssertFloatEqual(0.0f, c.b, "Hex B");

    AssertTrue(MapRuleResolver::TryParseColorRgb("team", TeamConst::CT, c), "Team CT color parses");
    AssertFloatEqual(60.0f, c.r, "CT R");

    AssertTrue(MapRuleResolver::TryParseColorRgb("10 20 300", TeamConst::None, c), "RGB clamps");
    AssertFloatEqual(255.0f, c.b, "RGB B clamped to 255");

    AssertEqualStr("weapon_ak47", WeaponCatalog::ResolveShortAlias("ak"), "Alias ak -> weapon_ak47");
    AssertEqualStr("weapon_m4a1_silencer", WeaponCatalog::ResolveShortAlias("m4a1"), "Alias m4a1 -> weapon_m4a1_silencer");
    AssertEqualStr("weapon_deagle", WeaponCatalog::ResolveShortAlias("deagle"), "Alias deagle -> weapon_deagle");
    AssertEqualInt(14, WeaponCatalog::GetGrenadeAmmoSlot(43), "Flashbang ammo slot 14");
    AssertTrue(WeaponCatalog::IsKnifeClassname("weapon_knife_karambit"), "Knife prefix check");
}

void TestMenusValidationAndSimulation()
{
    const char* cfgJson = R"JSONC(
{
  "Main": {
    "Settings": { "Prefix": "[gold][SourceSystem][default] " }
  },
  "Maps": {
    "aim_": {
      "WeaponDatas": {
        "weapon_awp": { "BlockUsing": true }
      },
      "WeaponMenu": {
        "Enabled": true,
        "Mode": "Full",
        "AllowedCategories": ["rifles", "snipers", "pistols"]
      }
    },
    "aim_pistol_": {
      "WeaponMenu": {
        "Enabled": true,
        "Mode": "PistolOnly",
        "RestrictOtherWeapons": true,
        "AllowedCategories": ["pistols"]
      }
    }
  }
}
)JSONC";

    PluginConfig cfg;
    std::string err;
    AssertTrue(ConfigManager::LoadFromFiles(cfgJson, {}, {}, cfg, err), "Menu test config parses");

    auto aim = MapRuleResolver::ResolveForMap(cfg, "aim_redline");
    auto lists = MapRuleResolver::ResolveMenuWeaponLists(&*aim.weaponMenu, aim, false);
    AssertTrue(!lists.primaries.empty() && !lists.pistols.empty(), "Aim full menu has primaries & pistols");
    bool awpPresent = false;
    for (const auto& w : lists.primaries)
        if (w == "weapon_awp") awpPresent = true;
    AssertTrue(!awpPresent, "Blocked weapon_awp excluded from menu");

    auto pistolMap = MapRuleResolver::ResolveForMap(cfg, "aim_pistol_2");
    AssertTrue(!MapRuleResolver::IsWeaponAllowedByMenu(&*pistolMap.weaponMenu, pistolMap, "weapon_ak47"), "PistolOnly restricts rifles");
    AssertTrue(MapRuleResolver::IsWeaponAllowedByMenu(&*pistolMap.weaponMenu, pistolMap, "weapon_deagle"), "PistolOnly allows deagle");
    AssertTrue(MapRuleResolver::IsWeaponAllowedByMenu(&*pistolMap.weaponMenu, pistolMap, "weapon_knife"), "PistolOnly allows knife");

    auto issues = ConfigManager::ValidateConfig(cfg);
    AssertEqualInt(0, static_cast<int>(issues.size()), "Valid config has 0 validation issues");

    auto simLines = ConfigManager::SimulateForMap(cfg, "aim_redline", "", "awp", false, "");
    AssertTrue(simLines.size() >= 3, "Simulate returns diagnostic lines");

    // Parachute kinematics
    AssertFloatEqual(-85.0f, ParachuteKinematics::ComputeTargetFallSpeed(85.0f), "Target fall speed");
    AssertFloatEqual(-85.0f, ParachuteKinematics::ComputeNextFallVelocity(-200.0f, 85.0f, 0.0f, true), "Instant clamp with decrease=0");
    AssertFloatEqual(-195.0f, ParachuteKinematics::ComputeNextFallVelocity(-200.0f, 85.0f, 5.0f, true), "Linear step increase");
    AssertTrue(ParachuteKinematics::AreGravityScalesEqual(0.1f, 0.10001f), "Gravity epsilon equality");

    // Chat color formatting
    std::string formatted = ConfigManager::FormatChatColors("[gold][SourceSystem][default] Ok");
    AssertTrue(!formatted.empty() && formatted[0] == ' ', "Leading space added before leading color byte");
    AssertEqualStr("[SourceSystem] Ok", ConfigManager::StripColorTags("[gold][SourceSystem][default] Ok"), "StripColorTags");
}

} // namespace

int main()
{
    TestFullJsoncParsingAndPresets();
    TestMapPatternMatching();
    TestLayerInheritanceAndResets();
    TestDamageEvaluation();
    TestAcquireRestrictions();
    TestColorAndCatalog();
    TestMenusValidationAndSimulation();

    if (g_failures > 0)
    {
        std::cerr << g_failures << " test(s) failed.\n";
        return 1;
    }

    std::cout << "All SourceSystem unit tests passed.\n";
    return 0;
}
