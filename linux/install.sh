#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
XDG_DATA_HOME="${XDG_DATA_HOME:-$HOME/.local/share}"
XDG_CONFIG_HOME="${XDG_CONFIG_HOME:-$HOME/.config}"

INSTALL_DIR="$XDG_DATA_HOME/openmw-true-hdr"
BIN_DIR="$HOME/.local/bin"
APP_DIR="$XDG_DATA_HOME/applications"
OPENMW_DATA_DIR="$XDG_DATA_HOME/openmw/data"
OPENMW_CFG_DIR="$XDG_CONFIG_HOME/openmw"
FLATPAK_ROOT="$HOME/.var/app/org.openmw.OpenMW"
FLATPAK_DATA_DIR="$FLATPAK_ROOT/data/openmw/data"
FLATPAK_CFG_DIR="$FLATPAK_ROOT/config/openmw"
DESKTOP_FILE="$APP_DIR/openmw-true-hdr.desktop"
WRAPPER_BIN="$BIN_DIR/openmw-hdr"

UNINSTALL=0
for arg in "$@"; do
    case "$arg" in
        --uninstall) UNINSTALL=1 ;;
        -h|--help)
            echo "Usage: $0 [--uninstall]"
            echo "  Installs OpenMW True HDR, configures settings.cfg (native + Flatpak), and adds an 'OpenMW (True HDR)' launcher."
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 1
            ;;
    esac
done

update_settings_cfg() {
    local cfg_path="$1"
    mkdir -p "$(dirname "$cfg_path")"
    if command -v python3 >/dev/null 2>&1; then
        python3 - "$cfg_path" <<'PY'
import os, re, sys

path = sys.argv[1]
lines = []
if os.path.exists(path):
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        lines = f.read().splitlines()

def upsert(lines, section, key, value_fn):
    sec_hdr = f"[{section}]"
    sec_idx = None
    next_sec = len(lines)
    for i, ln in enumerate(lines):
        s = ln.strip()
        if s.startswith("[") and s.endswith("]"):
            if sec_idx is not None:
                next_sec = i
                break
            if s.lower() == sec_hdr.lower():
                sec_idx = i
    if sec_idx is None:
        if lines and lines[-1].strip() != "":
            lines.append("")
        lines.append(sec_hdr)
        lines.append(f"{key} = {value_fn(None)}")
        return lines

    key_re = re.compile(r"^\s*" + re.escape(key) + r"\s*=\s*(.*)$", re.IGNORECASE)
    for i in range(sec_idx + 1, next_sec):
        m = key_re.match(lines[i])
        if m:
            lines[i] = f"{key} = {value_fn(m.group(1).strip())}"
            return lines
    insert_at = next_sec
    while insert_at > sec_idx + 1 and lines[insert_at - 1].strip() == "":
        insert_at -= 1
    lines.insert(insert_at, f"{key} = {value_fn(None)}")
    return lines

def ensure_true_hdr_last(existing):
    if not existing:
        return "true_hdr"
    parts = [p.strip() for p in existing.split(",") if p.strip() and p.strip() != "true_hdr"]
    parts.append("true_hdr")
    return ", ".join(parts)

lines = upsert(lines, "Shaders", "clamp lighting", lambda _: "false")
lines = upsert(lines, "Post Processing", "enabled", lambda _: "true")
lines = upsert(lines, "Post Processing", "chain", ensure_true_hdr_last)

with open(path, "w", encoding="utf-8", newline="\n") as f:
    f.write("\n".join(lines) + "\n")
PY
    else
        echo "  (python3 not found — please set [Shaders] clamp lighting = false and [Post Processing] enabled = true, chain = true_hdr in $cfg_path)"
    fi
}

has_flatpak_openmw() {
    [ -d "$FLATPAK_ROOT" ] || (command -v flatpak >/dev/null 2>&1 && flatpak info org.openmw.OpenMW >/dev/null 2>&1)
}

if [ "$UNINSTALL" -eq 1 ]; then
    echo "Removing OpenMW True HDR..."
    rm -rf "$INSTALL_DIR"
    rm -f "$WRAPPER_BIN" "$DESKTOP_FILE" \
        "$OPENMW_DATA_DIR/shaders/true_hdr.omwfx" \
        "$FLATPAK_DATA_DIR/shaders/true_hdr.omwfx"
    if command -v update-desktop-database >/dev/null 2>&1; then
        update-desktop-database "$APP_DIR" 2>/dev/null || true
    fi
    echo "Removed installed files, wrapper ($WRAPPER_BIN), and app menu entry ($DESKTOP_FILE)."
    echo "Note: Remove 'true_hdr' from your OpenMW F2 shader chain (or settings.cfg) if returning to SDR."
    exit 0
fi

if [ ! -f "$SCRIPT_DIR/libopenmw_true_hdr.so" ] || [ ! -f "$SCRIPT_DIR/shaders/true_hdr.omwfx" ]; then
    echo "Error: Run install.sh from the extracted openmw-true-hdr Linux directory." >&2
    exit 1
fi

