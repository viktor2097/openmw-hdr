OpenMW True HDR (Linux / Steam Deck OLED)
=========================================

Native HDR10 / scRGB support for OpenMW (0.49 - 0.52+) on Linux (no ReShade needed).
Works with native Wayland HDR desktops (KDE Plasma 6+, Hyprland, GNOME 48+) and
Gamescope (Steam Deck OLED / SteamOS / Bazzite).

Requirements
------------
- An HDR display with HDR enabled in your desktop settings (or SteamOS Game Mode / Gamescope)
- x86_64 Linux with glibc 2.38+ (SteamOS 3.5+, Arch / CachyOS, Ubuntu 24.04+, Fedora 39+)
- OpenMW 0.49 - 0.52+ (native or Flatpak)

Quick Install (Recommended)
---------------------------
1. Extract this archive.
2. Open a terminal in the extracted folder and run:
     ./install.sh
   This installs libopenmw_true_hdr.so and true_hdr.omwfx, updates OpenMW's settings.cfg
   (both native and Flatpak), and adds an "OpenMW (True HDR)" entry to your app menu.
3. Enable HDR in your display settings (KDE/GNOME/Hyprland), then launch "OpenMW (True HDR)"
   from your app menu and click Play.
4. In-game, press F2, make sure true_hdr is last in your shader chain, and set Peak Brightness
   (Nits) to match your monitor (Steam Deck OLED: 1000).

To uninstall cleanly:
  ./install.sh --uninstall

Steam Deck OLED / Gamescope
---------------------------
After running ./install.sh in Desktop Mode:
- Easiest: right-click "OpenMW (True HDR)" in the app menu -> "Add to Steam", then launch
  it from SteamOS Game Mode (works for native, Luxtorpeda, and Flatpak OpenMW).
- Or add this to an existing OpenMW entry's Steam Launch Options:
    LD_PRELOAD="/home/deck/.local/share/openmw-true-hdr/libopenmw_true_hdr.so:$LD_PRELOAD" %command%

Manual Launch (without install.sh)
----------------------------------
1. Copy shaders/true_hdr.omwfx to ~/.local/share/openmw/data/shaders/true_hdr.omwfx
2. In ~/.config/openmw/settings.cfg, set:
     [Shaders]
     clamp lighting = false

     [Post Processing]
     enabled = true
     chain = true_hdr
3. Launch:
   - Wayland desktop:
       LD_PRELOAD=/path/to/libopenmw_true_hdr.so openmw
     (SDL_VIDEODRIVER=wayland is set automatically on Wayland. On older Mesa/KWin without
     native Wayland color management, prepend ENABLE_HDR_WSI=1.)
   - Gamescope:
       gamescope --hdr-enabled -- env LD_PRELOAD=/path/to/libopenmw_true_hdr.so openmw
   - Flatpak:
       flatpak run --filesystem=/path/to/openmw-true-hdr:ro \
         --env=LD_PRELOAD=/path/to/openmw-true-hdr/libopenmw_true_hdr.so \
         --command=openmw org.openmw.OpenMW

Troubleshooting
---------------
- Log file:    ~/.config/openmw/openmw_hdr.log (override with OPENMW_HDR_LOG=/path/to/log)
- Config file: ~/.config/openmw/openmw_hdr.ini
- If you see flickering or interop issues on a driver, set TransferMode = pbo in openmw_hdr.ini.
- If HDR is off in your desktop/Gamescope, the Vulkan presenter falls back to SDR automatically.
  (If no hardware Vulkan driver is available at all, remove true_hdr from your F2 shader chain.)
