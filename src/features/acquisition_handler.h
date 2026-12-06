#pragma once

#include "features/plugin_context.h"

#include <source2mod/ISource2ModHooks.h>

#include <chrono>
#include <map>
#include <string>
#include <utility>

namespace sourcesystem
{

class AcquisitionHandler
{
public:
    void Initialize(IRuntimeHost* host);
    void Shutdown();
    void CleanupForPlayer(int slot);

    bool IsWeaponBlockedForPlayer(const std::string& weaponName, CCSPlayerController* pPlayer) const;

private:
    HookReturn<AcquireResult> OnCanAcquirePre(CanAcquireContext& ctx, bool post);
    HookReturn<void> OnDropWeaponPre(DropWeaponContext& ctx, bool post);
    HookReturn<void> OnDropWeaponPost(DropWeaponContext& ctx, bool post);

    bool ShouldSendRestrictedAlert(int slot, const std::string& weaponName, bool isPickUp);

    IRuntimeHost* m_host = nullptr;
    Source2ModHookId m_canAcquireHook = 0;
    Source2ModHookId m_dropPreHook = 0;
    Source2ModHookId m_dropPostHook = 0;
    std::map<std::pair<int, std::string>, std::chrono::steady_clock::time_point> m_alertCooldowns;
};

} // namespace sourcesystem
