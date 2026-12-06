#pragma once

#include "core/config_types.h"

#include <source2mod/sdk/schema/classes/CCSWeaponBaseVData.h>
#include <vector.h>

#include <map>
#include <string>

namespace sourcesystem
{

struct OriginalVDataSnapshot
{
    uint16_t defIndex = 0;
    int32_t maxClip1 = 0;
    int32_t defaultClip1 = 0;
    int32_t primaryReserveAmmoMax = 0;
    int32_t price = 0;
    int32_t killAward = 0;
    float cycleTime0 = 0.0f;
    float cycleTime1 = 0.0f;
    float maxSpeed0 = 0.0f;
    float maxSpeed1 = 0.0f;
    float attackMovespeedFactor = 1.0f;
    float headshotMultiplier = 1.0f;
    float armorRatio = 1.0f;
    float penetration = 1.0f;
    float range = 0.0f;
    float rangeModifier = 1.0f;
    int32_t numBullets = 1;
    float spread0 = 0.0f;
    float spread1 = 0.0f;
    float inaccuracyStand0 = 0.0f;
    float inaccuracyStand1 = 0.0f;
    float inaccuracyCrouch0 = 0.0f;
    float inaccuracyCrouch1 = 0.0f;
    float inaccuracyJump0 = 0.0f;
    float inaccuracyJump1 = 0.0f;
    float inaccuracyMove0 = 0.0f;
    float inaccuracyMove1 = 0.0f;
    float recoilMagnitude0 = 0.0f;
    float recoilMagnitude1 = 0.0f;
    float recoilAngle0 = 0.0f;
    float recoilAngle1 = 0.0f;
    float deployDuration = 0.0f;
    bool isFullAuto = false;
    bool unzoomsAfterShot = false;
    float throwVelocity = 0.0f;
    Vector smokeColor{};
};

class VDataManager
{
public:
    void ClearTracking();
    void CaptureIfMissing(const std::string& weaponName, uint16_t defIndex, CCSWeaponBaseVData* pVData);
    void ApplyRuleToVData(
        const std::string& weaponName,
        CCSWeaponBaseVData* pVData,
        const OriginalVDataSnapshot& orig,
        const WeaponRule* pRule,
        const UtilityRule* pUtility);
    void ReconcileAll(const ResolvedMapConfig& activeConfig);
    void RestoreAllOriginal();

    const OriginalVDataSnapshot* FindSnapshot(const std::string& weaponName) const;

private:
    void ApplyProactiveByClassname(const std::string& weaponName, const WeaponRule* pRule, const UtilityRule* pUtility);

    std::map<std::string, OriginalVDataSnapshot> m_snapshots;
};

} // namespace sourcesystem
