# Installation Guide / Panduan Instalasi (No Build Tools Needed)

Welcome! You do **not** need Visual Studio, CMake, or any programming tools to play the **Boss Mode Fork** of *Sengoku Basara 2: Heroes* on Windows. Pick either **Option A** (recommended if you want the graphical launcher and English/Indonesian translations) or **Option B** (quick single download).

*(Selamat datang! Kamu **tidak** perlu menginstall Visual Studio, CMake, atau alat coding apa pun untuk bermain **Boss Mode Fork** di Windows. Pilih **Opsi A** untuk pengalaman penuh dengan launcher GUI & terjemahan EN/ID, atau **Opsi B** untuk satu unduhan praktis.)*

---

## System Requirements / Kebutuhan Sistem

| Component / Komponen | Minimum | Recommended / Rekomendasi |
|---|---|---|
| **OS** | Windows 10 (64-bit) | Windows 10 / Windows 11 (64-bit) |
| **CPU** | Quad-core x64 processor | Intel Core i5-8400 / AMD Ryzen 5 2600 or newer |
| **RAM** | 8 GB | 16 GB (recommended for 4x–8x HD & texture packs) |
| **GPU** | OpenGL 4.3+ compatible | NVIDIA GTX 1050 / AMD RX 560 or newer |
| **Storage / Penyimpanan** | 5 GB free space | 5 GB free space on an **SSD** *(disarankan SSD agar suara lancar)* |
| **Controls / Kontrol** | Keyboard + Mouse | Keyboard + Mouse or Xbox / PlayStation / USB Gamepad |

---

## Step 1 — Prepare Your Own Legal PS2 Game Files / Siapkan File Game PS2 Legal

> **Important / Penting**
>
> You **must** own a legal PlayStation 2 copy of *Sengoku Basara 2: Heroes* (Japan region, **`SLPM-66848`**). **No copyrighted game files are included in any download here.**
>
> *(Kamu **wajib** memiliki salinan legal PS2 *Sengoku Basara 2: Heroes* region Jepang **`SLPM-66848`**. Tidak ada file game berhak cipta yang disertakan di repositori maupun rilis ini.)*

