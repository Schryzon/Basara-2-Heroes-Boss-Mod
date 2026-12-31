# Known Issues / Masalah yang Diketahui

## Current Limitations / Limitasi Saat Ini

| Issue / Masalah | Workaround / Solusi Sementara | Status |
|---|---|---|
| **Slow Storage Audio Hiccup:** Story mode voice lines may occasionally crackle or hiccup if the extracted game files sit on a slow 5400 RPM mechanical HDD. *(Dialog di Story mode bisa tersendat sesaat bila file game ditaruh di HDD lambat.)* | Place your extracted game folder on an **SSD** for instant streaming. | **Investigating** |
| **Borderless Fullscreen Only:** Exclusive hardware fullscreen mode is not available; fullscreen uses borderless window mode. *(Mode layar penuh masih borderless, belum exclusive fullscreen.)* | Press `F11` or `Alt + Enter` for seamless borderless fullscreen. | **Planned** |
| **Vulkan Backend Not Bundled:** Releases bundle the OpenGL renderer only; an optional Vulkan add-on is planned separately for a future release. *(Backend Vulkan tidak disertakan di rilis ini; add-on opsional terpisah direncanakan di rilis mendatang.)* | Use the default **OpenGL** backend (see [VULKAN-OPTIONAL.md](VULKAN-OPTIONAL.md)). | **Planned** |
| **Mod Texture Reload Timing:** Newly toggled texture packs may need a scene transition or clicking **Reload Mods** in `F1` to refresh all cached textures. *(Paket tekstur baru terkadang baru terlihat penuh setelah pindah layar atau menekan Reload Mods di `F1`.)* | Press `F1` -> **Reload Mods** or restart the stage. | **Workaround Available** |
| **Non-XInput Gamepad Mapping Differences:** Some older DirectInput / HID controllers may use custom button orderings until mapped. *(Beberapa controller non-XInput mungkin butuh penyesuaian tombol awal.)* | Rebind any swapped buttons in the Launcher's **Controls** tab. | **Workaround Available** |

> **Fixed in Boss Mode Fork:** The Free Battle Equipment Select black-screen freeze, missing boss charge-up voices on non-boss stages, and Boss/Officer Lock-On targeting have all been resolved in `v1.4.0-boss-mod.3`.

---

## Reporting a Bug / Cara Melaporkan Bug

Before opening an issue, please ensure you are running a **legitimate copy** of *Sengoku Basara 2: Heroes* (`SLPM-66848`). **Issues involving pirated copies will be closed.**

*(Sebelum membuat laporan bug, pastikan kamu menggunakan salinan game legal `SLPM-66848`. Laporan dari salinan bajakan tidak akan diproses.)*

- **Boss Mode Fork Issues (Boss Mode gameplay, voices, difficulties, fork UI):** Open an issue at [Schryzon/Basara-2-Heroes-Boss-Mod Issues](https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod/issues). *(Please do not report Boss Mode fork bugs to upstream `krixsan`.)*
- **Upstream Original Port Issues (base port, translations, upstream launchers):** Open an issue at [krixsan Upstream Issues](https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC/issues).

Please include the following template when posting an issue:

```markdown
**System Information:**
- GPU Model & Driver Version: (e.g., NVIDIA RTX 3060 / 566.xx)
- OS Version: (e.g., Windows 11 23H2 x64 / SteamOS)
- Storage Type for Game Files: (SSD / HDD)
- GPU Backend & Upscale: (e.g., OpenGL 2x, 16:9)
- Boss Mode Difficulty & Settings: (e.g., Extreme, Charge On)

**Steps to Reproduce:**
1. ...
2. ...

**Expected Behavior:**
...

**Actual Behavior:**
...
```

> **Tip / Tips:** If the issue happens in-game, you can press **`F9`** to save a diagnostic bundle inside the logs folder and describe what happened (please check that no personal info is attached before sharing screenshots).