echo "[1/4] Installing library and shader..."
mkdir -p "$INSTALL_DIR/shaders" "$OPENMW_DATA_DIR/shaders" "$OPENMW_CFG_DIR" "$BIN_DIR" "$APP_DIR"
cp -f "$SCRIPT_DIR/libopenmw_true_hdr.so" "$INSTALL_DIR/libopenmw_true_hdr.so"
chmod 755 "$INSTALL_DIR/libopenmw_true_hdr.so"
cp -f "$SCRIPT_DIR/openmw_hdr.ini" "$INSTALL_DIR/openmw_hdr.ini"
cp -f "$SCRIPT_DIR/shaders/true_hdr.omwfx" "$INSTALL_DIR/shaders/true_hdr.omwfx"
cp -f "$SCRIPT_DIR/shaders/true_hdr.omwfx" "$OPENMW_DATA_DIR/shaders/true_hdr.omwfx"

if [ ! -f "$OPENMW_CFG_DIR/openmw_hdr.ini" ]; then
    cp -f "$SCRIPT_DIR/openmw_hdr.ini" "$OPENMW_CFG_DIR/openmw_hdr.ini"
fi

FOUND_FLATPAK=0
if has_flatpak_openmw; then
    FOUND_FLATPAK=1
    mkdir -p "$FLATPAK_DATA_DIR/shaders" "$FLATPAK_CFG_DIR"
    cp -f "$SCRIPT_DIR/shaders/true_hdr.omwfx" "$FLATPAK_DATA_DIR/shaders/true_hdr.omwfx"
    if [ ! -f "$FLATPAK_CFG_DIR/openmw_hdr.ini" ]; then
        cp -f "$SCRIPT_DIR/openmw_hdr.ini" "$FLATPAK_CFG_DIR/openmw_hdr.ini"
    fi
fi

echo "[2/4] Updating OpenMW settings.cfg..."
update_settings_cfg "$OPENMW_CFG_DIR/settings.cfg"
if [ "$FOUND_FLATPAK" -eq 1 ]; then
    echo "      Updating Flatpak OpenMW settings.cfg ($FLATPAK_CFG_DIR/settings.cfg)..."
    update_settings_cfg "$FLATPAK_CFG_DIR/settings.cfg"
fi

echo "[3/4] Creating wrapper ($WRAPPER_BIN) and app menu entry ($DESKTOP_FILE)..."
cat > "$WRAPPER_BIN" <<EOF
#!/usr/bin/env bash
set -euo pipefail
INSTALL_DIR="$INSTALL_DIR"
HDR_SO="\$INSTALL_DIR/libopenmw_true_hdr.so"
if command -v openmw >/dev/null 2>&1; then
    export LD_PRELOAD="\$HDR_SO\${LD_PRELOAD:+:\$LD_PRELOAD}"
    if [ "\$#" -gt 0 ]; then
        exec openmw "\$@"
    elif command -v openmw-launcher >/dev/null 2>&1; then
        exec openmw-launcher
    else
        exec openmw
    fi
elif command -v flatpak >/dev/null 2>&1 && flatpak info org.openmw.OpenMW >/dev/null 2>&1; then
    if [ "\$#" -gt 0 ]; then
        exec flatpak run --filesystem="\$INSTALL_DIR:ro" --env="LD_PRELOAD=\$HDR_SO" --command=openmw org.openmw.OpenMW "\$@"
    else
        exec flatpak run --filesystem="\$INSTALL_DIR:ro" --env="LD_PRELOAD=\$HDR_SO" org.openmw.OpenMW
    fi
else
    echo "Error: OpenMW not found in PATH or Flatpak (org.openmw.OpenMW)." >&2
    exit 1
fi
EOF
chmod 755 "$WRAPPER_BIN"

cat > "$DESKTOP_FILE" <<EOF
[Desktop Entry]
Type=Application
Name=OpenMW (True HDR)
GenericName=Morrowind Engine with Native HDR
Comment=Launch OpenMW with native Vulkan HDR10 / scRGB output
Exec="$WRAPPER_BIN"
Icon=openmw
Terminal=false
Categories=Game;RolePlaying;
EOF

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$APP_DIR" 2>/dev/null || true
fi

echo "[4/4] Done!"
echo ""
echo "How to launch:"
echo "  - Desktop app menu: search for 'OpenMW (True HDR)' (opens OpenMW Launcher -> click Play)."
echo "  - Terminal:         $WRAPPER_BIN"
echo "  - Steam Deck OLED (Game Mode):"
echo "      Option 1: In Desktop Mode, right-click 'OpenMW (True HDR)' in the app menu -> Add to Steam."
echo "      Option 2: Add to your existing Steam OpenMW Launch Options:"
echo "        LD_PRELOAD=\"$INSTALL_DIR/libopenmw_true_hdr.so:\$LD_PRELOAD\" %command%"
if [ "$FOUND_FLATPAK" -eq 1 ]; then
    echo "      (Flatpak note: for HDR inside Gamescope, install org.freedesktop.Platform.VulkanLayer.gamescope)"
fi
echo ""
echo "Config: $OPENMW_CFG_DIR/openmw_hdr.ini"
echo "Log:    $OPENMW_CFG_DIR/openmw_hdr.log"
echo "To uninstall: $0 --uninstall"
