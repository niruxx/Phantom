# Phantom

Phantom is a graphical virtual display manager for Linux. Create a display, choose its resolution and refresh rate, see active outputs, and stop a display from a desktop app instead of managing everyday setup through terminal commands.

Phantom supports **KDE Plasma on Wayland**. Phantom is not a kernel display driver.

## Why Phantom?

Sunshine streams a display supplied by the operating system; it does not create virtual displays itself. Its maintainers have clarified that display creation is outside Sunshine's native feature set, and that compatibility with a separately created virtual display depends on the desktop and capture path. [Sunshine issue #5266](https://github.com/LizardByte/Sunshine/issues/5266)

Linux display setup varies by desktop and often means learning compositor-specific tools, writing scripts, or configuring a driver. Phantom aims to make the virtual-display part of a streaming setup feel closer to familiar Windows workflows: configure a screen in a GUI, make it available for remote play, and close it when finished.

Steam's automatic SudoVDA virtual-display feature is currently documented by Valve for **Windows**. Phantom provides a KDE Plasma virtual-output workflow for Linux; it does not install or emulate SudoVDA. [Steam Client update notes](https://store.steampowered.com/news/posts/?enddate=1777419540&feed=steam_community_announcements)

## Features

- Create a named virtual output on KDE Plasma
- Set a custom resolution and refresh rate
- View and select displays in a position-aware layout diagram
- Stop Phantom-managed outputs without disabling physical or unrelated displays
- Set an optional VNC password and show only a selected output
- Keep a display running after closing the Phantom window using a per-user systemd service

Phantom currently creates a fixed display mode. It does not yet switch modes automatically to match each incoming streaming client or switch between physical and virtual screens when a stream starts and ends.

## Requirements

- KDE Plasma running a Wayland session
- Qt 6.4 or newer, including Qt Widgets development files
- CMake 3.21 or newer and a C++17 compiler
- `krfb-virtualmonitor` from KDE's KRFB package
- `kscreen-doctor` from KDE's KScreen package
- `systemd-run` and an active per-user systemd manager

## Compile and run

### Arch Linux

Install the build and runtime dependencies:

```sh
sudo pacman -S cmake base-devel qt6-base krfb kscreen
```

Configure, compile, and launch:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/phantom
```

On other distributions, install the equivalent Qt 6 Widgets, CMake, C++ compiler, `systemd-run`, KRFB, and KScreen first.

## Build distribution packages

The package manifest creates Arch Linux, Debian, and Fedora packages from the same CMake install layout. Install CMake, a C++ compiler, Qt 6 Widgets development files, and [nFPM](https://nfpm.goreleaser.com/) first, then run:

```sh
./packaging/build-packages.sh
```

This produces `dist/phantom-0.1.0-1-x86_64.pkg.tar.zst`, a Debian `.deb`, and a Fedora `.rpm`. To build one format only, pass `archlinux`, `deb`, or `rpm` to the script. Build on the target distribution (or its matching container) to use that distribution's compiler, Qt libraries, and dependency metadata.

The distribution packages declare Qt, systemd, KRFB, and KScreen as runtime dependencies. The repository does not yet include a license declaration, so package metadata marks the license as `LicenseRef-Unknown` until the project license is chosen.

### Install, upgrade, and remove packages

Build the package for the distribution where it will be installed. Install or upgrade with the matching package manager:

```sh
# Arch Linux
sudo pacman -U dist/phantom-0.1.0-1-x86_64.pkg.tar.zst

# Debian or Ubuntu
sudo apt install ./dist/phantom_0.1.0-1_amd64.deb

