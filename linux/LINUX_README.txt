OpenMW True HDR — Experimental Linux / Steam Deck OLED Build
==============================================================

Experimental LD_PRELOAD library (no ReShade required).
Bridges OpenMW's OpenGL 16-bit float output to a native Vulkan HDR10 / scRGB swapchain
via SDL2 window/surface interception. Supports Gamescope (Steam Deck OLED / SteamOS / Bazzite)
and native Wayland HDR desktops (KDE Plasma 6+, Hyprland, GNOME 48+).

Installation (Quick — Recommended)
----------------------------------
1. Extract this archive and run:
     ./install.sh
   This installs libopenmw_true_hdr.so + shaders/true_hdr.omwfx, updates
   ~/.config/openmw/settings.cfg, and adds an "OpenMW (True HDR)" launcher
   to your desktop app menu (and ~/.local/bin/openmw-hdr).
   (Run "./install.sh --uninstall" to remove it cleanly.)

Manual Installation
-------------------
1. Extract this archive somewhere convenient (e.g., ~/openmw-true-hdr/).
2. Copy shaders/true_hdr.omwfx to:
     ~/.local/share/openmw/data/shaders/true_hdr.omwfx
   (or your OpenMW data directory's shaders/ folder).
3. In ~/.config/openmw/settings.cfg, set:
     [Shaders]
     clamp lighting = false

     [Post Processing]
     enabled = true
     chain = true_hdr

Launching OpenMW with HDR
-------------------------
Option A — Desktop App Menu (after running ./install.sh):
  Launch "OpenMW (True HDR)" from your KDE/GNOME/app launcher, then click Play.
  On native Wayland desktops, libopenmw_true_hdr.so automatically sets
  SDL_VIDEODRIVER=wayland when needed (unless you override it or run in Gamescope).

Option B — Steam Deck OLED / Gamescope:
  Easiest (after running ./install.sh in Desktop Mode):
    Right-click "OpenMW (True HDR)" in the app menu -> "Add to Steam", then launch it
    from SteamOS Game Mode (works for both native/Luxtorpeda and Flatpak OpenMW).

  Or add to an existing OpenMW entry's Steam Launch Options:
    LD_PRELOAD="/home/deck/.local/share/openmw-true-hdr/libopenmw_true_hdr.so:$LD_PRELOAD" %command%
  (Preserves Steam's own overlay preload. SteamOS Game Mode already runs inside Gamescope with HDR.)

  Manual Gamescope command:
    gamescope --hdr-enabled -- env LD_PRELOAD=/path/to/libopenmw_true_hdr.so openmw
  (Put LD_PRELOAD AFTER "gamescope -- env" so it only hooks openmw, not gamescope.)

Option C — Manual Native Wayland HDR desktop (KDE Plasma 6+, Hyprland, GNOME 48+):
  LD_PRELOAD=/path/to/libopenmw_true_hdr.so openmw

  Note: SDL_VIDEODRIVER=wayland is auto-enabled on Wayland sessions. On older Mesa/KWin builds
  without native Wayland color management, prepend ENABLE_HDR_WSI=1.

Option D — Flatpak (org.openmw.OpenMW):
  Flatpak strips LD_PRELOAD by default and starts openmw-launcher first. Launch openmw directly:
    flatpak run --filesystem=/path/to/openmw-true-hdr:ro \
      --env=LD_PRELOAD=/path/to/openmw-true-hdr/libopenmw_true_hdr.so \
      --command=openmw org.openmw.OpenMW
  (Inside Gamescope, ensure the org.freedesktop.Platform.VulkanLayer.gamescope Flatpak extension is installed.)

In-game Setup
-------------
1. Press F2, confirm true_hdr is last in your active shader chain, and set Peak Brightness (Nits)
   for your display (Steam Deck OLED: 1000 nits).
2. Optional toggles in F2: HDR Emissive Light Boost (for dim lampposts), HDR Light Glow (Bloom),
   and HDR Adaptive Sharpening (RCAS).

Troubleshooting
---------------
- Requirements: x86_64 Linux with glibc 2.38+ (SteamOS 3.5+, Arch / CachyOS, Ubuntu 24.04+, Fedora 39+).
- Log file: ~/.config/openmw/openmw_hdr.log (override with OPENMW_HDR_LOG=/path/to/log)
- Config file: ~/.config/openmw/openmw_hdr.ini (falls back to openmw_hdr.ini beside the .so)
- If GL_EXT_memory_object_fd interop has issues on a driver, set TransferMode = pbo in openmw_hdr.ini.
- If Gamescope/Wayland does not advertise HDR, the Vulkan presenter falls back to SDR automatically.
  (If no hardware Vulkan driver is available at all, OpenMW runs on native OpenGL — remove true_hdr
  from your F2 shader chain in that case so raw linear HDR values are not shown directly.)
