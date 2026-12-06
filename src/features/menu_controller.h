#pragma once

#include "core/map_rule_resolver.h"
#include "features/plugin_context.h"

#include <source2mod/ISource2ModMenus.h>
#include <ICustomhudManager.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace sourcesystem
{

class AntiSpamHandler;
class PlayerPrefsManager;

class MenuController
{
public:
    void Initialize(
        ISource2ModPlugin* owner,
        IRuntimeHost* host,
        PlayerPrefsManager* prefs,
        AntiSpamHandler* antiSpam);
    void Shutdown();
    void CleanupForPlayer(int slot);

    bool OpenWeaponMenu(CCSPlayerController* pPlayer, bool forceShow);
    bool OpenAdminMenu(CCSPlayerController* pPlayer);

private:
    IBaseMenu* AllocateMenu(
        int slot,
        std::string title,
        bool useHud,
        HudMenuPosition hudPos,
        bool dimBackground,
        bool captureInput,
        bool captureWhenDead,
        bool grid = false);

    void OpenBuiltMenu(CCSPlayerController* pPlayer, IBaseMenu* pRoot, bool useHud);
    void QueueRetireSlotMenus(int slot);
    void FlushRetiredMenus();

    void BuildPrimarySubmenu(
        CCSPlayerController* pPlayer,
        IBaseMenu* pSubmenu,
        const MenuWeaponListsResult& lists);
    void BuildPistolSubmenu(
        CCSPlayerController* pPlayer,
        IBaseMenu* pSubmenu,
        const MenuWeaponListsResult& lists);

    void BuildPresetsSubmenu(CCSPlayerController* pPlayer, IBaseMenu* pSubmenu);
    void BuildRuleTogglesSubmenu(CCSPlayerController* pPlayer, IBaseMenu* pSubmenu);
    void BuildRestrictionsSubmenu(CCSPlayerController* pPlayer, IBaseMenu* pSubmenu);

    void ReequipSavedLoadout(CCSPlayerController* pPlayer, const MenuWeaponListsResult& lists);

    static HudMenuPosition ParseHudPosition(std::string_view posStr);

    ISource2ModPlugin* m_owner = nullptr;
    IRuntimeHost* m_host = nullptr;
    PlayerPrefsManager* m_prefs = nullptr;
    AntiSpamHandler* m_antiSpam = nullptr;

    static constexpr int kMaxSlots = 65;
    std::array<std::vector<std::unique_ptr<IBaseMenu>>, kMaxSlots> m_slotMenus;
    std::vector<std::unique_ptr<IBaseMenu>> m_retiredMenus;
    bool m_flushScheduled = false;
};

} // namespace sourcesystem