# Fedora
sudo dnf install ./dist/phantom-0.1.0-1.x86_64.rpm
```

Use the same install command with a newer package to upgrade. Before removing Phantom, stop its virtual displays and turn off **Start selected display at boot** for persistent displays. Remove the package with `sudo pacman -Rns phantom`, `sudo apt remove phantom`, or `sudo dnf remove phantom`. Package removal does not delete per-user Phantom settings or generated user-systemd units; disable persistent displays from Phantom before uninstalling if they should not continue running.

## Create and stop a display

1. Log in to KDE Plasma on Wayland and open Phantom.
2. Enter a display name using letters, numbers, hyphens, or underscores.
3. Choose a resolution such as `1920x1080` and a refresh rate in Hz. You can also set a VNC password.
4. Select **Create display**. Phantom creates an output named `Virtual-Phantom-<name>` and asks KWin to use the requested mode.
5. Select a Phantom output in **Active outputs** and choose **Stop selected** when finished.

Use **Refresh list** if the display layout needs updating. Displays appear as selectable tiles arranged to match the desktop layout, with Phantom-managed outputs, other virtual outputs, and physical displays identified separately. You can create several Phantom displays at once; each needs a unique name. Select a Phantom tile to stop only that display or change its per-display startup setting. Use **Profile assigned to selected display** to associate a saved profile with a display; the assignment is shown on its tile and is cleared if that profile is deleted.

After creating a virtual display, confirm it within the configured timeout or Phantom deletes it. When disabling other displays, Phantom asks you to confirm that you can still see the selected screen; if you do not confirm, it restores the previously enabled outputs. The timeout (10–120 seconds) and recovery retry count can be changed in **Settings**. Phantom saves the recovery state before switching and watches the selected output; if it disappears or becomes disabled, Phantom retries restoring the previous outputs, including after Phantom restarts. KScreen reports output enablement, which cannot guarantee that a physical panel is actually visible; test display switching carefully. Phantom also restores physical displays before the app exits or the Plasma session shuts down, including logout started with Ctrl+Alt+Delete. Open **Settings** to customize the global shortcut that restores physical displays and stops the selected Phantom virtual display; the default is Ctrl+Alt+R. Desktop notifications are enabled by default and can be turned off in **Settings**. The display runs as a user service, so closing Phantom does not stop it. Phantom only stops outputs with the `Virtual-Phantom-` prefix.

Phantom can remain in the system tray after its window is closed. The tray menu can show the window, create or stop a display, restore physical displays, open Settings, or quit. Enable **Start Phantom automatically on login** in Settings to create a user autostart entry, and enable **Start minimized in the system tray** to keep the window hidden after login.

To make a specific virtual display available after a reboot, select it and enable **Start selected display at boot**. Phantom stores its name, resolution, refresh rate, and optional VNC password in an owner-only configuration and creates an enabled user-systemd service. It also enables user lingering when the system allows it, so the service can start before login. If lingering cannot be enabled, the display remains persistent for future logins but may not start until the user logs in. Turning the option off keeps the display active now while removing its boot startup. The stored VNC password is kept in the owner-only service configuration; do not share that file.

Profiles save a display name, resolution, refresh rate, optional VNC password, and login-startup preference. Choose a profile in the **Profile** selector, adjust the fields if needed, and select **Save profile**. Use **Start profile** to create that display, or select it from the tray's **Profiles** menu. Enable **Start this profile on login** to make Phantom start automatically and create the profile's display after login. The command line can list profiles with `phantom --list-profiles` or start one with `phantom --start-profile "Profile name"`.

In **Settings → Streaming integration**, enable Sunshine, Moonlight, or Steam Remote Play and select a saved profile for each. Phantom polls local processes every two seconds. When a configured application starts a session, it creates that profile; when the session ends, it restores physical displays and stops only the display created for the session. Steam detection requires a process command line that identifies an active streaming session, so ordinary Steam gameplay or a normally running Steam client does not trigger display changes. Process detection is best-effort and cannot identify every third-party launcher or Flatpak wrapper.

The VNC password is passed to `krfb-virtualmonitor` using its `--password` command-line option, so local processes may be able to see it while the service is running. Select an output in **Active outputs** and turn on **Disable other displays** to show only that output. Turning the toggle off restores outputs that were enabled before the toggle was turned on.

The desktop controls the virtual display's position and primary-display state. If a game or streaming app opens on the wrong screen, adjust the layout or primary output in KDE System Settings under **Display & Monitor**.

## Use with Sunshine and Moonlight

Phantom creates the output; Sunshine still handles streaming and Moonlight is the client. The exact capture method and display-selection controls depend on the Sunshine version and package.

1. Create the Phantom display before starting a stream. Choose a mode that matches the client you plan to use.
2. Start Sunshine in the same Wayland session.
3. In Sunshine's configuration, choose a capture method supported by your desktop and package. Recent Sunshine builds provide a KDE/KWin capture method; XDG Desktop Portal capture is another option. Sunshine's documentation notes that its KWin method is not currently suitable for the Flatpak package, which should use portal capture instead. [Sunshine capture configuration](https://docs.lizardbyte.dev/projects/sunshine/master/md_docs_2configuration.html#capture)
4. If Sunshine offers an output selector, choose the Phantom output. Sunshine documents `output_name` for selecting displays; check the startup log for the display names visible to your selected capture backend. [Sunshine display selection](https://docs.lizardbyte.dev/projects/sunshine/master/md_docs_2configuration.html#output_name)
5. Pair Moonlight with Sunshine and connect. Set the Moonlight resolution and frame rate to a mode supported by the Phantom display.

If Sunshine was already running before the output was created, restart it or reconnect so it can refresh its display list. If capture is black or targets another monitor, check Sunshine's selected capture method and display name, then check the display's primary status and placement in your desktop's display settings.

Sunshine's capture methods do not all see the same outputs: KWin capture uses KDE screencasting, portal capture uses XDG Desktop Portal, and KMS capture reads kernel display devices. Compositor-created virtual outputs may not appear to a KMS-only capture path. Refer to the [Sunshine capture documentation](https://docs.lizardbyte.dev/projects/sunshine/master/md_docs_2configuration.html#capture) for the behavior of your version.

## Use with Steam Remote Play

Steam Remote Play uses Steam's host capture path, so creating a Phantom display does not guarantee that every Steam build will capture or select it. Steam's Windows SudoVDA workflow is separate from Phantom's Linux/KWin output.

1. Create the Phantom display before connecting from the Steam Link or Steam client.
2. In Steam on the host, open **Settings → Remote Play** and enable Remote Play.
3. If Steam captures the physical screen, set the Phantom output as primary in KDE's **Display & Monitor** settings, then reconnect.
4. Match the stream's resolution and frame rate to the Phantom mode when those controls are available in the client.

Steam Remote Play capture on Linux depends on the Steam build, Wayland/PipeWire support, and desktop configuration. Phantom does not configure Steam or guarantee that Steam can target an individual virtual output. See [Steam Remote Play support](https://help.steampowered.com/en/faqs/view/0689-74B8-92AC-10F2?l=english) for Steam's host and client settings.

## Troubleshooting

Open **Diagnostics** from the main window or system tray to run health checks, inspect recent Phantom display-service logs and operations, and copy a report with suggested fixes. The same required-command and session checks run at startup; any issues appear in the status area. Review the report before sharing it because service logs can contain local usernames or paths.

### Phantom says no outputs were found

Use **Refresh list** and make sure Phantom is running inside a KDE Plasma Wayland session with `kscreen-doctor`.

### The requested refresh rate was not applied

KWin or the graphics driver may reject a mode. Check the status message and verify that the selected resolution and refresh rate are supported by the system. The output can remain at its default refresh rate if custom mode selection fails.

### Sunshine does not show the virtual output

Confirm the output is active in Phantom, then restart or reconnect Sunshine. Check its capture method and startup log. Native Sunshine builds can use KWin capture; Sunshine's Flatpak documentation recommends portal capture instead of KWin capture.

### Steam shows the wrong display or a black stream

Check that Steam can capture the current Wayland session. Set the Phantom output as primary in the desktop's display settings, reconnect, and consult Steam's Remote Play logs or support guidance. Steam support depends on its own capture path; Phantom only creates the desktop output.

### The display remains after closing Phantom

That is expected. Phantom starts the display as a per-user systemd service. Reopen Phantom, select the `Virtual-Phantom-...` output, and choose **Stop selected**.

## FAQ

### Does Phantom add virtual-display support to Sunshine?

No. Sunshine remains responsible for capture and streaming. Phantom creates a KDE virtual output that Sunshine may be able to capture, depending on its capture backend and package.

### Does Phantom work on wlroots desktops, X11, or Windows?

wlroots desktops, X11, and Windows are not currently supported.

### Does the display stop when I close the app?

No. It remains active as a user service until you stop it from Phantom or stop that service yourself.

### Can Phantom automatically match a Moonlight or Steam Link client?

Not yet. Choose the resolution and refresh rate in Phantom before connecting, then select matching stream settings in the client where available.

### Why can the output appear in Plasma but not in my streaming app?

Each application captures displays through its own backend. Plasma virtual outputs are compositor outputs and may not be visible through a kernel-only capture method. Check the streaming app's Wayland/PipeWire or portal capture support.

### Is HDR supported?

Phantom does not currently provide HDR controls or guarantee HDR support for virtual outputs. HDR behavior depends on KWin, the graphics driver, and the streaming application's capture and encoding paths.
