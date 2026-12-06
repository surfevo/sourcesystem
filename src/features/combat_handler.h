#pragma once

#include "features/plugin_context.h"

#include <source2mod/ISource2ModEvents.h>
#include <source2mod/ISource2ModHooks.h>

#include <cstdint>
#include <map>

namespace sourcesystem
{

class CombatHandler
{
public:
    void Initialize(IRuntimeHost* host);
    void Shutdown();
    void ClearKillStreaks();
    void OnEntitySpawned(CEntityInstance* pEntity);

private:
    HookReturn<std::int64_t> OnTakeDamagePre(TakeDamageContext& ctx, bool post);
    Action OnWeaponFire(IGameEvent* pEvent, bool post, bool& dontBroadcast);
    Action OnPlayerDeath(IGameEvent* pEvent, bool post, bool& dontBroadcast);

    std::string ResolveDamageWeaponName(CTakeDamageInfo* pInfo) const;

    IRuntimeHost* m_host = nullptr;
    Source2ModHookId m_takeDamageHook = 0;
    Source2ModEventHookId m_weaponFireHook = 0;
    Source2ModEventHookId m_playerDeathHook = 0;
    std::map<uint64_t, int> m_killStreaks;
};

} // namespace sourcesystem
