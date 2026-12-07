# SourceSystem

[![Source2Mod](https://img.shields.io/badge/Source2Mod-C%2B%2B20-blue.svg)](https://github.com/Source2Mod/source2mod-sdk)
[![Language](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](https://en.cppreference.com/w/cpp/20)
[![Game](https://img.shields.io/badge/CS2-Dedicated%20Server-orange.svg)](https://www.counter-strike.net/)
[![GitHub](https://img.shields.io/badge/GitHub-surfevo%2Fsourcesystem-181717.svg?logo=github)](https://github.com/surfevo/sourcesystem)

**Türkçe** | [English](README.en.md)

**Counter-Strike 2 / Source2Mod (C++20)** için harita tabanlı silah kuralları, hasar ve VData geçersiz kılma, doğuş ekipmanı (loadout), utility yardımcıları, paraşüt, anti-spam/yer temizleyici ve gelişmiş silah/yönetim menüsü eklentisi.

> **Yapay Zeka Destekli Geliştirme Notu:** Bu eklenti yapay zeka desteği ile (mimari tasarım, C++20 geliştirme, birim testleri ve dokümantasyon aşamalarında LLM kullanılarak) geliştirilmiş, oyun içinde test edilip iyileştirilmiştir.

---

## Ekran Görüntüleri ve Medya

> Aşağıdaki yer tutucu görselleri kullanmak için ekran görüntülerinizi `docs/images/` klasörüne koyun (veya doğrudan GitHub görsel bağlantılarını yapıştırın).

| Silah Menüsü (Panorama HUD) | Yönetici Menüsü ve Canlı Ön Ayarlar |
| :---: | :---: |
| ![SourceSystem Silah Menüsü](docs/images/sourcesystem-weapon-menu.png) | ![SourceSystem Yönetici Menüsü](docs/images/sourcesystem-admin-menu.png) |
| *`CustomhudManager_s2m` (`HudMenu`) ve `CenterHtmlMenu` yedeği* | *Oyun içi yönetici menüsü, canlı preset ve `sm_ss_info`* |

| Özel VData ve Hasar Kuralları | Paraşüt ve Utility Efektleri |
| :---: | :---: |
| ![VData ve Hasar Kuralları](docs/images/sourcesystem-combat.png) | ![Paraşüt ve Smoke Rengi](docs/images/sourcesystem-utility.png) |
| *Çalışma zamanı `CCSWeaponBaseVData`, bölge hasarı ve sadece HS* | *`E` tuşu ile paraşüt ve özel `SmokeColor` efektleri* |

---

## Özellikler

- **Harita Kuralları ve Kalıtım (`maps/*.jsonc` & `presets/*.jsonc`)**:
  - Tam ad, önek (`aim_*`), içerik (`_word_`), regex (`regex:`) ve Workshop harita ID (`workshop:<id>`) eşleştirme + öncelik sıralaması.
  - `InheritGlobal`, reset belirteçleri ve otomatik ısınma ön ayarı (`Settings.WarmupPreset`).
  - Yalnızca aktif haritaya özel canlı ön ayar (`sm_ss_preset <ad|off>`).
- **Silah VData ve Hasar Kuralları**:
  - `CCSWeaponBaseVData` alanlarını çalışma zamanında değiştirir (şarjör/yedek mermi, fiyat, kill ödülü, atış hızı, hareket hızı, kafa çarpanı, zırh delme, isabet/sekme, tam otomatik modu vb.) ve harita çıkışında/kapatmada orijinal değerlere geri yükler.
  - Hasar formülleri (`*1.5`, `/2`, `+10`, `=100`), bölge bazlı hasar (`HeadDamage`, `ChestDamage`, `StomachDamage`, `LimbDamage`), mesafe bazlı hasar (`DistanceDamage`), sadece headshot (`OnlyHeadshot` / `OneTapHeadshot`), dürbünsüz kısıtlama/bonus (`NoScopeOnly`, `RequireScope`, `NoScopeDamage`).
  - Öldürme ödülleri: şarjör/yedek mermi yenileme, can/zırh yenileme, killstreak hız bonusu ve duyurusu.
- **Edinim, Kota ve Drop Yönetimi**:
  - Silah ve silah grubu kotaları (`WeaponQuota`, `GlobalQuota`, `MapSpecificQuota`, `WeaponGroupQuotas`), bypass izinleri.
  - Satın alma, yerden alma, kullanma ve yere atma engelleme + atılan silahları süre sonunda otomatik silme.
- **Doğuş Ekipmanı (Loadout) & Utility**:
  - Tüm oyuncular, T, CT ve VIP bayrakları için doğuşta silah temizleme/verme, can, zırh, kask, imha kiti, yer çekimi ve düşüş hasarı çarpanları.
  - Takım/kendini kör etmeyi engelleme, flash süresi çarpanı, özel smoke rengi (`SmokeColor`), fırlatma hızı, otomatik bomba yenileme ve el bombası kotaları (`Utility.GrenadeQuotas`).
- **Gelişmiş Silah & Yönetici Menüsü (`CustomhudManager_s2m` + `CenterHtmlMenu`)**:
  - `CustomhudManager_s2m` yüklüyse Panorama HUD menüsü (`HudMenu`, konum `left`/`center`/`right`), yüklü değilse otomatik olarak `CenterHtmlMenu` yedeğine düşer.
  - `Full`, `PistolOnly`, `PrimaryOnly` modları, önceki set / rastgele silah, doğuşta otomatik menü ve kişisel paraşüt anahtarı.
  - Cookie kalıcılığı (`ISource2ModCookies`) ile oyuncu seçimlerini (ana silah, tabanca, otomatik menü, paraşüt) saklar.
- **Paraşüt, Anti-Spam ve Paylaşılan API**:
  - `E` (`IN_USE`) ile çalışan yumuşak/doğrusal paraşüt (`sv_parachute` ConVar + opsiyonel `.vmdl` modeli, rehine taşırken devre dışı bırakma).
  - Drop/buy spam koruması, yerdeki eski silah/decoy temizleyici.
  - C++ (`ISourceSystemAPI` — `public/sourcesystem_api.h`) ve SourcePawn (`scripting/include/sourcesystem.inc`) API desteği.

---

## Kurulum

1. [GitHub Releases](https://github.com/surfevo/sourcesystem/releases) üzerinden `sourcesystem-linux.tar.gz` veya `sourcesystem-windows.zip` arşivini indirin.
2. `addons/` klasörünü sunucunuzdaki `game/csgo/` dizinine çıkartın.
3. *(İsteğe bağlı)* Panorama HUD silah menüsü için `CustomhudManager_s2m` eklentisini kurun. Kurulu değilse Source2Mod'un dahili `CenterHtmlMenu` arayüzü otomatik olarak devreye girer.
4. `addons/source2mod/configs/sourcesystem/` altındaki `config.jsonc`, `maps/*.jsonc`, `presets/*.jsonc` ve `translations/*.jsonc` dosyalarını sunucunuza göre düzenleyin.

---

## Komutlar (`sm_*`)

### Oyuncu Komutları
| Komut | Sohbet Tetikleyici | Açıklama |
| --- | --- | --- |
| `sm_guns [silah]` | `!guns`, `!silah`, `!weapons`, `!weapon`, `!pistol` | Silah menüsünü açar veya kısa adla silah seçer (ör. `!guns ak`). |
| `sm_parachute` | `!parachute`, `!parasut` | Kişisel paraşütü açıp kapatır. |
| *(Kısa Silah Adları)* | `!ak`, `!m4`, `!m4a1`, `!awp`, `!deagle`, `!usp`, `!glock`, `!ssg` vb. | `EnableQuickWeaponShortcuts` açıkken hızlı silah kuşanır. |

### Yönetici Komutları
| Komut | İzin | Açıklama |
| --- | --- | --- |
| `sm_sourcesystem`, `sm_ss` | `sourcesystem.admin` | Oyun içinden yönetici menüsünü açar; konsolda durum özetini ve alt komut yardımını gösterir. |
| `sm_ss_reload` | `sourcesystem.reload` | Tüm yapılandırma ve çeviri dosyalarını diskten yeniden yükler. |
| `sm_ss_info` | `sourcesystem.info` | Aktif harita, katmanlar, preset, kural sayıları ve tur bilgilerini gösterir. |
| `sm_ss_preset <ad\|off>` | `sourcesystem.admin` | Canlı preset etkinleştirir veya kapatır. |
| `sm_ss_simulate <harita> [silah]` | `sourcesystem.info` | Belirtilen harita/silah için çözümlenen kuralları dry-run olarak gösterir. |
| `sm_ss_validate` | `sourcesystem.admin` | Tüm yapılandırma dosyalarını hatalara/uyarılara karşı doğrular. |
| `sm_ss_stats` | `sourcesystem.info` | Eklenti çalışma istatistiklerini (kill, headshot, yenileme, engelleme, temizleme) yazdırır. |
| `sm_cleanweapons` | `sourcesystem.admin` | Yerdeki korumalı olmayan silah/bombaları anında temizler. |
| `sm_antispam [clean\|toggle]` | `sourcesystem.admin` | Anti-spam durumunu görüntüler, açıp kapatır veya temizlik çalıştırır. |

---

## İzinler (`permissions.json`)

- `sourcesystem.admin` — Tam yönetici erişimi ve admin menüsü
- `sourcesystem.reload` — Yapılandırma yenileme komutu
- `sourcesystem.info` — Durum, istatistik ve simülasyon komutları
- `sourcesystem.bypass` — Silah/kısıtlama/kota bypass yetkisi

---

## Yapılandırma Yapısı (`addons/source2mod/configs/sourcesystem/`)

- `config.jsonc`: Varsayılan global ayarlar (`Settings`, `WeaponDatas`, `WeaponGroupQuotas`, `Loadout`, `Player`, `Utility`, `WeaponMenu`, `AntiSpam`, `Parachute`).
- `maps/*.jsonc`: Harita desenine göre geçersiz kılmalar (ör. `aim_.jsonc`, `aim_pistol_.jsonc`).
- `presets/*.jsonc`: Haritalar veya `sm_ss_preset` tarafından çağrılabilen yeniden kullanılabilir kural paketleri (`hs_only.jsonc` vb.).
- `translations/*.jsonc`: Çoklu dil dosyaları (`tr.jsonc`, `en.jsonc`, `pt-BR.jsonc`).

---

## Geliştirici API'si

- **C++**: `public/sourcesystem_api.h` (`ISourceSystemAPI`, arayüz sürümü `"ISourceSystemAPI001"`)
- **SourcePawn**: `scripting/include/sourcesystem.inc` (`SourceSystem_GetCurrentMap`, `SourceSystem_IsWeaponBlocked`, `SourceSystem_OpenWeaponMenu`, `SourceSystem_ReloadConfig`, `SourceSystem_SetPreset`, `SourceSystem_GetActivePreset`)
