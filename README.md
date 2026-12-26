# PowerHub

[![Windhawk Mod](https://img.shields.io/badge/Windhawk-powerhub-38bdf8?style=flat-square&logo=windows&logoColor=white&labelColor=0d1117)](https://windhawk.net/)
[![Version](https://img.shields.io/badge/Version-1.2.0-a78bfa?style=flat-square&labelColor=0d1117)](powerhub.wh.cpp)
[![Architecture](https://img.shields.io/badge/Arch-x86--64-34d399?style=flat-square&labelColor=0d1117)](powerhub.wh.cpp)
[![License](https://img.shields.io/badge/License-MIT-f59e0b?style=flat-square&labelColor=0d1117)](LICENSE)

A lightweight, native C++ [Windhawk](https://windhawk.net/) power utility designed to match the official **Windows 11 Settings** app: seamless **Mica Alt** window frame, crisp real app icons, Fluent 2 typography and controls, smooth inertial scrolling with draggable scrollbars, and automatic Dark/Light & Accent Color sync.

All settings auto-save instantly to `%APPDATA%\PowerHub\config.ini`.

## Open Dashboard

Press **Ctrl + Alt + S** (customizable in both **PowerHub Settings** and **Windhawk Settings**) anywhere in Windows to show or hide PowerHub.

## Pages

### 1. Screen Border
- **Interactive 3×3 Monitor Bezel Grid:** Full Left, Right, Top, and Bottom edges plus 4 tight 24 px corners. Defaults: Left Edge = **Tab Switcher** (`Up = Space`, `Down = Alt+Tab`, 150 ms cooldown), Right Edge = **Volume** (`±2%` per tick).
- **FPS-Safe:** Automatically pauses gestures when the cursor is hidden inside games.
- **Taskbar Middle-Click:** **Mute System Audio** (default), **Task View**, **Custom Shortcut**, or **Off**.

### 2. Boss Key (Per-App Presets)
- **Real App Icons:** Native high-resolution icons for active, installed, and configured apps.
- **Clear Separate Key Badges:** Read-only minimal **`Hide key`** and **`Unhide key`** keycaps (supports `Up/Down/Left/Right Arrow`, Numpad, combos, and mouse buttons).
- **Animated App Picker Tabs:** Smooth `Active Apps` / `Installed Apps` SelectorBar animation + live search.
- **NumLock Safety:** Optionally require `NumLock OFF` or `NumLock ON` before unhiding.
- **Stealth:** Zero popups when hiding or restoring, keys pass through normally when a rule does not apply, and all hidden windows auto-restore cleanly on mod unload.

### 3. Phrase Replace
- Clean inline-editable table with **On/Off** toggles, click-to-edit **Trigger** and **Replacement** cells, dynamic `{DATE}` and `{TIME}` tokens, and a default example (`,,g` → `your gmail here`, turned **Off** by default).

### 4. Settings
- Grouped sections: **General**, **Window utilities** (`Alt + Wheel` opacity `5%–100%`, `ScrollLock` Always-On-Top pin, HUD Toasts), **Behavior** (FPS-Safe Mode, Phrase Replace Engine, Border Trigger Width), and **About**.

## Installation

1. Install [Windhawk](https://windhawk.net/).
2. Click **Create a new mod** in Windhawk.
3. Paste the contents of [`powerhub.wh.cpp`](powerhub.wh.cpp) and click **Compile mod**.
4. Press **Ctrl + Alt + S** to open the dashboard.

## License

MIT License — see [LICENSE](LICENSE) for details.
