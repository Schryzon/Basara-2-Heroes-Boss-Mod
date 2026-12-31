# Sengoku Basara 2: Heroes — Native PC Port (Boss Mode Fork)

> **Community Fork Notice / Pemberitahuan Fork Komunitas (GPL-3.0)**
>
> **EN:** This is an unofficial community fork maintained by **[Schryzon](https://github.com/Schryzon)** based on the original native PC port and localization created by **[krixsan](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC)** (built on `PS2Recomp`). All upstream port engineering, launcher tools, and English/Indonesian translations remain credited to **krixsan** and upstream contributors. This fork adds **Boss Mode** (with 5 challenge difficulties including **Maximum**), Boss NPC form-change parity (War Dance & Six-Claws guarding), Kingdom Hearts-style **`R2` Lock-On** with D-Pad cycling, authentic boss charge-up animations and voices on every stage, authentic defeat voices on player death, a refreshed **Sengoku-themed `F1` menu**, a battle CPU performance boost, and a fix for the **Free Battle preparation black screen**, remaining 100% free and open-source under **GNU GPL-3.0**.
>
> **ID:** Repositori ini adalah fork komunitas tidak resmi yang dikelola oleh **[Schryzon](https://github.com/Schryzon)** berdasarkan port PC native dan lokalisasi asli karya **[krixsan](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC)** (berbasis `PS2Recomp`). Seluruh rekayasa port asli, launcher, dan terjemahan EN/ID tetap merupakan karya **krixsan** dan kontributor upstream. Fork ini menambahkan **Boss Mode** (dengan 5 tingkat kesulitan termasuk **Maximum**), paritas mode transformasi boss (War Dance & guard Six Claws), **Lock-On kamera `R2`** gaya Kingdom Hearts dengan pergantian target D-Pad, animasi & suara charge boss asli di semua stage, suara kekalahan asli saat pemain gugur, desain ulang **menu `F1` bertema Sengoku**, peningkatan performa CPU di pertempuran, serta perbaikan layar hitam **persiapan Free Battle**, tetap 100% gratis di bawah lisensi **GNU GPL-3.0**.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

![Title Screen](screenshots/01_title_screen.png)

> **Legal Notice / Pemberitahuan Legal**
>
> **EN:** This project is an unofficial, fan-made native PC port wrapper. **No copyrighted game files are included.** You MUST own a legal copy of *Sengoku Basara 2: Heroes* (PS2, Japan, `SLPM-66848`) and provide your own game files. See [DISCLAIMER.md](DISCLAIMER.md).
>
> **ID:** Proyek ini adalah wrapper port PC native tidak resmi buatan penggemar. **Tidak ada file game berhak cipta yang disertakan.** Kamu WAJIB memiliki salinan legal *Sengoku Basara 2: Heroes* (PS2, region Jepang, `SLPM-66848`) dan menyiapkan file game sendiri. Lihat [DISCLAIMER.md](DISCLAIMER.md).

---

## Boss Mode Fork Features (by Schryzon)

Play *Sengoku Basara 2: Heroes* as if your character were an enemy warlord boss — complete with authentic boss charge-ups, glowing auras, battle cries, hyper-armor, defeat lines, Boss NPC form-change rules, stylized `R2` Camera Lock-On, and five challenge difficulties built for both casual play and new speedrun categories. Press **`F1`** anytime in-game and open the **Boss Mode** tab to switch difficulties or adjust options live (all changes save automatically to `boss_mod.ini`).

### Five Boss Mode Difficulties

| Difficulty | Max Battle Drive Stocks | How You Gain Battle Drive | Basara Art vs. Battle Drive | Special Boss Rules & Low-HP Auto-Refill |
|---|---|---|---|---|
| **Easy** | 3 | Kills or full Basara Gauge | Independent *(using one does not drain the other)* | Standard game behavior |
| **Normal** *(Default)* | 1 | Kills or full Basara Gauge | Independent *(using one does not drain the other)* | Standard game behavior |
| **Hard** | 1 | Full Basara Gauge only *(kills do not grant Drive)* | Shared *(using either drains the other)* | Auto-refill starts at `<= 45%` HP; speeds up at Red HP |
| **Extreme (True Boss)** | 1 | Full Basara Gauge only *(kills do not grant Drive)* | **Basara Art is locked** *(Circle performs a Boss Charge-Up fake-out cry)*; Drive drains Basara | Auto-refill starts at `<= 45%` HP; speeds up at Red HP |
| **Maximum** | 1 | Full Basara Gauge only *(kills do not grant Drive)* | **Basara Art is locked**; Drive drains Basara; **Basara Gauge frozen during Battle Drive** | **You can die during Battle Drive** & take full Boss-NPC damage *(no 0-HP survival or 0.25x Drive armor)*; auto-refill starts at `<= 50%` HP and speeds up at Red HP |

### Key Boss Mode Highlights

- **Authentic Boss Charge-Up Pose, Aura & Voice (Every Stage):** Every playable fighter performs their real enemy-boss charge pose, glowing aura, sound effects, authentic boss battle cry (all 30 speaking fighters, even on stages where they are not an enemy boss), and hyper-armor before Unique Skills (Triangle) and full-gauge Basara Arts (Circle). Guarding (`R1`) stays instant, and pressing Triangle mid-charge never restarts or extends the charge.
- **Boss NPC Form-Change Parity:** Form-change and timed self-buff skills — including Date Masamune's **War Dance (Six Claws)**, Oda Nobunaga's **Chaos Form**, and hit-canceled buffs for Akechi Mitsuhide, Mori Ranmaru, and Mori Motonari — stay active through hits and knockbacks until their full duration ends, just like Boss NPCs (while leaving Sasuke and Kasuga's Utsusemi counters intact). Date Masamune can also **guard during Six Claws**, matching Boss NPC Masamune.
- **Stylized `R2` Camera Lock-On Mode:** Press **`R2`** in battle to toggle camera lock-on with a **top-right Sengoku target plate** (showing target tier, enemy warlord name, and live HP bar), a tier-colored torso blade reticle, and a bobbing overhead enemy pointer chevron. Automatically prioritizes nearby/on-screen **Enemy Bosses first**, then **Officers**, then **Normal Soldiers**. While locked on, tap **D-Pad Left / Right** to cycle nearby enemies without jerking Left Stick movement, or **hold the Right Stick briefly** to break out of lock-on smoothly.
- **Authentic Defeat Voice on Player Death:** Falling into your defeat animation plays your fighter's genuine boss defeat voice line (never misfiring on 0-HP survival safeguards).
- **Full Basara Gauge -> +1 Battle Drive:** Filling your Basara Gauge to 100% automatically awards `+1` Battle Drive stock (up to your active difficulty's cap) while keeping your Basara Gauge full, with per-frame reconciliation to prevent missed Drive stocks or softlocks.
- **Optional Instant Unlock Everything:** Toggle on in `F1 -> Boss Mode` to unlock all 30 fighters (Lv 100), skills, weapons, armors, costumes, items, Extreme difficulty, Grand Tournament, all stages, max money, and Gallery entries without overwriting what you currently have equipped.
- **Refreshed Sengoku `F1` Menu & In-Game Credit:** Dark-gold-crimson menu theme with a player-friendly **Boss Mode** tab, a clear **About & Credits** tab, and an in-game `"Boss Mod by Schryzon"` credit displayed below krixsan's line whenever Boss Mode is active.
- **Free Battle Prep Fix & Battle CPU Boost:** Fixes the black-screen freeze when opening Equipment Select in Free Battle, and replaces 9 hot per-frame engine routines with exact native C++ versions for smoother crowd-battle performance.

---

## Upstream Native PC Port Features (by krixsan)

- **Native PC Controls & Remapping:** Full keyboard, mouse look (`WASD + Mouse`), and gamepad support with XInput vibration and Hold-to-Mash accessibility.
  *(Kontrol PC native lengkap: keyboard, mouse look, dan gamepad XInput beserta getaran serta fitur Hold-to-Mash.)*
- **True Widescreen & HD Resolution:** Native 16:9 / 21:9 Hor+ camera with optional 4:3 centered HUD, plus internal resolution scaling up to 8x SSAA.
  *(Widescreen 16:9 / 21:9 Hor+ sejati dengan opsi HUD 4:3 di tengah, serta resolusi HD hingga 8x SSAA.)*
- **Modern GPU Post-Processing:** Optional depth-based SSAO, Dual-Kawase HDR Bloom, ACES/Filmic tone mapping, FXAA, CAS sharpening, anisotropic filtering, and smooth present filters (Lanczos / FSR1).
  *(Efek GPU modern opsional: SSAO, HDR Bloom, tone mapping ACES/Filmic, FXAA, penajaman CAS, filter anisotropik, dan upscaling halus.)*
- **Full English & Indonesian Localization:** Complete non-destructive translation covering menus, Basara Shop, weapons, armor, items, skills, Conquest mode, battle objectives, and Story/Free/Conquest dialogues rendered with a crisp proportional SDF font, plus live battle subtitles and optional clean-vector 2D UI texture packs (`Basara2_UI_Texture_Packs.zip`).
  *(Terjemahan penuh bahasa Inggris & Indonesia tanpa merusak file game asli: seluruh menu, Basara Shop, senjata/armor/item/skill, Conquest, serta dialog pertempuran dengan font SDF tajam, ditambah subtitle suara dan paket tekstur UI 2D opsional.)*
- **Locked 60 FPS Performance:** Smooth 60 FPS gameplay on modern Windows 10/11 and Linux x64 PCs using the OpenGL 4.3+ renderer (optional external Vulkan add-on planned for a future release — see [Vulkan Info](docs/VULKAN-OPTIONAL.md)).
  *(Performa stabil 60 FPS di Windows 10/11 dan Linux x64 dengan renderer OpenGL 4.3+ bawaan; add-on Vulkan opsional direncanakan untuk rilis mendatang.)*
- **RecompLauncher Easy Setup & Native Launchers:** Install directly through **RecompLauncher** (`recomplauncher.json` included) or use the standalone Windows/Linux GUI launcher and live `F1` menu to manage graphics, language, audio, controls, mods, and PS2 memory card saves.
  *(Dukungan penuh RecompLauncher Easy Setup serta launcher GUI Windows/Linux mandiri dan menu cepat in-game `F1` untuk mengatur grafis, bahasa, audio, kontrol, mod, dan save PS2.)*

![Gameplay Showcase](screenshots/03_stage1_bridge_4x_16x9.png)

---

## Documentation / Dokumentasi

| Guide / Panduan | Description / Deskripsi |
|---|---|
| [Installation Guide](docs/INSTALL.md) | Setup via RecompLauncher or portable ZIP with your legal game copy *(Panduan instalasi via RecompLauncher maupun ZIP portabel)* |
| [Controls & Remapping](docs/CONTROLS.md) | Default keyboard, mouse look, gamepad bindings, & accessibility *(Kontrol default, mouse, & remapping)* |
| [Settings Reference](docs/SETTINGS.md) | Boss Mode options (`boss_mod.ini`), graphics, localization, post-FX, & audio *(Referensi lengkap pengaturan termasuk Boss Mode)* |
| [Mod Installation Guide](docs/MODS.md) | How to install `Basara2_UI_Texture_Packs.zip` and custom mods *(Cara memasang paket tekstur UI & mod)* |
| [Optional: Vulkan Backend](docs/VULKAN-OPTIONAL.md) | Notes on the default OpenGL renderer and planned optional Vulkan add-on *(Info renderer OpenGL & rencana add-on Vulkan)* |
| [FAQ](docs/FAQ.md) | Common Boss Mode, legal, localization, compatibility, & gameplay questions *(Pertanyaan yang sering diajukan)* |
| [Known Issues](docs/KNOWN_ISSUES.md) | Known limitations & bug reporting template *(Limitasi yang diketahui & cara lapor bug)* |
| [Credits](docs/CREDITS.md) | Fork maintainer, original creator, open-source libraries, & acknowledgments *(Kredit & ucapan terima kasih)* |
| [Changelog](CHANGELOG.md) | Release history *(Catatan rilis)* |
| [Steam Deck & Linux Guide](docs/STEAM_DECK_GUIDE.md) | Linux x64 & Steam Deck setup *(Panduan Linux & Steam Deck)* |
| [Disclaimer](DISCLAIMER.md) & [License (GPL-3.0)](LICENSE.md) | Legal terms & GPL-3.0 source license *(Ketentuan legal & lisensi GPL-3.0)* |

---

## Quick Start / Mulai Cepat

1. **Via RecompLauncher (Upstream Port):** Open **RecompLauncher**, search for the project, provide your legal `SLPM-66848` PS2 `.iso` or extracted folder when prompted, and click **Play**.
2. **Manual Portable Setup:**
   - Download a release bundle (or build this Boss Mode fork from source below) and optionally **`Basara2_UI_Texture_Packs.zip`** from upstream [Releases](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC/releases) for localized 2D menu graphics.
   - Extract to a clean folder such as `C:\Games\Basara2PC\`.
   - Prepare your own legal extracted files of *Sengoku Basara 2: Heroes* (`SLPM-66848`) in a separate folder (e.g., `C:\Games\Basara2Game\`).
   - Double-click `Basara2_Launcher.exe`, choose your game folder (or extract ISO) and language (`English` / `Bahasa Indonesia` / `Original JP`), and click **PLAY**.
   - Once in-game, press **`F1`** and open the **Boss Mode** tab to pick your difficulty (**Easy**, **Normal**, **Hard**, **Extreme**, or **Maximum**) and customize Boss Form Parity or `R2` Lock-On.
3. Follow the full instructions in [docs/INSTALL.md](docs/INSTALL.md).

*(Siapkan salinan legal `SLPM-66848` milikmu di folder terpisah, jalankan `Basara2_Launcher.exe`, pilih folder game dan bahasa, lalu klik **PLAY**. Di dalam game, tekan **`F1`** dan buka tab **Boss Mode** untuk memilih tingkat kesulitan. Lihat panduan lengkap di [docs/INSTALL.md](docs/INSTALL.md).)*

---

## Linux x64 & Steam Deck Setup / Instalasi Linux x64 & Steam Deck

1. Build from source below (or download upstream's **`Basara2_Heroes_Linux_x64_Portable.tar.gz`** from [Releases](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC/releases)) and extract it (e.g. `~/Games/Basara2Linux/`).
2. Double-click **`Basara2_Heroes.desktop`** or **`Basara2_Launcher`** (or run `./Play_Basara2_Linux.sh`) to open the native Linux GUI launcher, select your legal `SLPM_668.48` or `.iso`, choose `Auto-Detect GPU`, and click **PLAY**.
3. **System libraries (Ubuntu / Debian / SteamOS):** OpenGL 4.3+, X11 (`libX11`, `libXrandr`, `libXi`, `libXinerama`, `libXcursor`), PulseAudio/PipeWire (`libpulse`, `libasound2`), and FFmpeg (`libavcodec`, `libavformat`, `libavutil`, `libswscale`, `libswresample`). See [docs/STEAM_DECK_GUIDE.md](docs/STEAM_DECK_GUIDE.md).

*(Bangun dari source di bawah atau unduh paket Linux, lalu buka **`Basara2_Launcher`** atau `./Play_Basara2_Linux.sh` untuk memilih `SLPM_668.48` / `.iso` Anda dan klik **PLAY**.)*

---

## Build from Source (GPL-3.0) / Kompilasi dari Source

> You must supply your own legal `SLPM_668.48` PS2 ELF to generate the game-specific C++ translation files with `ps2xRecomp` before building `ps2EntryRunner`.

- **Linux x64:**
  ```bash
  cmake -S PS2Recomp -B build-linux -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS="-msse4.1"
  cmake --build build-linux --target ps2xRecomp -j$(nproc)
  ./build-linux/ps2xRecomp/ps2xRecomp config/recomp.toml
  cmake --build build-linux --target ps2EntryRunner -j$(nproc)
  cmake -S launcher/linux -B build-launcher -DCMAKE_BUILD_TYPE=Release -DPS2_LINUX_BUILD=$PWD/build-linux -DRAYLIB_SRC_DIR=$PWD/build-linux/_deps/raylib-src
  cmake --build build-launcher -j$(nproc)
  ```
- **Windows x64 (VS 2022 Build Tools + CMake):**
  ```powershell
  cmake -S PS2Recomp -B build-win -G "Visual Studio 17 2022" -A x64
  cmake --build build-win --config RelWithDebInfo --target ps2xRecomp
  .\build-win\ps2xRecomp\RelWithDebInfo\ps2xRecomp.exe config\recomp.toml
  msbuild build-win\ps2xRuntime\ps2EntryRunner.vcxproj /m:1 /p:CL_MPCount=1 /p:Configuration=RelWithDebInfo /p:Platform=x64
  .\launcher\windows\build_native_launcher.ps1
  ```

---

## Support, Credits & Contact / Dukungan, Kredit & Kontak

> **100% Free & Strictly Non-Commercial:** This Boss Mode fork, all upstream releases, translations, and UI packs are completely free under GNU GPL-3.0 with zero paywalls. Voluntary personal tips support open-source development and never sell or grant copyrighted Capcom game files or locked features.

### Boss Mode Fork Maintainer (Schryzon)
- **Repository:** [Schryzon/Basara-2-Heroes-Boss-Mod](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod) — Unofficial GPL-3.0 Community Fork
- **Support Schryzon (Optional Personal Tip Jar):**
  - **GitHub Sponsors:** [https://github.com/sponsors/Schryzon](https://github.com/sponsors/Schryzon)
  - **Ko-fi:** [https://ko-fi.com/schryzon](https://ko-fi.com/schryzon)
- **Fork Bug Reports (Boss Mode & Fork UI):** [Schryzon Fork Issues](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod/issues) *(Please do not report Boss Mode fork issues to upstream `krixsan`.)*

### Original PC Port Creator & Localization Lead (krixsan)
- **Upstream Repository:** [krixsan/Sengoku-Basara-2-Heroes-Port-PC](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC) (`Translated by krixsan`) — 100% Free Fan Project (*Gratis / Dilarang Dijual / Not for Sale*)
- **Support Original Creator krixsan (Optional Personal Tip Jar):** [https://trakteer.id/krixsan](https://trakteer.id/krixsan)
- **Upstream Discord Server (Community, Help & Mods):** [https://discord.gg/xfsFZ8ncz](https://discord.gg/xfsFZ8ncz)
- **Upstream Bug Reports (Original Port):** [krixsan Upstream Issues](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC/issues)
- **Upstream Legal / Takedown Inquiries:** `krixsan4@gmail.com`
