#if defined _sourcesystem_included
 #endinput
#endif
#define _sourcesystem_included

/**
 * Copies the current normalized map name into buffer. Returns bytes written.
 */
native int SourceSystem_GetCurrentMap(char[] buffer, int maxlen);

/**
 * Returns true if the weapon classname (e.g. "weapon_awp") is blocked for the client (0 = global check).
 */
native bool SourceSystem_IsWeaponBlocked(const char[] weaponName, int client = 0);

/**
 * Opens the SourceSystem weapon/pistol menu for a client. Returns true on success.
 */
native bool SourceSystem_OpenWeaponMenu(int client);

/**
 * Reloads config.jsonc, maps/* and presets/* from disk.
 */
native void SourceSystem_ReloadConfig();

/**
 * Activates a live preset by name, or clears it when empty / "off".
 */
native bool SourceSystem_SetPreset(const char[] presetName);

/**
 * Copies the active live preset name (or "" if none) into buffer. Returns bytes written.
 */
native int SourceSystem_GetActivePreset(char[] buffer, int maxlen);

public SharedPlugin __pl_sourcesystem =
{
    name = "sourcesystem",
    file = "sourcesystem.smx",
#if defined REQUIRE_PLUGIN
    required = 1,
#else
    required = 0,
#endif
};
