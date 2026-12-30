# Sengoku Basara 2: Heroes — Native PC Port (Boss Mode Fork)

> **Community Fork Notice / Pemberitahuan Fork Komunitas (GPL-3.0)**
>
> **EN:** This is an unofficial community fork maintained by **[Schryzon](https://github.com/Schryzon)** based on the original native PC port and localization created by **[krixsan](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC)** (built on `PS2Recomp`). All upstream port engineering, launcher tools, and English/Indonesian translations remain credited to **krixsan** and upstream contributors. This fork adds **Boss Mode** (with 4 challenge difficulties), a refreshed **Sengoku-themed `F1` menu**, and a fix for the **Free Battle preparation black screen**, remaining 100% free and licensed under **GNU GPL-3.0**.
>
> **ID:** Repositori ini adalah fork komunitas tidak resmi yang dikelola oleh **[Schryzon](https://github.com/Schryzon)** berdasarkan port PC native dan lokalisasi asli karya **[krixsan](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC)** (berbasis `PS2Recomp`). Seluruh rekayasa port asli, launcher, dan terjemahan EN/ID tetap merupakan karya **krixsan** dan kontributor upstream. Fork ini menambahkan **Boss Mode** (dengan 4 tingkat kesulitan), desain ulang **menu `F1` bertema Sengoku**, serta perbaikan layar hitam **persiapan Free Battle**, tetap 100% gratis di bawah lisensi **GNU GPL-3.0**.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

![Title Screen](screenshots/01_title_screen.png)

> **Legal Notice / Pemberitahuan Legal**
>
> **EN:** This project is an unofficial, fan-made native PC port wrapper. **No copyrighted game files are included.** You MUST own a legal copy of *Sengoku Basara 2: Heroes* (PS2, Japan, `SLPM-66848`) and provide your own game files. See [DISCLAIMER.md](DISCLAIMER.md).
>
> **ID:** Proyek ini adalah wrapper port PC native tidak resmi buatan penggemar. **Tidak ada file game berhak cipta yang disertakan.** Kamu WAJIB memiliki salinan legal *Sengoku Basara 2: Heroes* (PS2, region Jepang, `SLPM-66848`) dan menyiapkan file game sendiri. Lihat [DISCLAIMER.md](DISCLAIMER.md).

---

## Boss Mode Fork Features (by Schryzon)

Play *Sengoku Basara 2: Heroes* as if your character were an enemy warlord boss — complete with authentic boss charge-ups, glowing auras, battle cries, hyper-armor, and four challenge difficulties designed for both casual play and new speedrun categories. Press **`F1`** anytime in-game and open the **Boss Mode** tab to switch difficulties or adjust options live.

### Four Boss Mode Difficulties

| Difficulty | Max Battle Drive Stocks | How You Gain Battle Drive | Basara Art vs. Battle Drive | Low-HP Basara Auto-Refill |
|---|---|---|---|---|
| **Easy** | 3 | Kills or full Basara Gauge | Independent (using one does not drain the other) | Standard game behavior |
| **Normal** *(Default)* | 1 | Kills or full Basara Gauge | Independent (using one does not drain the other) | Standard game behavior |
| **Hard** | 1 | Full Basara Gauge only *(kills do not grant Drive)* | Shared *(using either drains the other)* | Starts at 45% HP or lower; speeds up at Red HP |
| **Extreme (True Boss)** | 1 | Full Basara Gauge only *(kills do not grant Drive)* | **Basara Art is locked** *(Circle triggers a Boss Charge-Up battle cry without firing Basara Art)*; Battle Drive drains Basara Gauge | Starts at 45% HP or lower; speeds up at Red HP |

### Highlights

- **Authentic Boss Charge-Up & Voices:** Every playable fighter performs their real boss charge pose, glowing aura, sound effects, battle cry, and hyper-armor before Unique Skills (Triangle) and full-gauge Basara Arts (Circle). Guarding (`R1`) stays instant, and pressing Triangle mid-charge will never restart or extend the charge.
- **Full Basara Gauge -> +1 Battle Drive:** Filling your Basara Gauge to 100% automatically awards `+1` Battle Drive stock (up to your active difficulty's cap) while keeping your Basara Gauge full.
- **Optional Instant Unlock Everything:** Toggle on in `F1 -> Boss Mode` to unlock all 30 fighters (Lv 100), skills, weapons, armors, costumes, items, Extreme difficulty, Grand Tournament, all stages, max money, and Gallery entries without overwriting what you currently have equipped.
- **Clean Sengoku `F1` Menu & In-Game Credit:** Refreshed dark-gold-crimson menu theme with an easy-to-read **Boss Mode** tab, a clear **About & Credits** tab, and an in-game `"Boss Mod by Schryzon"` credit displayed below krixsan's line whenever Boss Mode is active.
- **Free Battle Preparation Fix:** Resolves a black-screen freeze when entering the Equipment Select screen in Free Battle.

---

## ✨ Features / Fitur Utama

- 🎮 **Native PC Controls & Remapping:** Full keyboard, mouse look (`WASD + Mouse`), and gamepad support with XInput vibration and Hold-to-Mash accessibility.
  *(Kontrol PC native lengkap: keyboard, mouse look, dan gamepad XInput beserta getaran serta fitur Hold-to-Mash.)*
- 🖥️ **True Widescreen & HD Resolution:** Native 16:9 / 21:9 Hor+ camera with optional 4:3 centered HUD, plus internal resolution scaling up to 8x SSAA.
  *(Widescreen 16:9 / 21:9 Hor+ sejati dengan opsi HUD 4:3 di tengah, serta resolusi HD hingga 8x SSAA.)*
- 🎨 **Modern GPU Post-Processing:** Optional depth-based SSAO, Dual-Kawase HDR Bloom, ACES/Filmic tone mapping, FXAA, CAS sharpening, anisotropic filtering, and smooth present filters (Lanczos / FSR1).
  *(Efek GPU modern opsional: SSAO, HDR Bloom, tone mapping ACES/Filmic, FXAA, penajaman CAS, filter anisotropik, dan upscaling halus.)*
- 🌐 **Full English & Indonesian Localization:** Complete non-destructive translation covering menus, Basara Shop, weapons, armor, items, skills, Conquest mode, battle objectives, and Story/Free/Conquest dialogues rendered with a crisp proportional SDF font, plus live battle subtitles and optional clean-vector 2D UI texture packs (`Basara2_UI_Texture_Packs.zip`).
  *(Terjemahan penuh bahasa Inggris & Indonesia tanpa merusak file game asli: seluruh menu, Basara Shop, senjata/armor/item/skill, Conquest, serta dialog pertempuran dengan font SDF tajam, ditambah subtitle suara dan paket tekstur UI 2D opsional.)*
- ⚡ **Locked 60 FPS Performance:** Smooth 60 FPS gameplay on modern Windows 10/11 PCs using the OpenGL 4.3+ renderer (optional external Vulkan add-on planned for a future release — see [Vulkan Info](docs/VULKAN-OPTIONAL.md)).
  *(Performa stabil 60 FPS di Windows 10/11 dengan renderer OpenGL 4.3+ bawaan; add-on Vulkan opsional direncanakan untuk rilis mendatang.)*
- 🪟 **RecompLauncher Easy Setup & Native `Basara2_Launcher.exe`:** Install directly through **RecompLauncher** (`recomplauncher.json` included) or use the standalone Windows launcher and live `F1` menu to manage graphics, language, audio, controls, mods, and PS2 memory card saves.
  *(Dukungan penuh RecompLauncher Easy Setup serta launcher Windows mandiri dan menu cepat in-game `F1` untuk mengatur grafis, bahasa, audio, kontrol, mod, dan save PS2.)*

![Gameplay Showcase](screenshots/03_stage1_bridge_4x_16x9.png)

---

## 📚 Documentation / Dokumentasi

| Guide / Panduan | Description / Deskripsi |
|---|---|
| 📥 [Installation Guide](docs/INSTALL.md) | Setup via RecompLauncher or portable ZIP with your legal game copy *(Panduan instalasi via RecompLauncher maupun ZIP portabel)* |
| 🎮 [Controls & Remapping](docs/CONTROLS.md) | Default keyboard, mouse look, gamepad bindings, & accessibility *(Kontrol default, mouse, & remapping)* |
| ⚙️ [Settings Reference](docs/SETTINGS.md) | User-facing graphics, localization, post-FX, audio, & advanced options *(Referensi lengkap pengaturan)* |
| 🧩 [Mod Installation Guide](docs/MODS.md) | How to install `Basara2_UI_Texture_Packs.zip` and custom mods *(Cara memasang paket tekstur UI & mod)* |
| 🌋 [Optional: Vulkan Backend](docs/VULKAN-OPTIONAL.md) | Notes on the default OpenGL renderer and planned optional Vulkan add-on *(Info renderer OpenGL & rencana add-on Vulkan)* |
| ❓ [FAQ](docs/FAQ.md) | Common legal, localization, compatibility, & gameplay questions *(Pertanyaan yang sering diajukan)* |
| ⚠️ [Known Issues](docs/KNOWN_ISSUES.md) | Current v1.1 limitations & bug reporting template *(Limitasi versi 1.1 & cara lapor bug)* |
| 🏆 [Credits](docs/CREDITS.md) | Project lead, open-source libraries, & community acknowledgments *(Kredit & ucapan terima kasih)* |
| 📜 [Changelog](CHANGELOG.md) | Release history *(Catatan rilis)* |
| 🐧 [Steam Deck & Linux Guide](docs/STEAM_DECK_GUIDE.md) | Linux x64 & Steam Deck setup *(Panduan Linux & Steam Deck)* |
| ⚖️ [Disclaimer](DISCLAIMER.md) & [License (GPL-3.0)](LICENSE.md) | Legal terms & GPL-3.0 source license *(Ketentuan legal & lisensi GPL-3.0)* |

---

## 🚀 Quick Start / Mulai Cepat

1. **Via RecompLauncher (Recommended):** Open **RecompLauncher**, search for this project, provide your legal `SLPM-66848` PS2 `.iso` or extracted folder when prompted, and click **Play**.
2. **Manual Portable Setup:**
   - Download **`Basara2_Heroes_NativePC_Portable.zip`** (and optionally **`Basara2_UI_Texture_Packs.zip`** for localized 2D menu graphics) from the [Releases](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC/releases) tab.
   - Extract to a clean folder such as `C:\Games\Basara2PC\`.
   - Prepare your own legal extracted files of *Sengoku Basara 2: Heroes* (`SLPM-66848`) in a separate folder (e.g., `C:\Games\Basara2Game\`).
   - Double-click `Basara2_Launcher.exe`, choose your game folder (or extract ISO) and language (`English` / `Bahasa Indonesia` / `Original JP`), and click **PLAY**.
3. Follow the full instructions in [docs/INSTALL.md](docs/INSTALL.md).

*(Pilih cara tercepat lewat **RecompLauncher** atau unduh **`Basara2_Heroes_NativePC_Portable.zip`** (serta opsional **`Basara2_UI_Texture_Packs.zip`**) dari tab Releases, ekstrak ke `C:\Games\Basara2PC\`, siapkan salinan legal `SLPM-66848` milikmu di folder terpisah, lalu buka `Basara2_Launcher.exe` dan klik **PLAY**. Lihat panduan lengkap di [docs/INSTALL.md](docs/INSTALL.md).)*

---

## 🐧 Linux x64 & Steam Deck Setup / Instalasi Linux x64 & Steam Deck

1. Download **`Basara2_Heroes_Linux_x64_Portable.tar.gz`** from [Releases](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC/releases) and extract it (e.g. `~/Games/Basara2Linux/`).
2. Double-click **`Basara2_Heroes.desktop`** or **`Basara2_Launcher`** (or run `./Play_Basara2_Linux.sh`) to open the native Linux GUI launcher, select your legal `SLPM_668.48` or `.iso`, choose `Auto-Detect GPU`, and click **PLAY**.
3. **System libraries (Ubuntu / Debian / SteamOS):** OpenGL 4.3+, X11 (`libX11`, `libXrandr`, `libXi`, `libXinerama`, `libXcursor`), PulseAudio/PipeWire (`libpulse`, `libasound2`), and FFmpeg (`libavcodec`, `libavformat`, `libavutil`, `libswscale`, `libswresample`). See [docs/STEAM_DECK_GUIDE.md](docs/STEAM_DECK_GUIDE.md).

*(Unduh **`Basara2_Heroes_Linux_x64_Portable.tar.gz`**, ekstrak, lalu buka **`Basara2_Launcher`** atau `./Play_Basara2_Linux.sh` untuk memilih `SLPM_668.48` / `.iso` Anda dan klik **PLAY**.)*

---

## 🛠️ Build from Source (GPL-3.0) / Kompilasi dari Source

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

## Community, Credits & Contact / Komunitas & Kontak

- **Original Port Creator & Localization Lead:** [krixsan](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC) (`Translated by krixsan`) — 100% Free Fan Project (*Gratis / Dilarang Dijual / Not for Sale*)
- **Boss Mode Fork Maintainer & UI Redesign:** [Schryzon](https://github.com/Schryzon/Sengoku-Basara-2-Heroes-Port-PC) — Unofficial GPL-3.0 Community Fork
- **Upstream Discord Server (krixsan's Community, Help & Mods):** [https://discord.gg/xfsFZ8ncz](https://discord.gg/xfsFZ8ncz)
- **Support Original Creator krixsan (Optional Personal Tip Jar):** [https://trakteer.id/krixsan](https://trakteer.id/krixsan)
  *(All releases, translations, and UI packs are 100% free with zero paywalls. Voluntary personal tips support `krixsan` as an independent creator and never grant or sell game content.)*
- **Fork Bug Reports (Boss Mode & Fork UI):** [Schryzon Fork Issues](https://github.com/Schryzon/Sengoku-Basara-2-Heroes-Port-PC/issues) *(Please do not report Boss Mode fork issues to upstream `krixsan`.)*
- **Upstream Bug Reports (Original Port):** [krixsan Upstream Issues](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC/issues)
- **Upstream Legal / Takedown Inquiries:** `krixsan4@gmail.com`
