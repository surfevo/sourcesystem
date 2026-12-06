#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sourcesystem
{

enum class WeaponSlotCategory
{
    Primary,
    Pistol,
    Knife,
    Grenade,
    Equipment
};

struct WeaponCatalogEntry
{
    const char* classname;
    const char* displayName;
    const char* groupName;
    WeaponSlotCategory slotCategory;
    uint16_t defIndex;
    int grenadeAmmoSlot;
};

class WeaponCatalog
{
public:
    static const std::vector<WeaponCatalogEntry>& All();
    static const WeaponCatalogEntry* FindByClassname(std::string_view classname);
    static const WeaponCatalogEntry* FindByDefIndex(uint16_t defIndex);
    static std::string GetDisplayName(std::string_view classname);
    static std::string GetClassnameByDefIndex(uint16_t defIndex);
    static uint16_t GetDefIndexByClassname(std::string_view classname);
    static bool IsKnownWeapon(std::string_view classname);
    static bool IsKnifeClassname(std::string_view classname);
    static bool IsPrimaryWeapon(std::string_view classname);
    static bool IsPistolWeapon(std::string_view classname);
    static bool IsGrenadeClassname(std::string_view classname);
    static int GetGrenadeAmmoSlot(uint16_t defIndex);
    static std::string ResolveGroupName(std::string_view classname);
    static std::vector<std::string> GetWeaponsForCategoryOrGroup(std::string_view groupOrCategory);
    static std::string ResolveShortAlias(std::string_view token);
    static const std::vector<std::pair<const char*, const char*>>& ShortAliases();
};

} // namespace sourcesystem
