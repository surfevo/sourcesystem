#pragma once

#include <cstddef>
#include <functional>

class CCSPlayerController;

#define SOURCESYSTEM_INTERFACE_VERSION "ISourceSystemAPI001"

/**
 * @brief Shared runtime API exposed by SourceSystem.
 *
 * Retrieve via GET_SOURCE2MOD_IFACE(pApi, ISourceSystemAPI, SOURCESYSTEM_INTERFACE_VERSION, ret, nullptr);
 * inside OnAllSource2ModPluginsLoaded().
 */
class ISourceSystemAPI
{
public:
    virtual ~ISourceSystemAPI() = default;

    virtual const char* GetCurrentMap() const = 0;
    virtual const char* GetCurrentWorkshopId() const = 0;
    virtual int GetActiveLayerCount() const = 0;
    virtual const char* GetActiveLayer(int index) const = 0;
    virtual bool IsWeaponMenuActive() const = 0;
    virtual const char* GetActivePreset() const = 0;

    virtual bool IsWeaponBlocked(const char* pszWeaponName, CCSPlayerController* pPlayer = nullptr) const = 0;
    virtual bool OpenWeaponMenu(CCSPlayerController* pPlayer) = 0;
    virtual bool SetActivePreset(const char* pszPresetName) = 0;
    virtual void ReloadConfiguration() = 0;

    using MapRulesAppliedCallback = std::function<void(const char* pszMapName)>;
    virtual int AddMapRulesAppliedListener(MapRulesAppliedCallback cb) = 0;
    virtual void RemoveMapRulesAppliedListener(int listenerId) = 0;
};
