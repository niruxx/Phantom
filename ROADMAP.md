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

- Detect whether a physical display is actually visible.
- Automatically restore physical outputs if a virtual-only configuration becomes unusable.
- Use KWin-specific APIs or compositor notifications where possible instead of relying only on `kscreen-doctor`.
- Add a configurable recovery timeout and retry behavior.

## 6. Desktop notifications

- Notify users when a display is created, deleted, restored, or fails.
- Show a countdown for confirmation windows.
- Report shortcut registration and service startup failures.

## 7. Service health and diagnostics

- Check KRFB, KScreen, systemd, KGlobalAccel, KWin, and session availability.
- Validate required commands and user services during startup.
- Provide a diagnostic report with actionable remediation.
- Add a troubleshooting view for logs and recent display operations.

## 8. Configuration and packaging

- Add a desktop autostart entry.
- Include systemd user-service templates.
- Package KDE dependencies correctly for Arch Linux, Debian, and Fedora.
- Add complete application metadata and an application icon.
- Document installation, upgrade, and uninstallation behavior.

## 9. Multiple virtual displays

- Manage several named virtual outputs concurrently.
- Assign profiles and stop individual displays independently.
- Prevent duplicate names and conflicting output configurations.
- Provide a clear overview of managed and unrelated displays.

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
