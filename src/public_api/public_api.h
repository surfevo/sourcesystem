#pragma once

#include "sourcesystem_api.h"
#include "features/plugin_context.h"

#include <map>
#include <string>
#include <string_view>

namespace sourcesystem
{

class PublicApiBridge : public ISourceSystemAPI
{
public:
    void Initialize(IRuntimeHost* host);
    void Shutdown();
    void NotifyMapRulesApplied(std::string_view mapName);

    // ISourceSystemAPI
    const char* GetCurrentMap() const override;
    const char* GetCurrentWorkshopId() const override;
    int GetActiveLayerCount() const override;
    const char* GetActiveLayer(int index) const override;
    bool IsWeaponMenuActive() const override;
    const char* GetActivePreset() const override;

    bool IsWeaponBlocked(const char* pszWeaponName, CCSPlayerController* pPlayer = nullptr) const override;
    bool OpenWeaponMenu(CCSPlayerController* pPlayer) override;
    bool SetActivePreset(const char* pszPresetName) override;
    void ReloadConfiguration() override;

    int AddMapRulesAppliedListener(MapRulesAppliedCallback cb) override;
    void RemoveMapRulesAppliedListener(int listenerId) override;

    IRuntimeHost* Host() const { return m_host; }

private:
    IRuntimeHost* m_host = nullptr;
    int m_nextListenerId = 1;
    std::map<int, MapRulesAppliedCallback> m_listeners;
};

} // namespace sourcesystem
