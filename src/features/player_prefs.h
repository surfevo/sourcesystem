#pragma once

#include <source2mod/ISource2ModCookies.h>
#include <source2mod/sdk/schema/classes/CCSPlayerController.h>

#include <cstdint>
#include <map>
#include <string>

namespace sourcesystem
{

struct PlayerPreferences
{
    std::string selectedPrimary;
    std::string selectedPistol;
    std::string selectedPistolOnly;
    bool autoOpenOnSpawn = true;
    bool parachuteEnabled = true;
};

class PlayerPrefsManager
{
public:
    void Initialize(bool cookiesEnabled);
    void Shutdown();

    PlayerPreferences& GetOrCreate(CCSPlayerController* pPlayer);
    const PlayerPreferences* Find(CCSPlayerController* pPlayer) const;

    void Save(CCSPlayerController* pPlayer);
    void LoadForSlot(CPlayerSlot slot);
    void ClearSlot(int slot);

private:
    bool m_cookiesEnabled = true;
    Source2ModCookieId m_cookiePrimary = 0;
    Source2ModCookieId m_cookiePistol = 0;
    Source2ModCookieId m_cookiePistolOnly = 0;
    Source2ModCookieId m_cookieAutoOpen = 0;
    Source2ModCookieId m_cookieParachute = 0;
    Source2ModCookiesListenerId m_cachedListenerId = 0;

    std::map<uint64_t, PlayerPreferences> m_steamPrefs;
    std::map<int, PlayerPreferences> m_slotPrefs;
};

} // namespace sourcesystem
