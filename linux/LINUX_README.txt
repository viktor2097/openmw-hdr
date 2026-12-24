OpenMW True HDR — Experimental Linux / Steam Deck OLED Build
==============================================================

Experimental LD_PRELOAD library (no ReShade required).
Bridges OpenMW's OpenGL 16-bit float output to a native Vulkan HDR10 / scRGB swapchain.
Supports Gamescope (Steam Deck OLED / SteamOS / Bazzite) and Wayland HDR desktops (KDE Plasma 6+, Hyprland, GNOME 48+).

Installation
------------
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
Option A — Steam Deck OLED / Gamescope (recommended):
  gamescope --hdr-enabled -- env LD_PRELOAD=/path/to/libopenmw_true_hdr.so openmw

  (Important: put LD_PRELOAD AFTER "gamescope -- env" so it only hooks openmw, not gamescope.)

  On Steam Deck (Steam Launch Options for OpenMW):
    env LD_PRELOAD=/home/deck/openmw-true-hdr/libopenmw_true_hdr.so %command%
  (SteamOS Game Mode already runs inside Gamescope with HDR enabled automatically.)

Option B — Native Wayland HDR desktop (KDE Plasma 6+, Hyprland, GNOME 48+):
  ENABLE_HDR_WSI=1 SDL_VIDEODRIVER=wayland LD_PRELOAD=/path/to/libopenmw_true_hdr.so openmw

In-game Setup
-------------
1. Press F2, confirm true_hdr is last in your active shader chain, and set Peak Brightness (Nits)
   for your display (Steam Deck OLED: 1000 nits).
2. Optional toggles in F2: HDR Emissive Light Boost (for dim lampposts), HDR Light Glow (Bloom),
   and HDR Adaptive Sharpening (RCAS).

Troubleshooting
---------------
- Log file: ~/.config/openmw/openmw_hdr.log (override with OPENMW_HDR_LOG=/path/to/log)
- Config file: ~/.config/openmw/openmw_hdr.ini (or next to libopenmw_true_hdr.so)
- If GL_EXT_memory_object_fd interop has issues on a driver, set TransferMode = pbo in openmw_hdr.ini.
- If Gamescope/Wayland doesn't advertise an HDR format, the library falls back to SDR automatically.
