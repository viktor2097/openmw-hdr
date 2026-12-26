# openmw-hdr

Native HDR (HDR10 / scRGB) for OpenMW (0.49 - 0.52+) on **Windows x64** (standalone zero-ReShade `opengl32.dll` bridge, or optional legacy ReShade 6+ add-on) and **Linux / Steam Deck OLED** (`LD_PRELOAD` Vulkan HDR10/scRGB bridge, no ReShade needed).

**[Live Interactive HDR10 vs. Stock SDR Comparison](https://openmw-true-hdr.viktor-f14.workers.dev)** *(open in Chrome, Edge, or Safari on an HDR display)*

Upgrades OpenMW's internal 8-bit scene and post-processing framebuffers to 16-bit float (`GL_RGBA16F`), splits MyGUI into a separate sRGB overlay at configurable paper-white luminance, and presents native HDR10 or scRGB to your display.

## Installation

### Windows Standalone — Recommended (No ReShade)
Requirements: Windows 10/11 (x64), HDR monitor with Windows HDR enabled (`Win + Alt + B`), OpenMW 0.49 - 0.52+ (x64).

1. If upgrading from the older ReShade build, remove ReShade's `opengl32.dll`, `openmw_true_hdr.addon64`, and `openmw_hdr.ini` from your OpenMW folder.
2. Copy `opengl32.dll` into your OpenMW directory (next to `openmw.exe`).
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

- **Using with [openmw-dlss-fsr](https://github.com/viktor2097/openmw-dlss-fsr):** Both mods use the exact same unified `opengl32.dll` (zero conflict, overwrite in either order). Put `omw_dlss_fsr` first and `true_hdr` last in `F2`.
- **Optional ReShade shaders (e.g. Lilium HDR Analysis):** Install ReShade in **DirectX 10/11/12 (`dxgi.dll`)** mode instead of OpenGL — it hooks the D3D12 HDR10 swapchain directly with zero OpenGL CPU overhead.

### Windows Legacy (ReShade 6+ Add-on)
Only needed if you specifically want OpenGL ReShade depth-buffer shaders. Requirements: **ReShade 6.0+ with full Add-on Support** (OpenGL).

1. Install **ReShade 6.0+ (with full Add-on Support)** targeting `openmw.exe` using the **OpenGL** API.
2. Copy `openmw_true_hdr.addon64` and `openmw_hdr.ini` into your OpenMW directory (next to `openmw.exe`).
3. Follow steps 3–5 above.

### Linux / Steam Deck OLED (`LD_PRELOAD`, no ReShade needed)
Requirements: x86_64 Linux (glibc 2.38+, e.g. SteamOS 3.5+, Arch / CachyOS, Ubuntu 24.04+, Fedora 39+), HDR display with Wayland HDR (KDE Plasma 6+, Hyprland, GNOME 48+) or Gamescope, OpenMW 0.49 - 0.52+ (native or Flatpak).

1. Download and extract `openmw-hdr-linux-*.tar.gz` from [Releases](https://github.com/viktor2097/openmw-hdr/releases).
2. Run `./install.sh` inside the extracted folder (installs `libopenmw_true_hdr.so` + `true_hdr.omwfx`, updates `settings.cfg` for both native and Flatpak OpenMW, and adds an **OpenMW (True HDR)** app menu launcher).
3. Enable HDR in your desktop display settings (or right-click **OpenMW (True HDR)** -> **Add to Steam** on Steam Deck OLED for Game Mode) and launch.
4. Press `F2` in-game and set **Peak Brightness (Nits)** for your display (Steam Deck OLED: `1000`).

See [linux/LINUX_README.txt](linux/LINUX_README.txt) for manual launch commands and troubleshooting.

## Controls

- `F2` -> `true_hdr`:
  - **Display Calibration:** Peak Brightness (Nits), Scene Paper White, UI / HUD Brightness, Gamma 2.2 Decode (on by default; off = piecewise sRGB; applies to both the scene and the UI)
  - **Tone Mapping:** `Roll-off` (exponential), `C-Infinity` (smoother, from RenoDX), `Clip`; Exposure, Roll-off Start, SDR Highlight Clip Emulation. All three tonemappers leave everything below Roll-off Start untouched and scale RGB together, so they do not shift hue. **SDR Highlight Clip Emulation** (default 0.5) controls how much of SDR's per-channel highlight clipping is kept: at 0 bright flames stay orange, at 1 they turn yellow then white as they did in SDR, at HDR brightness. It changes nothing below SDR white.
  - **Color & Grading:** Contrast (luminance, pivoted at 18% grey), Saturation (OKLab chroma). Both do nothing at 1.0.
  - **HDR Glow & Sharpening** (all off by default, none are part of the original look): **HDR Emissive Light Boost** (multiplies full-emissive surfaces such as lampposts by `EmissiveHdrBoost`), **HDR Light Glow (Bloom)**, and peak-normalized **HDR Adaptive Sharpening (RCAS)**
  - **Diagnostics:** Nit Heatmap
- `Home`: Open/close the ReShade overlay.
- `Ctrl + Alt + H`: Toggle HDR presentation on/off live. While it is off, `true_hdr` outputs SDR: paper white becomes SDR white and brighter highlights roll off.
- `Ctrl + Alt + R`: Reload `openmw_hdr.ini` live.

The UI is blended over the scene in display-encoded (gamma) space, the way OpenMW blends it in SDR, so translucent windows keep their SDR opacity.

When Windows HDR is turned off (`Win + Alt + B`), the add-on stops presenting and `true_hdr` outputs the same SDR image. `F12` screenshots and save-game thumbnails are SDR in both modes.

HDR works in OpenMW's Fullscreen, Windowed Fullscreen and Windowed modes. In the two full-screen modes the OpenGL driver would otherwise present the game window past the desktop compositor, which makes Windows switch the monitor to SDR; the add-on removes the `WS_POPUP` style bit from the window while HDR is on, which prevents that without changing its size, position or look, and puts it back when HDR is toggled off. `FullscreenHdrGuard = false` in `openmw_hdr.ini` disables this.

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
- **RCAS pass** in `shaders/true_hdr.omwfx`: derived from AMD FidelityFX FSR 1.0 RCAS (MIT License, Copyright (c) 2024 Advanced Micro Devices, Inc.).
- **C-Infinity roll-off** in `shaders/true_hdr.omwfx`: ported from [RenoDX](https://github.com/clshortfuse/renodx) `src/shaders/tonemap/c_infinity_rolloff.hlsl` by Musa Haji (MIT License, Copyright (c) 2025 Carlos Lopez Jr.).
- **OKLab conversion** in `shaders/true_hdr.omwfx`: Bjorn Ottosson's OKLab matrices (MIT License / public domain).
- **ReShade Add-on API headers** in `third_party/reshade/`: BSD-3-Clause (Copyright (c) 2014 Patrick Mours).
