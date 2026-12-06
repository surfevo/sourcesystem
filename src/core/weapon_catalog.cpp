#include "core/weapon_catalog.h"
#include "core/jsonc.h"

namespace sourcesystem
{

const std::vector<WeaponCatalogEntry>& WeaponCatalog::All()
{
    static const std::vector<WeaponCatalogEntry> kEntries = {
        // Rifles
        {"weapon_ak47", "AK-47", "rifles", WeaponSlotCategory::Primary, 7, -1},
        {"weapon_m4a1", "M4A4", "rifles", WeaponSlotCategory::Primary, 16, -1},
        {"weapon_m4a1_silencer", "M4A1-S", "rifles", WeaponSlotCategory::Primary, 60, -1},
        {"weapon_aug", "AUG", "rifles", WeaponSlotCategory::Primary, 8, -1},
        {"weapon_sg556", "SG 553", "rifles", WeaponSlotCategory::Primary, 39, -1},
        {"weapon_famas", "FAMAS", "rifles", WeaponSlotCategory::Primary, 10, -1},
        {"weapon_galilar", "Galil AR", "rifles", WeaponSlotCategory::Primary, 13, -1},

        // Snipers
        {"weapon_awp", "AWP", "snipers", WeaponSlotCategory::Primary, 9, -1},
        {"weapon_ssg08", "SSG 08", "snipers", WeaponSlotCategory::Primary, 40, -1},
        {"weapon_scar20", "SCAR-20", "snipers", WeaponSlotCategory::Primary, 38, -1},
        {"weapon_g3sg1", "G3SG1", "snipers", WeaponSlotCategory::Primary, 11, -1},

        // SMGs
        {"weapon_mp9", "MP9", "smgs", WeaponSlotCategory::Primary, 34, -1},
        {"weapon_mac10", "MAC-10", "smgs", WeaponSlotCategory::Primary, 17, -1},
        {"weapon_mp5sd", "MP5-SD", "smgs", WeaponSlotCategory::Primary, 23, -1},
        {"weapon_mp7", "MP7", "smgs", WeaponSlotCategory::Primary, 33, -1},
        {"weapon_ump45", "UMP-45", "smgs", WeaponSlotCategory::Primary, 24, -1},
        {"weapon_p90", "P90", "smgs", WeaponSlotCategory::Primary, 19, -1},
        {"weapon_bizon", "PP-Bizon", "smgs", WeaponSlotCategory::Primary, 26, -1},

        // Shotguns & Heavy
        {"weapon_xm1014", "XM1014", "shotguns", WeaponSlotCategory::Primary, 25, -1},
        {"weapon_nova", "Nova", "shotguns", WeaponSlotCategory::Primary, 35, -1},
        {"weapon_mag7", "MAG-7", "shotguns", WeaponSlotCategory::Primary, 27, -1},
        {"weapon_sawedoff", "Sawed-Off", "shotguns", WeaponSlotCategory::Primary, 29, -1},
        {"weapon_m249", "M249", "heavy", WeaponSlotCategory::Primary, 14, -1},
        {"weapon_negev", "Negev", "heavy", WeaponSlotCategory::Primary, 28, -1},

        // Pistols
        {"weapon_deagle", "Desert Eagle", "pistols", WeaponSlotCategory::Pistol, 1, -1},
        {"weapon_usp_silencer", "USP-S", "pistols", WeaponSlotCategory::Pistol, 61, -1},
        {"weapon_glock", "Glock-18", "pistols", WeaponSlotCategory::Pistol, 4, -1},
        {"weapon_p250", "P250", "pistols", WeaponSlotCategory::Pistol, 36, -1},
        {"weapon_fiveseven", "Five-SeveN", "pistols", WeaponSlotCategory::Pistol, 3, -1},
        {"weapon_tec9", "Tec-9", "pistols", WeaponSlotCategory::Pistol, 30, -1},
        {"weapon_cz75a", "CZ75-Auto", "pistols", WeaponSlotCategory::Pistol, 63, -1},
        {"weapon_elite", "Dual Berettas", "pistols", WeaponSlotCategory::Pistol, 2, -1},
        {"weapon_hkp2000", "P2000", "pistols", WeaponSlotCategory::Pistol, 32, -1},
        {"weapon_revolver", "R8 Revolver", "pistols", WeaponSlotCategory::Pistol, 64, -1},

        // Grenades & Equipment
        {"weapon_hegrenade", "HE Grenade", "grenades", WeaponSlotCategory::Grenade, 44, 13},
        {"weapon_flashbang", "Flashbang", "grenades", WeaponSlotCategory::Grenade, 43, 14},
        {"weapon_smokegrenade", "Smoke Grenade", "grenades", WeaponSlotCategory::Grenade, 45, 15},
        {"weapon_molotov", "Molotov", "grenades", WeaponSlotCategory::Grenade, 46, 16},
        {"weapon_incgrenade", "Incendiary", "grenades", WeaponSlotCategory::Grenade, 48, 16},
        {"weapon_decoy", "Decoy", "grenades", WeaponSlotCategory::Grenade, 47, 17},
        {"weapon_taser", "Zeus x27", "equipment", WeaponSlotCategory::Equipment, 31, -1},
        {"weapon_c4", "C4 Explosive", "equipment", WeaponSlotCategory::Equipment, 49, -1},
        {"weapon_knife", "Knife", "equipment", WeaponSlotCategory::Knife, 42, -1},
    };
    return kEntries;
}

const std::vector<std::pair<const char*, const char*>>& WeaponCatalog::ShortAliases()
{
    static const std::vector<std::pair<const char*, const char*>> kAliases = {
        {"ak", "weapon_ak47"},
        {"ak47", "weapon_ak47"},
        {"m4", "weapon_m4a1"},
        {"m4a4", "weapon_m4a1"},
        {"m4a1", "weapon_m4a1_silencer"},
        {"m4a1s", "weapon_m4a1_silencer"},
        {"m4s", "weapon_m4a1_silencer"},
        {"aug", "weapon_aug"},
        {"sg", "weapon_sg556"},
        {"sg553", "weapon_sg556"},
        {"krieg", "weapon_sg556"},
        {"famas", "weapon_famas"},
        {"galil", "weapon_galilar"},
        {"awp", "weapon_awp"},
        {"ssg", "weapon_ssg08"},
        {"scout", "weapon_ssg08"},
        {"scar", "weapon_scar20"},
        {"g3", "weapon_g3sg1"},
        {"mp9", "weapon_mp9"},
        {"mac10", "weapon_mac10"},
        {"mp5", "weapon_mp5sd"},
        {"mp7", "weapon_mp7"},
        {"ump", "weapon_ump45"},
        {"p90", "weapon_p90"},
        {"bizon", "weapon_bizon"},
        {"xm", "weapon_xm1014"},
        {"nova", "weapon_nova"},
        {"mag7", "weapon_mag7"},
        {"sawedoff", "weapon_sawedoff"},
        {"m249", "weapon_m249"},
        {"negev", "weapon_negev"},
        {"deagle", "weapon_deagle"},
        {"deag", "weapon_deagle"},
        {"usp", "weapon_usp_silencer"},
        {"usps", "weapon_usp_silencer"},
        {"glock", "weapon_glock"},
        {"p250", "weapon_p250"},
        {"fiveseven", "weapon_fiveseven"},
        {"57", "weapon_fiveseven"},
        {"tec9", "weapon_tec9"},
        {"cz", "weapon_cz75a"},
        {"cz75", "weapon_cz75a"},
        {"dual", "weapon_elite"},
        {"elites", "weapon_elite"},
        {"p2000", "weapon_hkp2000"},
        {"revolver", "weapon_revolver"},
        {"r8", "weapon_revolver"},
    };
    return kAliases;
}

const WeaponCatalogEntry* WeaponCatalog::FindByClassname(std::string_view classname)
{
    std::string clean = TrimAscii(classname);
    if (clean.empty())
        return nullptr;

    for (const auto& e : All())
    {
        if (EqualsIgnoreCase(e.classname, clean))
            return &e;
    }
    return nullptr;
}

const WeaponCatalogEntry* WeaponCatalog::FindByDefIndex(uint16_t defIndex)
{
    for (const auto& e : All())
    {
        if (e.defIndex == defIndex)
            return &e;
    }
    // Knife variants (500..526, 42, 59)
    if (defIndex == 42 || defIndex == 59 || (defIndex >= 500 && defIndex < 5000))
    {
        for (const auto& e : All())
        {
            if (e.slotCategory == WeaponSlotCategory::Knife)
                return &e;
        }
    }
    return nullptr;
}

std::string WeaponCatalog::GetDisplayName(std::string_view classname)
{
    if (const auto* e = FindByClassname(classname))
        return e->displayName;

    std::string clean = TrimAscii(classname);
    if (StartsWithIgnoreCase(clean, "weapon_"))
        clean = clean.substr(7);
    for (char& c : clean)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return clean;
}

std::string WeaponCatalog::GetClassnameByDefIndex(uint16_t defIndex)
{
    if (const auto* e = FindByDefIndex(defIndex))
        return e->classname;
    return {};
}

uint16_t WeaponCatalog::GetDefIndexByClassname(std::string_view classname)
{
    if (const auto* e = FindByClassname(classname))
        return e->defIndex;
    return 0;
}

bool WeaponCatalog::IsKnownWeapon(std::string_view classname)
{
    return FindByClassname(classname) != nullptr || IsKnifeClassname(classname);
}

bool WeaponCatalog::IsKnifeClassname(std::string_view classname)
{
    std::string clean = TrimAscii(classname);
    if (clean.empty())
        return false;
    return StartsWithIgnoreCase(clean, "weapon_knife") ||
           EqualsIgnoreCase(clean, "weapon_bayonet");
}

bool WeaponCatalog::IsPrimaryWeapon(std::string_view classname)
{
    const auto* e = FindByClassname(classname);
    return e && e->slotCategory == WeaponSlotCategory::Primary;
}

bool WeaponCatalog::IsPistolWeapon(std::string_view classname)
{
    const auto* e = FindByClassname(classname);
    return e && e->slotCategory == WeaponSlotCategory::Pistol;
}

bool WeaponCatalog::IsGrenadeClassname(std::string_view classname)
{
    const auto* e = FindByClassname(classname);
    return e && e->slotCategory == WeaponSlotCategory::Grenade;
}

int WeaponCatalog::GetGrenadeAmmoSlot(uint16_t defIndex)
{
    switch (defIndex)
    {
        case 43: return 14; // weapon_flashbang
        case 44: return 13; // weapon_hegrenade
        case 45: return 15; // weapon_smokegrenade
        case 46: return 16; // weapon_molotov
        case 47: return 17; // weapon_decoy
        case 48: return 16; // weapon_incgrenade
        default: return -1;
    }
}

std::string WeaponCatalog::ResolveGroupName(std::string_view classname)
{
    if (const auto* e = FindByClassname(classname))
        return e->groupName;
    return {};
}

std::vector<std::string> WeaponCatalog::GetWeaponsForCategoryOrGroup(std::string_view groupOrCategory)
{
    std::string key = ToLowerAscii(TrimAscii(groupOrCategory));
    std::vector<std::string> out;
    if (key.empty())
        return out;

    for (const auto& e : All())
    {
        if (key == "primary")
        {
            if (e.slotCategory == WeaponSlotCategory::Primary)
                out.emplace_back(e.classname);
        }
        else if (key == e.groupName)
        {
            out.emplace_back(e.classname);
        }
    }
    return out;
}

std::string WeaponCatalog::ResolveShortAlias(std::string_view token)
{
    std::string clean = ToLowerAscii(TrimAscii(token));
    if (clean.empty())
        return {};
    for (const auto& kv : ShortAliases())
    {
        if (clean == kv.first)
            return kv.second;
    }
    return {};
}

} // namespace sourcesystem
