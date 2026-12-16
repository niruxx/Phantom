# Phantom Roadmap

The goal is to evolve Phantom from a manual virtual-display utility into a reliable,
Windows-style virtual-display service for KDE Plasma.

## 1. Background and tray mode

- [x] Run minimized in the system tray.
- [x] Keep the display reset hotkey active without a visible window.
- [x] Add optional automatic startup on login.
- [x] Add tray actions for creating, stopping, resetting, and opening displays.

## 2. Persistent background service

- Separate display lifecycle management from the graphical interface.
- Manage virtual displays, recovery, and global shortcuts independently of the UI.
- Restore physical outputs automatically after crashes or forced shutdown.
- Reconcile service state with KWin after restart or configuration changes.

## 3. Automatic display profiles

- [x] Save resolution, refresh rate, VNC password, and output preferences.
- [x] Recreate the last used display automatically on login.
- [x] Support multiple named profiles.
- [x] Allow a profile to be selected from the tray or command line.

## 4. Streaming integration

- [x] Detect Sunshine/Moonlight and Steam streaming sessions.
- [x] Automatically create a display when streaming starts.
- [x] Restore physical displays when streaming ends.
- [x] Support configurable behavior for each streaming application.

## 5. Safer output switching

- [x] Detect enabled physical outputs from KScreen and watch the selected output while physical outputs are disabled.
- [x] Persist the previous enabled output IDs before switching, so recovery survives a Phantom restart.
- [x] Restore the previous setup if the selected output disappears or is disabled, retrying failed recovery.
- [x] Allow the confirmation timeout and recovery retry count to be configured.
- [ ] Verify that a display is physically visible, and use KWin-specific APIs or compositor notifications where possible instead of relying only on KScreen.

## 6. Desktop notifications

- [x] Notify users when a display is created, deleted, restored, or fails.
- [x] Show confirmation countdowns in the dialog and send a warning notification near expiry.
- [x] Report shortcut registration and display-service startup failures.

## 7. Service health and diagnostics

- [x] Check KRFB, KScreen, systemd, KGlobalAccel, KWin, and Plasma Wayland session availability.
- [x] Validate required commands and the user systemd manager at startup; inspect configured Phantom units in Diagnostics.
- [x] Provide a copyable diagnostic report with actionable remediation.
- [x] Add a troubleshooting view for Phantom service logs and recent display operations.

## 8. Configuration and packaging

- [x] Install a desktop launcher and provide a user-configurable login autostart entry.
- [x] Package a reusable systemd user-service template and generate per-display units from user settings.
- [x] Declare Qt, systemd, KRFB, and KScreen dependencies for Arch Linux, Debian, and Fedora packages.
- [x] Install application metadata and the application icon.
- [x] Document package installation, upgrades, uninstallation, and retained per-user services.

## 9. Multiple virtual displays

- [x] Manage several named virtual outputs concurrently.
- [x] Associate saved profiles with individual displays and stop the selected display independently.
- [x] Check KScreen outputs, saved persistent configurations, and user-service state before reusing a display name.
- [x] Label Phantom-managed, other virtual, and physical outputs in the display overview.

## 10. Crash-safe state

- Persist the exact prior display configuration.
- Recover it after application crashes, logout, reboot, or KWin restart.
- Store service state atomically and validate it before applying changes.
- Record failed recovery attempts for diagnostics.

## Recommended implementation order

1. Persistent background service and crash-safe state.
2. Tray mode and autostart.
3. Safer output switching and automatic recovery.
4. Display profiles and multiple virtual displays.
5. Streaming integration.
6. Notifications, diagnostics, and packaging improvements.
