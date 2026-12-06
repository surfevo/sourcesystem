#include "features/vdata_manager.h"
#include "core/jsonc.h"
#include "core/map_rule_resolver.h"
#include "core/weapon_catalog.h"

namespace sourcesystem
{

namespace
{

const char* kGrenadeClassnames[] = {
    "weapon_hegrenade",
    "weapon_flashbang",
    "weapon_smokegrenade",
    "weapon_molotov",
    "weapon_incgrenade",
    "weapon_decoy"
};

bool IsGrenade(std::string_view name)
{
    for (const char* g : kGrenadeClassnames)
    {
        if (EqualsIgnoreCase(g, name))
            return true;
    }
    return false;
}

} // namespace

void VDataManager::ClearTracking()
{
    m_snapshots.clear();
}

const OriginalVDataSnapshot* VDataManager::FindSnapshot(const std::string& weaponName) const
{
    std::string key = ToLowerAscii(weaponName);
    auto it = m_snapshots.find(key);
    return it != m_snapshots.end() ? &it->second : nullptr;
}

void VDataManager::CaptureIfMissing(const std::string& weaponName, uint16_t defIndex, CCSWeaponBaseVData* pVData)
{
    if (!pVData)
        return;
    std::string key = ToLowerAscii(weaponName);
    if (m_snapshots.find(key) != m_snapshots.end())
        return;

    OriginalVDataSnapshot snap;
    snap.defIndex = defIndex;
    snap.maxClip1 = pVData->m_iMaxClip1();
    snap.defaultClip1 = pVData->m_iDefaultClip1();
    snap.primaryReserveAmmoMax = pVData->m_nPrimaryReserveAmmoMax();
    snap.price = pVData->m_nPrice();
    snap.killAward = pVData->m_nKillAward();
    snap.cycleTime0 = pVData->m_flCycleTime().m_flValues()[0];
    snap.cycleTime1 = pVData->m_flCycleTime().m_flValues()[1];
    snap.maxSpeed0 = pVData->m_flMaxSpeed().m_flValues()[0];
    snap.maxSpeed1 = pVData->m_flMaxSpeed().m_flValues()[1];
    snap.attackMovespeedFactor = pVData->m_flAttackMovespeedFactor();
    snap.headshotMultiplier = pVData->m_flHeadshotMultiplier();
    snap.armorRatio = pVData->m_flArmorRatio();
    snap.penetration = pVData->m_flPenetration();
    snap.range = pVData->m_flRange();
    snap.rangeModifier = pVData->m_flRangeModifier();
    snap.numBullets = pVData->m_nNumBullets();
    snap.spread0 = pVData->m_flSpread().m_flValues()[0];
    snap.spread1 = pVData->m_flSpread().m_flValues()[1];
    snap.inaccuracyStand0 = pVData->m_flInaccuracyStand().m_flValues()[0];
    snap.inaccuracyStand1 = pVData->m_flInaccuracyStand().m_flValues()[1];
    snap.inaccuracyCrouch0 = pVData->m_flInaccuracyCrouch().m_flValues()[0];
    snap.inaccuracyCrouch1 = pVData->m_flInaccuracyCrouch().m_flValues()[1];
    snap.inaccuracyJump0 = pVData->m_flInaccuracyJump().m_flValues()[0];
    snap.inaccuracyJump1 = pVData->m_flInaccuracyJump().m_flValues()[1];
    snap.inaccuracyMove0 = pVData->m_flInaccuracyMove().m_flValues()[0];
    snap.inaccuracyMove1 = pVData->m_flInaccuracyMove().m_flValues()[1];
    snap.recoilMagnitude0 = pVData->m_flRecoilMagnitude().m_flValues()[0];
    snap.recoilMagnitude1 = pVData->m_flRecoilMagnitude().m_flValues()[1];
    snap.recoilAngle0 = pVData->m_flRecoilAngle().m_flValues()[0];
    snap.recoilAngle1 = pVData->m_flRecoilAngle().m_flValues()[1];
    snap.deployDuration = pVData->m_flDeployDuration();
    snap.isFullAuto = pVData->m_bIsFullAuto();
    snap.unzoomsAfterShot = pVData->m_bUnzoomsAfterShot();
    snap.throwVelocity = pVData->m_flThrowVelocity();
    snap.smokeColor = pVData->m_vSmokeColor();
    m_snapshots.emplace(std::move(key), snap);
}

void VDataManager::ApplyRuleToVData(
    const std::string& weaponName,
    CCSWeaponBaseVData* pVData,
    const OriginalVDataSnapshot& orig,
    const WeaponRule* pRule,
    const UtilityRule* pUtility)
{
    if (!pVData)
        return;

    pVData->m_iMaxClip1 = (pRule && pRule->clip.has_value()) ? *pRule->clip : orig.maxClip1;
    pVData->m_iDefaultClip1 = (pRule && pRule->clip.has_value()) ? *pRule->clip : orig.defaultClip1;
    pVData->m_nPrimaryReserveAmmoMax = (pRule && pRule->ammo.has_value()) ? *pRule->ammo : orig.primaryReserveAmmoMax;
    pVData->m_nPrice = (pRule && pRule->price.has_value()) ? *pRule->price : orig.price;
    pVData->m_nKillAward = (pRule && pRule->killAward.has_value()) ? *pRule->killAward : orig.killAward;

    pVData->m_flCycleTime().m_flValues()[0] = (pRule && pRule->cycleTime.has_value()) ? *pRule->cycleTime : orig.cycleTime0;
    pVData->m_flCycleTime().m_flValues()[1] = (pRule && pRule->cycleTime.has_value()) ? *pRule->cycleTime : orig.cycleTime1;

    pVData->m_flMaxSpeed().m_flValues()[0] = (pRule && pRule->maxSpeed.has_value()) ? *pRule->maxSpeed : orig.maxSpeed0;
    pVData->m_flMaxSpeed().m_flValues()[1] = (pRule && pRule->maxSpeed.has_value()) ? *pRule->maxSpeed : orig.maxSpeed1;

    pVData->m_flAttackMovespeedFactor = (pRule && pRule->attackMovespeedFactor.has_value()) ? *pRule->attackMovespeedFactor : orig.attackMovespeedFactor;
    pVData->m_flHeadshotMultiplier = (pRule && pRule->headshotMultiplier.has_value()) ? *pRule->headshotMultiplier : orig.headshotMultiplier;
    pVData->m_flArmorRatio = (pRule && pRule->armorRatio.has_value()) ? *pRule->armorRatio : orig.armorRatio;
    pVData->m_flPenetration = (pRule && pRule->penetration.has_value()) ? *pRule->penetration : orig.penetration;
    pVData->m_flRange = (pRule && pRule->range.has_value()) ? *pRule->range : orig.range;
    pVData->m_flRangeModifier = (pRule && pRule->rangeModifier.has_value()) ? *pRule->rangeModifier : orig.rangeModifier;
    pVData->m_nNumBullets = (pRule && pRule->numBullets.has_value()) ? *pRule->numBullets : orig.numBullets;

    pVData->m_flSpread().m_flValues()[0] = (pRule && pRule->spread.has_value()) ? *pRule->spread : orig.spread0;
    pVData->m_flSpread().m_flValues()[1] = (pRule && pRule->spread.has_value()) ? *pRule->spread : orig.spread1;

    pVData->m_flInaccuracyStand().m_flValues()[0] = (pRule && pRule->inaccuracyStand.has_value()) ? *pRule->inaccuracyStand : orig.inaccuracyStand0;
    pVData->m_flInaccuracyStand().m_flValues()[1] = (pRule && pRule->inaccuracyStand.has_value()) ? *pRule->inaccuracyStand : orig.inaccuracyStand1;

    pVData->m_flInaccuracyCrouch().m_flValues()[0] = (pRule && pRule->inaccuracyCrouch.has_value()) ? *pRule->inaccuracyCrouch : orig.inaccuracyCrouch0;
    pVData->m_flInaccuracyCrouch().m_flValues()[1] = (pRule && pRule->inaccuracyCrouch.has_value()) ? *pRule->inaccuracyCrouch : orig.inaccuracyCrouch1;

    pVData->m_flInaccuracyJump().m_flValues()[0] = (pRule && pRule->inaccuracyJump.has_value()) ? *pRule->inaccuracyJump : orig.inaccuracyJump0;
    pVData->m_flInaccuracyJump().m_flValues()[1] = (pRule && pRule->inaccuracyJump.has_value()) ? *pRule->inaccuracyJump : orig.inaccuracyJump1;

    pVData->m_flInaccuracyMove().m_flValues()[0] = (pRule && pRule->inaccuracyMove.has_value()) ? *pRule->inaccuracyMove : orig.inaccuracyMove0;
    pVData->m_flInaccuracyMove().m_flValues()[1] = (pRule && pRule->inaccuracyMove.has_value()) ? *pRule->inaccuracyMove : orig.inaccuracyMove1;

    pVData->m_flRecoilMagnitude().m_flValues()[0] = (pRule && pRule->recoilMagnitude.has_value()) ? *pRule->recoilMagnitude : orig.recoilMagnitude0;
    pVData->m_flRecoilMagnitude().m_flValues()[1] = (pRule && pRule->recoilMagnitude.has_value()) ? *pRule->recoilMagnitude : orig.recoilMagnitude1;

    pVData->m_flRecoilAngle().m_flValues()[0] = (pRule && pRule->recoilAngle.has_value()) ? *pRule->recoilAngle : orig.recoilAngle0;
    pVData->m_flRecoilAngle().m_flValues()[1] = (pRule && pRule->recoilAngle.has_value()) ? *pRule->recoilAngle : orig.recoilAngle1;

    pVData->m_flDeployDuration = (pRule && pRule->deployDuration.has_value()) ? *pRule->deployDuration : orig.deployDuration;
    pVData->m_bIsFullAuto = (pRule && pRule->isFullAuto.has_value()) ? *pRule->isFullAuto : orig.isFullAuto;
    pVData->m_bUnzoomsAfterShot = (pRule && pRule->unzoomsAfterShot.has_value()) ? *pRule->unzoomsAfterShot : orig.unzoomsAfterShot;

    std::optional<float> throwVel = pRule ? pRule->throwVelocity : std::nullopt;
    if (!throwVel.has_value() && pUtility && pUtility->enabled != false && IsGrenade(weaponName))
        throwVel = pUtility->throwVelocity;
    pVData->m_flThrowVelocity = throwVel.has_value() ? *throwVel : orig.throwVelocity;

    std::string smokeSpec = (pRule && pRule->smokeColor.has_value()) ? *pRule->smokeColor : "";
    if (smokeSpec.empty() && pUtility && pUtility->enabled != false && EqualsIgnoreCase(weaponName, "weapon_smokegrenade"))
        smokeSpec = pUtility->smokeColor.value_or("");

    RgbColor parsed{};
    if (!smokeSpec.empty() && MapRuleResolver::TryParseColorRgb(smokeSpec, TeamConst::None, parsed))
        pVData->m_vSmokeColor = Vector(parsed.r, parsed.g, parsed.b);
    else
        pVData->m_vSmokeColor = orig.smokeColor;
}

void VDataManager::ReconcileAll(const ResolvedMapConfig& activeConfig)
{
    const UtilityRule* utility = (activeConfig.utility.has_value() && activeConfig.utility->enabled != false)
                                     ? &(*activeConfig.utility)
                                     : nullptr;

    for (const auto& kv : m_snapshots)
    {
        CCSWeaponBaseVData* pVData = CCSWeaponBaseVData::FromKey(kv.first.c_str(), -1);
        if (!pVData)
            continue;

        const WeaponRule* rule = activeConfig.FindWeaponRule(kv.first);
        if (rule && rule->enabled == false)
            rule = nullptr;

        ApplyRuleToVData(kv.first, pVData, kv.second, rule, utility);
    }

    for (const auto& kv : activeConfig.weaponDatas)
    {
        if (kv.second.enabled == false || !kv.second.HasAnyVDataOverride())
            continue;
        if (FindSnapshot(kv.first) != nullptr)
            continue;
        ApplyProactiveByClassname(kv.first, &kv.second, utility);
    }

    if (utility && (utility->throwVelocity.has_value() || (utility->smokeColor.has_value() && !utility->smokeColor->empty())))
    {
        for (const char* grenade : kGrenadeClassnames)
        {
            if (FindSnapshot(grenade) != nullptr)
                continue;
            if (!EqualsIgnoreCase(grenade, "weapon_smokegrenade") && !utility->throwVelocity.has_value())
                continue;
            const WeaponRule* wRule = activeConfig.FindWeaponRule(grenade);
            ApplyProactiveByClassname(grenade, wRule, utility);
        }
    }
}

void VDataManager::ApplyProactiveByClassname(const std::string& weaponName, const WeaponRule* pRule, const UtilityRule* pUtility)
{
    CCSWeaponBaseVData* pVData = CCSWeaponBaseVData::FromKey(weaponName.c_str(), -1);
    if (!pVData)
        return;

    uint16_t defIndex = WeaponCatalog::GetDefIndexByClassname(weaponName);
    CaptureIfMissing(weaponName, defIndex, pVData);
    if (const auto* snap = FindSnapshot(weaponName))
        ApplyRuleToVData(weaponName, pVData, *snap, pRule, pUtility);
}

void VDataManager::RestoreAllOriginal()
{
    for (const auto& kv : m_snapshots)
    {
        CCSWeaponBaseVData* pVData = CCSWeaponBaseVData::FromKey(kv.first.c_str(), -1);
        if (pVData)
            ApplyRuleToVData(kv.first, pVData, kv.second, nullptr, nullptr);
    }
}

} // namespace sourcesystem
