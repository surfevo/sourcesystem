#pragma once

#include "features/plugin_context.h"

#include <source2mod/ISource2ModEvents.h>

namespace sourcesystem
{

class UtilityHandler
{
public:
    void Initialize(IRuntimeHost* host);
    void Shutdown();
    void OnEntitySpawned(CEntityInstance* pEntity);

private:
    Action OnPlayerBlind(IGameEvent* pEvent, bool post, bool& dontBroadcast);
    Action OnGrenadeThrown(IGameEvent* pEvent, bool post, bool& dontBroadcast);

    IRuntimeHost* m_host = nullptr;
    Source2ModEventHookId m_blindHook = 0;
    Source2ModEventHookId m_grenadeHook = 0;
};

} // namespace sourcesystem