Extract your own legal disc or personal `.iso` backup (for example with 7-Zip, ImgBurn, or `Basara2_Launcher.exe`'s built-in ISO extractor). Your extracted game folder must contain:

- `SLPM_668.48` *(main PS2 game file, ~4 MB)*
- `SYSTEM.CNF`
- `LINKDATA\` folder containing `LINKDT01.AFS`, `LINKDT02.AFS`, `LINKDATA.AFS`, and `MODULES\`

> Note: The original *Sengoku Basara 2* (`SLPM-66447`) is a different game and will not work.

---

## Step 2 — Download & Extract (Choose Option A or Option B)

Always extract into a simple folder such as `C:\Games\Basara2PC\` — **avoid** `C:\Program Files\` because Windows blocks portable save files and config writes there.

### Option A: Best Experience — GUI Launcher + EN/ID Translations + Boss Mode (Recommended)

1. Go to upstream **[krixsan Releases](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC/releases)** and download **`Basara2_Heroes_NativePC_Portable.zip`** (plus optionally **`Basara2_UI_Texture_Packs.zip`** for translated 2D menu graphics).
2. Extract **`Basara2_Heroes_NativePC_Portable.zip`** into `C:\Games\Basara2PC\`.
3. Go to **[Schryzon Boss Mode Releases](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod/releases)** and download **`Basara2_BossMod_Windows_x64.zip`**.
4. Extract **`Basara2_BossMod_Windows_x64.zip`** directly into that **same** `C:\Games\Basara2PC\` folder. When Windows asks whether to replace files (`bin\ps2EntryRunner.exe`), click **Replace / Yes to All**.
5. Double-click **`Basara2_Launcher.exe`**, select your legal `SLPM_668.48` folder (or `.iso`), pick your language (`English` / `Bahasa Indonesia` / `Original JP`), and click **PLAY**.

### Option B: Quick Standalone Setup — Single Download

1. Go to **[Schryzon Boss Mode Releases](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod/releases)** and download **`Basara2_BossMod_Windows_x64.zip`**.
2. Extract it into a clean folder such as `C:\Games\Basara2_BossMod\`.
3. Copy your extracted legal PS2 files (`SLPM_668.48`, `SYSTEM.CNF`, and `LINKDATA\`) into the `game\` folder inside `C:\Games\Basara2_BossMod\`.
4. Double-click **`Play_Basara2_BossMod.bat`** to start playing (or drag-and-drop `SLPM_668.48` directly onto `Play_Basara2_BossMod.bat`).

*(Opsi A memberi launcher GUI `Basara2_Launcher.exe` + terjemahan EN/ID penuh: cukup ekstrak rilis `krixsan` lalu timpa dengan **`Basara2_BossMod_Windows_x64.zip`**. Opsi B cukup unduh **`Basara2_BossMod_Windows_x64.zip`**, masukkan file PS2 legalmu ke folder `game\`, lalu jalankan **`Play_Basara2_BossMod.bat`**.)*

---

## Step 3 — Configure Boss Mode In-Game / Atur Boss Mode di Dalam Game

Once the game launches, press **`F1`** on your keyboard (or **`Select + Start`** together on a gamepad) anytime to open the live menu without restarting:

- Open the **Boss Mode** tab to choose between **Easy**, **Normal**, **Hard**, **Extreme**, and **Maximum (True Boss)**.
- Toggle **Boss Charge-Up**, **Hyper-Armor**, **Form-Change Parity**, **`R2` Camera Lock-On**, **Unlock Everything**, and charge voice style.
- All changes save automatically to `boss_mod.ini`.

### Useful Hotkeys / Tombol Cepat

| Key / Tombol | Action / Fungsi |
|---|---|
| **`F1`** *(or `Select + Start`)* | Open live in-game **Settings & Boss Mode** panel |
| **`F2`** | Cycle Aspect Ratio (`4:3` / `16:9` / `Fill` / `21:9`) |
| **`F11`** or **`Alt + Enter`** | Toggle Fullscreen / Windowed |
| **`Esc`** | Pause / Cancel |
| **`F9`** | Save a diagnostic bundle in the logs folder for bug reports |

---

## Saves & Texture Mods / Save Data & Mod Tekstur

- **Automatic Saves:** Your progress saves automatically inside the `mc0/` folder in your game directory.
- **Import Old PS2 Saves:** If using `Basara2_Launcher.exe` (Option A), open the **Save Data** tab -> **Import `.ps2`** to bring over existing `SLPM-66848` saves.
- **Install UI Texture Packs / Mods:** Extract mod packs into `mods/` and enable them in `Basara2_Launcher.exe` or press **Reload Mods** in `F1`. See [Mod Installation Guide](MODS.md).

---

## Troubleshooting / Pemecahan Masalah

| Problem / Masalah | Fix / Solusi |
|---|---|
| **Missing `SLPM_668.48` message when running `.bat`** | Copy your legal extracted PS2 files (`SLPM_668.48`, `SYSTEM.CNF`, and `LINKDATA\`) into the `game\` folder, or drag `SLPM_668.48` onto `Play_Basara2_BossMod.bat`. |
| **Game won't start / Black screen on launch** | Update your graphics driver (OpenGL 4.3+ required) and make sure the game folder is outside `Program Files`. |
| **Controller not detected** | Plug in your gamepad before launching, or check the **Controls** tab in `Basara2_Launcher.exe` / `F1`. |
| **Low FPS in big crowds** | Press `F1` -> set **Upscale** to `2x`, **Draw Distance** to `Normal`, and turn off **SSAO** / **HDR Bloom**. |
| **Audio crackle or stutter** | Move your extracted PS2 game files onto an **SSD** instead of a slow HDD. |
| **Save won't load or settings reset** | Move the folder out of `Program Files` (e.g. `C:\Games\Basara2PC\`) so Windows allows writing `mc0/`, `basara2.ini`, and `boss_mod.ini`. |

---

## Next Steps / Langkah Selanjutnya

- [Controls & `R2` Lock-On Guide](CONTROLS.md)
- [Settings Reference](SETTINGS.md)
- [Frequently Asked Questions](FAQ.md)
- [Known Issues & Bug Reports](KNOWN_ISSUES.md)
