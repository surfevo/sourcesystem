#include "features/player_prefs.h"

#include <source2mod/ISource2ModPlugin.h>
#include <cstring>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

void PlayerPrefsManager::Initialize(bool cookiesEnabled)
{
    m_cookiesEnabled = cookiesEnabled;
    if (!m_cookiesEnabled || !g_pSource2ModCookies)
        return;

    m_cookiePrimary = g_pSource2ModCookies->RegisterCookie("ss_primary", "SourceSystem preferred primary weapon", SOURCE2MOD_COOKIE_PUBLIC);
    m_cookiePistol = g_pSource2ModCookies->RegisterCookie("ss_pistol", "SourceSystem preferred pistol weapon", SOURCE2MOD_COOKIE_PUBLIC);
    m_cookiePistolOnly = g_pSource2ModCookies->RegisterCookie("ss_pistol_only", "SourceSystem preferred pistol-only weapon", SOURCE2MOD_COOKIE_PUBLIC);
    m_cookieAutoOpen = g_pSource2ModCookies->RegisterCookie("ss_auto_open", "SourceSystem auto-open weapon menu on spawn (1/0)", SOURCE2MOD_COOKIE_PUBLIC);
    m_cookieParachute = g_pSource2ModCookies->RegisterCookie("ss_parachute", "SourceSystem personal parachute enabled (1/0)", SOURCE2MOD_COOKIE_PUBLIC);

    m_cachedListenerId = g_pSource2ModCookies->AddCookiesCachedListener([this](CPlayerSlot slot) {
        LoadForSlot(slot);
    });
}

void PlayerPrefsManager::Shutdown()
{
    if (g_pSource2ModCookies && m_cachedListenerId != 0)
    {
        g_pSource2ModCookies->RemoveCookiesCachedListener(m_cachedListenerId);
        m_cachedListenerId = 0;
    }
    m_steamPrefs.clear();
    m_slotPrefs.clear();
}

void PlayerPrefsManager::LoadForSlot(CPlayerSlot slot)
{
    if (!m_cookiesEnabled || !g_pSource2ModCookies || !slot.IsValid())
        return;
    if (!g_pSource2ModCookies->AreCookiesCached(slot))
        return;

    CCSPlayerController* pPlayer = CBasePlayerController::FromSlot(slot);
    if (!pPlayer || pPlayer->IsBot())
        return;

    PlayerPreferences& prefs = GetOrCreate(pPlayer);
    char buf[SOURCE2MOD_COOKIE_MAX_VALUE_LENGTH + 1] = {};

    if (m_cookiePrimary != 0 && g_pSource2ModCookies->GetCookie(slot, m_cookiePrimary, buf, sizeof(buf)) && buf[0] != '\0')
        prefs.selectedPrimary = buf;
    if (m_cookiePistol != 0 && g_pSource2ModCookies->GetCookie(slot, m_cookiePistol, buf, sizeof(buf)) && buf[0] != '\0')
        prefs.selectedPistol = buf;
    if (m_cookiePistolOnly != 0 && g_pSource2ModCookies->GetCookie(slot, m_cookiePistolOnly, buf, sizeof(buf)) && buf[0] != '\0')
        prefs.selectedPistolOnly = buf;
    if (m_cookieAutoOpen != 0 && g_pSource2ModCookies->GetCookie(slot, m_cookieAutoOpen, buf, sizeof(buf)) && buf[0] != '\0')
        prefs.autoOpenOnSpawn = (buf[0] != '0');
    if (m_cookieParachute != 0 && g_pSource2ModCookies->GetCookie(slot, m_cookieParachute, buf, sizeof(buf)) && buf[0] != '\0')
        prefs.parachuteEnabled = (buf[0] != '0');
}

void PlayerPrefsManager::Save(CCSPlayerController* pPlayer)
{
    if (!m_cookiesEnabled || !g_pSource2ModCookies || !pPlayer || pPlayer->IsBot())
        return;

    CPlayerSlot slot = pPlayer->GetPlayerSlot();
    if (!slot.IsValid() || !g_pSource2ModCookies->AreCookiesCached(slot))
        return;

    const PlayerPreferences& prefs = GetOrCreate(pPlayer);
    if (m_cookiePrimary != 0 && !prefs.selectedPrimary.empty())
        g_pSource2ModCookies->SetCookie(slot, m_cookiePrimary, prefs.selectedPrimary.c_str());
    if (m_cookiePistol != 0 && !prefs.selectedPistol.empty())
        g_pSource2ModCookies->SetCookie(slot, m_cookiePistol, prefs.selectedPistol.c_str());
    if (m_cookiePistolOnly != 0 && !prefs.selectedPistolOnly.empty())
        g_pSource2ModCookies->SetCookie(slot, m_cookiePistolOnly, prefs.selectedPistolOnly.c_str());
    if (m_cookieAutoOpen != 0)
        g_pSource2ModCookies->SetCookie(slot, m_cookieAutoOpen, prefs.autoOpenOnSpawn ? "1" : "0");
    if (m_cookieParachute != 0)
        g_pSource2ModCookies->SetCookie(slot, m_cookieParachute, prefs.parachuteEnabled ? "1" : "0");
}

PlayerPreferences& PlayerPrefsManager::GetOrCreate(CCSPlayerController* pPlayer)
{
    if (!pPlayer)
    {
        static PlayerPreferences dummy;
        return dummy;
    }

    uint64_t sid = pPlayer->GetSteamID();
    int slotIdx = pPlayer->GetSlot();
    if (sid != 0 && !pPlayer->IsBot())
    {
        auto it = m_steamPrefs.find(sid);
        if (it == m_steamPrefs.end())
        {
            PlayerPreferences initial;
            auto slotIt = m_slotPrefs.find(slotIdx);
            if (slotIt != m_slotPrefs.end())
                initial = slotIt->second;
            it = m_steamPrefs.emplace(sid, std::move(initial)).first;
        }
        return it->second;
    }

    return m_slotPrefs[slotIdx];
}

const PlayerPreferences* PlayerPrefsManager::Find(CCSPlayerController* pPlayer) const
{
    if (!pPlayer)
        return nullptr;

    uint64_t sid = pPlayer->GetSteamID();
    if (sid != 0 && !pPlayer->IsBot())
    {
        auto it = m_steamPrefs.find(sid);
        if (it != m_steamPrefs.end())
            return &it->second;
    }

    auto slotIt = m_slotPrefs.find(pPlayer->GetSlot());
    return slotIt != m_slotPrefs.end() ? &slotIt->second : nullptr;
}

void PlayerPrefsManager::ClearSlot(int slot)
{
    m_slotPrefs.erase(slot);
}

} // namespace sourcesystem
