# openmw-hdr

Native HDR (scRGB / HDR10) for OpenMW (0.49 - 0.52+) on **Windows x64** (ReShade 6+ add-on) and **Linux / Steam Deck OLED** (`LD_PRELOAD` Vulkan HDR10/scRGB bridge, no ReShade needed).

**[Live Interactive HDR10 vs. Stock SDR Comparison](https://openmw-true-hdr.viktor-f14.workers.dev)** *(open in Chrome, Edge, or Safari on an HDR display)*

Upgrades OpenMW's internal 8-bit scene and post-processing framebuffers to 16-bit float (`GL_RGBA16F`), splits MyGUI into a separate sRGB overlay at configurable paper-white luminance, and presents native HDR10 or scRGB to your display.

## Installation

### Windows (ReShade 6+ Add-on)
Requirements: Windows 10/11 (x64), HDR monitor with Windows HDR enabled (`Win + Alt + B`), OpenMW 0.49 - 0.52+ (x64), and **ReShade 6.0+ with full Add-on Support** (OpenGL).

1. Install **ReShade 6.0+ (with full Add-on Support)** targeting `openmw.exe` using the **OpenGL** API.
2. Copy `openmw_true_hdr.addon64` and `openmw_hdr.ini` into your OpenMW directory (next to `openmw.exe`).
3. Copy `shaders/true_hdr.omwfx` into `<Documents>\My Games\OpenMW\data\shaders\true_hdr.omwfx`.
4. In `<Documents>\My Games\OpenMW\settings.cfg`, enable post-processing and unclamped lighting:
   ```ini
   [Shaders]
   clamp lighting = false

   [Post Processing]
   enabled = true
   chain = true_hdr
   ```
5. Launch OpenMW, press `F2`, ensure `true_hdr` is **last** in your active shader chain, and set **Peak Brightness (Nits)** to your display's peak luminance.

ReShade `.fx` shaders run directly on the 16-bit float scRGB HDR buffer, and Lilium's HDR Analysis / HDR shaders work out of the box.

### Linux / Steam Deck OLED (`LD_PRELOAD`, no ReShade needed)
Requirements: x86_64 Linux (glibc 2.38+, e.g. SteamOS 3.5+, Arch / CachyOS, Ubuntu 24.04+, Fedora 39+), HDR display with Wayland HDR (KDE Plasma 6+, Hyprland, GNOME 48+) or Gamescope, OpenMW 0.49 - 0.52+ (native or Flatpak).

1. Download and extract `openmw-hdr-linux-*.tar.gz` from [Releases](https://github.com/viktor2097/openmw-hdr/releases).
2. Run `./install.sh` inside the extracted folder (installs `libopenmw_true_hdr.so` + `true_hdr.omwfx`, updates `settings.cfg` for both native and Flatpak OpenMW, and adds an **OpenMW (True HDR)** app menu launcher).
3. Enable HDR in your desktop display settings (or right-click **OpenMW (True HDR)** -> **Add to Steam** on Steam Deck OLED for Game Mode) and launch.
4. Press `F2` in-game and set **Peak Brightness (Nits)** for your display (Steam Deck OLED: `1000`).

See [linux/LINUX_README.txt](linux/LINUX_README.txt) for manual launch commands and troubleshooting.

## Controls

- `F2` -> `true_hdr`:
  - **Display Calibration:** Peak Brightness (Nits), Scene Paper White, UI / HUD Brightness
  - **Tone Mapping:** `Roll-off`, `GT HDR`, `Reinhard`, `AgX`, `Raw`, Exposure, Roll-off Start, HDR Core Highlight Boost
  - **Color & Grading:** Contrast, Black Floor Offset, Saturation, Wide-Gamut Expansion
  - **HDR Glow & Sharpening:** Optional **HDR Emissive Light Boost** (live 1.5x boost for full-emissive light fixtures like street lampposts), **HDR Light Glow (Bloom)** (progressive linear-HDR pyramid bloom), and PQ-space **HDR Adaptive Sharpening (RCAS)**
  - **Diagnostics:** HDR MaxCLL Heatmap
- `Home`: Open/close the ReShade overlay.
- `Ctrl + Alt + H`: Toggle HDR presentation on/off live.
- `Ctrl + Alt + R`: Reload `openmw_hdr.ini` live.

When Windows HDR is turned off (`Win + Alt + B`), the add-on automatically drops into native SDR passthrough.

## Cross-Vendor Architecture

The D3D11 presenter matches OpenGL's active GPU via `GL_DEVICE_LUID_EXT` (falling back to PCI vendor ID) and selects the fastest available transfer backend:

1. `WGL_NV_DX_interop2` (zero-copy, offscreen D3D11 texture)
2. `GL_EXT_memory_object_win32` (zero-copy KMT shared handle)
3. Double-buffered async PBO (universal fallback)

Diagnostics are written to `openmw_hdr.log` next to `openmw.exe`.

## Building from Source

### Windows (ReShade Add-on)
Requires Visual Studio 2022+ x64 C++ Build Tools.

```powershell
.\build.ps1
```

Outputs are staged in `dist/`.

### Linux / Steam Deck OLED (`LD_PRELOAD`)
No ReShade required. Bridges OpenMW's OpenGL 16-bit float output directly to a native Vulkan HDR10 / scRGB swapchain via SDL2 interception (supports native Wayland HDR compositors like KDE Plasma 6 and Gamescope / SteamOS). Run `./install.sh` from the extracted Linux release archive for one-click setup, or see [linux/LINUX_README.txt](linux/LINUX_README.txt) for manual launch instructions.

Requires `g++`, `glslang-tools`, `libvulkan-dev`, `libgl-dev`:

```bash
bash linux/build.sh
```

Outputs are staged in `dist/linux/` (including `install.sh`).

## License & Third-Party Notices

- **openmw-true-hdr:** MIT — see [LICENSE](LICENSE).
- **PQ-space RCAS pass** in `shaders/true_hdr.omwfx`: derived from AMD FidelityFX FSR 1.0 RCAS (MIT License, Copyright (c) 2024 Advanced Micro Devices, Inc.).
- **ReShade Add-on API headers** in `third_party/reshade/`: BSD-3-Clause (Copyright (c) 2014 Patrick Mours).
