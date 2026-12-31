# Sengoku Basara 2: Heroes — PC Port (Boss Mode Fork)

> **Community Fork Notice / Pemberitahuan Fork Komunitas (GNU GPL-3.0)**
>
> **EN:** This is a free, open-source community fork by **[Schryzon](https://github.com/Schryzon)** built on top of the original *Sengoku Basara 2: Heroes* Native PC Port and English/Indonesian translation by **[krixsan](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC)**. All original PC port work, launchers, and translations remain credited to **krixsan**. This fork adds **Boss Mode** (5 challenge difficulties led by **Maximum (True Boss)**), Boss form-change rules, stylized **`R2` Camera Lock-On**, authentic boss charge-up poses/voices and defeat voices on every stage, a refreshed **Sengoku `F1` menu**, smoother battle performance, and a fix for the Free Battle equipment black screen.
>
> **ID:** Ini adalah fork komunitas gratis & open-source oleh **[Schryzon](https://github.com/Schryzon)** yang dibangun di atas port PC native serta terjemahan Bahasa Inggris & Indonesia karya **[krixsan](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC)**. Seluruh port asli, launcher, dan terjemahan tetap merupakan karya **krixsan**. Fork ini menambahkan **Boss Mode** (5 tingkat kesulitan dengan **Maximum (Boss Asli)** sebagai tantangan utama), aturan transformasi boss, **Lock-On kamera `R2`**, pose & teriakan charge boss serta suara kekalahan asli di semua stage, desain ulang **menu `F1` bertema Sengoku**, performa pertempuran lebih lancar, dan perbaikan layar hitam saat persiapan Free Battle.

![Boss Mode Lock-On Showcase](screenshots/06_boss_mode_lockon.jpg)

*Screenshot captured using the full PS2 Indonesian translation patch by [DeZer04](https://github.com/DeZer04) ([sengoku-basara-2-heroes-id](https://github.com/DeZer04/sengoku-basara-2-heroes-id)).*

> **Legal Notice / Pemberitahuan Legal**
>
> **EN:** **No copyrighted Capcom game files are included.** You must own a legal PlayStation 2 copy of *Sengoku Basara 2: Heroes* (Japan, `SLPM-66848`) and supply your own extracted game files. See [DISCLAIMER.md](DISCLAIMER.md).
>
> **ID:** **Tidak ada file game Capcom berhak cipta yang disertakan.** Kamu wajib memiliki salinan legal PS2 *Sengoku Basara 2: Heroes* (Jepang, `SLPM-66848`) dan menggunakan file game milikmu sendiri. Lihat [DISCLAIMER.md](DISCLAIMER.md).

---

## How to Play (No Coding or Build Tools Needed) / Cara Main Tanpa Install Tools Build

You do **not** need Visual Studio, CMake, or any programming tools to play on Windows. Just download the ready-to-play package from our **[Releases](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod/releases)** page and use your own legal PS2 game files.

*(Kamu **tidak** perlu menginstall Visual Studio, CMake, atau alat coding apa pun untuk bermain di Windows. Cukup unduh paket siap pakai di halaman **[Releases](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod/releases)** dan gunakan salinan file PS2 legal milikmu.)*

### Option 1: Best Experience — With GUI Launcher & EN/ID Translations (Recommended)

1. Download **`Basara2_Heroes_NativePC_Portable.zip`** (and optionally **`Basara2_UI_Texture_Packs.zip`**) from upstream **[krixsan Releases](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC/releases)** and extract to a clean folder like `C:\Games\Basara2PC\`.
2. Download **`Basara2_BossMod_Windows_x64.zip`** from **[Schryzon Boss Mode Releases](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod/releases)** and extract it into that **same folder** (click **Replace** when asked to update `bin\ps2EntryRunner.exe`).
3. Double-click **`Basara2_Launcher.exe`**, select your own legal `SLPM_668.48` game folder (or extract your personal `.iso`), pick your language (`English` / `Bahasa Indonesia` / `Original JP`), and click **PLAY**.
4. Once in-game, press **`F1`** (or **`Select + Start`** on a gamepad) and open the **Boss Mode** tab to choose your difficulty and options anytime.

### Option 2: Quick Standalone Setup — Single Download

1. Download **`Basara2_BossMod_Windows_x64.zip`** from **[Schryzon Boss Mode Releases](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod/releases)** and extract it to a clean folder like `C:\Games\Basara2_BossMod\` (avoid `Program Files`).
2. Copy your own legal extracted PS2 game files (`SLPM_668.48`, `SYSTEM.CNF`, and the `LINKDATA` folder) into the `game\` folder inside it.
3. Double-click **`Play_Basara2_BossMod.bat`** (or drag `SLPM_668.48` directly onto `Play_Basara2_BossMod.bat`) and press **`F1`** in-game to configure Boss Mode, graphics, and controls.

*(Opsi 1 disarankan jika ingin launcher GUI `Basara2_Launcher.exe` beserta terjemahan EN/ID penuh: ekstrak rilis portabel upstream `krixsan`, lalu timpa dengan **`Basara2_BossMod_Windows_x64.zip`** dari halaman Releases kami. Opsi 2 cukup unduh **`Basara2_BossMod_Windows_x64.zip`**, taruh file PS2 legalmu ke folder `game\`, lalu jalankan **`Play_Basara2_BossMod.bat`**. Panduan lengkap ada di [Installation Guide](docs/INSTALL.md).)*

---

## Boss Mode Features (by Schryzon)

Play *Sengoku Basara 2: Heroes* using the rules, stances, voices, and combat presence of an enemy warlord boss — designed for both fun replayability and new speedrun categories. Every option can be toggled live in **`F1 -> Boss Mode`** and saves automatically to `boss_mod.ini`.

### Five Boss Mode Difficulties

| Difficulty | Max Battle Drive | How You Gain Battle Drive | Basara Art vs. Battle Drive | Special Boss Rules & Low-HP Auto-Refill |
|---|---|---|---|---|
| **Easy** | 3 stocks | Kills or full Basara Gauge | Independent *(using one does not drain the other)* | Standard survivability and damage |
| **Normal** *(Default)* | 1 stock | Kills or full Basara Gauge | Independent *(using one does not drain the other)* | Standard survivability and damage |
| **Hard** | 1 stock | Full Basara Gauge only *(kills do not grant Drive)* | Shared *(using either drains the other)* | Basara Gauge auto-refills at `<= 45%` HP; speeds up at Red HP |
| **Extreme** | 1 stock | Full Basara Gauge only *(kills do not grant Drive)* | **Basara Art is locked** *(Circle performs a Boss Charge-Up fake-out cry)*; Drive drains Basara | Basara Gauge auto-refills at `<= 45%` HP; speeds up at Red HP |
| **Maximum (True Boss)** | 1 stock | Full Basara Gauge only *(kills do not grant Drive)* | **Basara Art is locked**; Drive drains Basara; **during Drive, Basara fills from combat hits & item pickups only** *(passive auto-refill frozen)* | **True Boss NPC rules:** you can die during Battle Drive and take full incoming damage *(no 0-HP survival or Drive armor)*; outside Drive, auto-refill starts at `<= 50%` HP and speeds up at Red HP |

### Stylized `R2` Camera Lock-On

Press **`R2`** (`RT` / `Right Shift`) during battle to lock onto enemies with smooth camera tracking, a **top-right Sengoku target plate** (showing target tier, Enemy Boss name, and live HP bar), a torso reticle, and an overhead enemy pointer.

- **Smart Combat Priority:** Automatically targets nearby/visible **Enemy Bosses first**, then **Officers / Mini-Bosses**, then **Normal Soldiers** (distant enemies across the map will not hijack your camera).
- **Switching & Releasing Targets:** Tap **`D-Pad Left` / `D-Pad Right`** while locked on to cycle through nearby enemies without interfering with Left Stick movement, `L1` skill switching, or menus. Press **`R2`** again or briefly **hold the Right Stick** to unlock.

| Target Category | Badge (EN / ID) | Plate & Reticle Color | Extra Visuals |
|---|---|---|---|
| **Enemy Boss** | `BOSS` | **Crimson Red & Champagne Gold** | Displays warlord name + slightly larger torso reticle |
| **Officer / Mini-Boss** | `OFFICER` / `PERWIRA` | **Amber Gold** | Overhead pointer & live target HP bar |
| **Normal Soldier** | `SOLDIER` / `PRAJURIT` | **Ice Blue** | Overhead pointer & live target HP bar |

### Additional Boss Mode Highlights

- **Authentic Boss Charge-Up Pose, Aura & Voice (Every Stage):** Every playable character performs their real enemy-boss charge pose, glowing aura, sound effects, genuine battle cry (all 30 speaking fighters on any stage), and hyper-armor before Unique Skills (Triangle) and full-gauge Basara Arts (Circle). Blocking (`R1`) stays instant, and tapping Triangle mid-charge will not restart or extend the charge.
- **Boss Form-Change Rules:** Form-change and timed self-buff skills — including Date Masamune's **War Dance (Six Claws)**, Oda Nobunaga's **Chaos Form**, and hit-canceled buffs for Akechi Mitsuhide, Mori Ranmaru, and Mori Motonari — stay active even if you get hit or knocked back until their duration ends (just like enemy Bosses, while leaving Sasuke and Kasuga's Utsusemi counters intact). Date Masamune can also **guard during Six Claws**.
- **Authentic Defeat Voices:** Falling into your defeat animation plays your fighter's real boss defeat voice line (never misfiring on 0-HP survival effects).
- **Full Basara Gauge -> +1 Battle Drive:** Filling your Basara Gauge to 100% automatically awards `+1` Battle Drive stock (up to your active difficulty's cap) while keeping your Basara Gauge full.
- **Optional Instant Unlock Everything:** Turn on in `F1 -> Boss Mode` to unlock all 30 fighters (Lv 100), skills, weapons, armors, costumes, items, Extreme mode, Grand Tournament, stages, max money, and Gallery entries without overwriting what you currently have equipped.
- **Sengoku `F1` Menu & Stability Fixes:** Dark-gold-crimson in-game settings menu with a clean **Boss Mode** tab, an in-game `"Boss Mod by Schryzon"` credit under `krixsan`'s line when Boss Mode is active, smoother crowd-battle performance, and a fix for the Free Battle Equipment Select black screen.

---

## Original PC Port Features (by krixsan)

- **Native PC Controls & Remapping:** Full keyboard, mouse look (`WASD + Mouse`), and gamepad support with vibration and Hold-to-Mash accessibility.
- **True Widescreen & HD Resolution:** Native 16:9 / 21:9 widescreen camera, optional centered 4:3 HUD, and internal resolution scaling up to 8x.
- **Modern Visual Enhancements:** Optional SSAO, HDR Bloom, tone mapping, FXAA, sharpening, anisotropic filtering, and smooth upscaling filters (Lanczos / FSR1).
- **Full English & Indonesian Translation:** Covers menus, Basara Shop, weapons, armor, items, skills, Conquest mode, battle objectives, dialogues, live battle subtitles, and optional HD 2D UI texture packs (`Basara2_UI_Texture_Packs.zip`).
- **Locked 60 FPS Performance:** Smooth 60 FPS gameplay on modern Windows 10/11 and Linux x64 PCs using OpenGL 4.3+.

![Title Screen](screenshots/01_title_screen.png)

---

## Player Guides / Panduan Pemain

| Guide / Panduan | What You Will Find / Isi Panduan |
|---|---|
| [Installation Guide](docs/INSTALL.md) | Step-by-step zero-build Windows setup with your legal PS2 copy *(Panduan pasang mudah tanpa build di Windows)* |
| [Controls & Lock-On Guide](docs/CONTROLS.md) | Keyboard, mouse look, gamepad bindings, and `R2` Lock-On controls *(Kontrol & cara pakai Lock-On R2)* |
| [Settings Reference](docs/SETTINGS.md) | Every option in `F1 -> Boss Mode`, graphics, language, and audio *(Penjelasan lengkap semua menu pengaturan)* |
| [Frequently Asked Questions](docs/FAQ.md) | Plain answers about Maximum (True Boss), Lock-On, saves, and setup *(Tanya jawab seputar mod & game)* |
| [Mod & Texture Pack Guide](docs/MODS.md) | How to add `Basara2_UI_Texture_Packs.zip` and custom mods *(Cara pasang paket tekstur UI & mod)* |
| [Steam Deck & Linux Guide](docs/STEAM_DECK_GUIDE.md) | Playing on Linux x64 and Steam Deck *(Panduan Linux & Steam Deck)* |
| [Known Issues & Bug Reports](docs/KNOWN_ISSUES.md) | Current workarounds and how to report a bug *(Solusi masalah umum & cara lapor bug)* |
| [Changelog](CHANGELOG.md) | Full release history *(Catatan pembaruan)* |
| [Credits](docs/CREDITS.md) | Fork author, original port creator, and open-source licenses *(Kredit & lisensi)* |
| [Disclaimer](DISCLAIMER.md) & [License (GPL-3.0)](LICENSE.md) | Legal terms and GNU GPL-3.0 license *(Ketentuan legal & lisensi)* |

---

## Support, Credits & Contact / Dukungan, Kredit & Kontak

> **100% Free & Strictly Non-Commercial:** This Boss Mode fork, all upstream releases, translations, and UI packs are completely free under GNU GPL-3.0 with zero paywalls. Voluntary tips support open-source development and never sell or grant copyrighted Capcom game files or locked features.

### Boss Mode Fork Maintainer (Schryzon)
- **Repository:** [Schryzon/Basara-2-Heroes-Boss-Mod](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod) — Unofficial GPL-3.0 Community Fork
- **Support Schryzon (Optional Personal Tip Jar):**
  - **GitHub Sponsors:** [https://github.com/sponsors/Schryzon](https://github.com/sponsors/Schryzon)
  - **Ko-fi:** [https://ko-fi.com/schryzon](https://ko-fi.com/schryzon)
- **Fork Bug Reports (Boss Mode, Lock-On & Fork UI):** [Schryzon Fork Issues](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod/issues) *(Please do not report Boss Mode fork issues to upstream `krixsan`.)*

### Original PC Port Creator & Localization Lead (krixsan)
- **Upstream Repository:** [krixsan/Sengoku-Basara-2-Heroes-Port-PC](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC) (`Translated by krixsan`) — 100% Free Fan Project (*Gratis / Dilarang Dijual / Not for Sale*)
- **Support Original Creator krixsan (Optional Personal Tip Jar):** [https://trakteer.id/krixsan](https://trakteer.id/krixsan)
- **Upstream Bug Reports (Original Port & Translations):** [krixsan Upstream Issues](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC/issues)
- **Upstream Legal / Takedown Inquiries:** `krixsan4@gmail.com`

---

<details>
<summary><strong>For Developers: Build from Source (GPL-3.0) — Regular Players Do Not Need This</strong></summary>

> You do **not** need to build from source if you just want to play — grab the pre-built ZIP from **[Releases](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod/releases)** above.
>
> Developers compiling from source must supply their own legal `SLPM_668.48` PS2 executable so `ps2xRecomp` can generate the local translation files before building `ps2EntryRunner`.

- **Windows x64 (VS 2022 Build Tools + CMake):**
  ```powershell
  cmake -S PS2Recomp -B build-win -G "Visual Studio 17 2022" -A x64
  cmake --build build-win --config RelWithDebInfo --target ps2xRecomp
  .\build-win\ps2xRecomp\RelWithDebInfo\ps2xRecomp.exe config\recomp.toml
  msbuild build-win\ps2xRuntime\ps2EntryRunner.vcxproj /m:1 /p:CL_MPCount=1 /p:Configuration=RelWithDebInfo /p:Platform=x64
  .\launcher\windows\build_native_launcher.ps1
  ```

- **Linux x64:**
  ```bash
  cmake -S PS2Recomp -B build-linux -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS="-msse4.1"
  cmake --build build-linux --target ps2xRecomp -j$(nproc)
  ./build-linux/ps2xRecomp/ps2xRecomp config/recomp.toml
  cmake --build build-linux --target ps2EntryRunner -j$(nproc)
  cmake -S launcher/linux -B build-launcher -DCMAKE_BUILD_TYPE=Release -DPS2_LINUX_BUILD=$PWD/build-linux -DRAYLIB_SRC_DIR=$PWD/build-linux/_deps/raylib-src
  cmake --build build-launcher -j$(nproc)
  ```

</details>
