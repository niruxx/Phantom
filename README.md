# Phantom

Phantom is a graphical virtual display manager for Linux. Create a display, choose its resolution and refresh rate, see active outputs, and stop a display from a desktop app instead of managing everyday setup through terminal commands.

Phantom supports **KDE Plasma and GNOME on Wayland**. Its Qt interface is shared across desktops; display creation is handled by a desktop-specific backend. Phantom is not a kernel display driver.

## Why Phantom?

Sunshine streams a display supplied by the operating system; it does not create virtual displays itself. Its maintainers have clarified that display creation is outside Sunshine's native feature set, and that compatibility with a separately created virtual display depends on the desktop and capture path. [Sunshine issue #5266](https://github.com/LizardByte/Sunshine/issues/5266)

Linux display setup varies by desktop and often means learning compositor-specific tools, writing scripts, or configuring a driver. Phantom aims to make the virtual-display part of a streaming setup feel closer to familiar Windows workflows: configure a screen in a GUI, make it available for remote play, and close it when finished.

Steam's automatic SudoVDA virtual-display feature is currently documented by Valve for **Windows**. Phantom provides separate KDE and GNOME virtual-output workflows for Linux; it does not install or emulate SudoVDA. [Steam Client update notes](https://store.steampowered.com/news/posts/?enddate=1777419540&feed=steam_community_announcements)

## Features

- Create a named virtual output on KDE Plasma or GNOME Wayland
- Set a custom resolution and refresh rate
- View and select KDE displays in a position-aware layout diagram; GNOME outputs remain in a list
- Stop Phantom-managed outputs without disabling physical or unrelated displays
- Set an optional KDE VNC password and show only a selected KDE output
- Keep a display running after closing the Phantom window using a per-user systemd service

Phantom currently creates a fixed display mode. It does not yet switch modes automatically to match each incoming streaming client or switch between physical and virtual screens when a stream starts and ends.

## Requirements

- KDE Plasma or GNOME running a Wayland session
- Qt 6.4 or newer, including Qt Widgets development files
- CMake 3.21 or newer and a C++17 compiler
- `krfb-virtualmonitor` from KDE's KRFB package
- `kscreen-doctor` from KDE's KScreen package
- `systemd-run` and an active per-user systemd manager
- KDE: `krfb-virtualmonitor` and `kscreen-doctor`
- GNOME: `vmon` and Mutter's `gdctl` command. The [`mutter-virtual-monitor` helper](https://github.com/in-jun/mutter-virtual-monitor) supplies `vmon`; it uses Mutter's `RecordVirtual` API and negotiates the selected display mode through PipeWire.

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

On other distributions, install the equivalent Qt 6 Widgets, CMake, C++ compiler, and `systemd-run` first. KDE users also need KRFB and KScreen. GNOME users need Mutter's `gdctl` and the `vmon` helper. The helper's upstream README has build instructions; it has been tested on GNOME 50, and virtual output support depends on the installed Mutter version and portal/session configuration.

## Build distribution packages

The package manifest creates Arch Linux, Debian, and Fedora packages from the same CMake install layout. Install CMake, a C++ compiler, Qt 6 Widgets development files, and [nFPM](https://nfpm.goreleaser.com/) first, then run:

```sh
./packaging/build-packages.sh
```

This produces `dist/phantom-0.1.0-1-x86_64.pkg.tar.zst`, a Debian `.deb`, and a Fedora `.rpm`. To build one format only, pass `archlinux`, `deb`, or `rpm` to the script. Build on the target distribution (or its matching container) to use that distribution's compiler, Qt libraries, and dependency metadata.

KDE backend packages are optional dependencies; GNOME's `vmon` helper is not bundled and must be installed separately. The repository does not yet include a license declaration, so package metadata marks the license as `LicenseRef-Unknown` until the project license is chosen.

## Create and stop a display

1. Log in to KDE Plasma or GNOME on Wayland and open Phantom.
2. Enter a display name using letters, numbers, hyphens, or underscores.
3. Choose a resolution such as `1920x1080` and a refresh rate in Hz. On KDE, you can also set a VNC password.
4. Select **Create display**. KDE creates an output named `Virtual-Phantom-<name>` and asks KWin to use the requested mode. GNOME uses Mutter's virtual-output stream and displays a `Meta-*` output.
5. Select a Phantom output in **Active outputs** and choose **Stop selected** when finished.

Use **Refresh list** if the display layout needs updating. KDE displays appear as selectable tiles arranged to match the desktop layout; GNOME outputs remain a text list. When the KDE toggle disables a physical screen, Phantom gives you 30 seconds to confirm that you can still see the selected screen. If you do not confirm, it restores the previously enabled displays. The display runs as a user service, so closing Phantom does not stop it. Phantom tracks its GNOME outputs separately and only stops GNOME outputs it created; on KDE it only stops outputs with the `Virtual-Phantom-` prefix.

The VNC password is passed to `krfb-virtualmonitor` using its `--password` command-line option, so local processes may be able to see it while the service is running. On KDE, select an output in **Active outputs** and turn on **Disable other displays** to show only that output. Turning the toggle off restores outputs that were enabled before the toggle was turned on. This toggle is currently KDE-only.

The desktop controls the virtual display's position and primary-display state. If a game or streaming app opens on the wrong screen, adjust the layout or primary output in KDE System Settings under **Display & Monitor** or in GNOME **Settings → Displays**.

## Use with Sunshine and Moonlight

Phantom creates the output; Sunshine still handles streaming and Moonlight is the client. The exact capture method and display-selection controls depend on the Sunshine version and package.

1. Create the Phantom display before starting a stream. Choose a mode that matches the client you plan to use.
2. Start Sunshine in the same Wayland session.
3. In Sunshine's configuration, choose a capture method supported by your desktop and package. Recent Sunshine builds provide a KDE/KWin capture method on KDE; XDG Desktop Portal capture is another option and is the path to try on GNOME. Sunshine's documentation notes that its KWin method is not currently suitable for the Flatpak package, which should use portal capture instead. [Sunshine capture configuration](https://docs.lizardbyte.dev/projects/sunshine/master/md_docs_2configuration.html#capture)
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

### Phantom says no outputs were found

Use **Refresh list** and make sure Phantom is running inside a supported Wayland session. KDE needs `kscreen-doctor`; GNOME needs `gdctl`.

### The requested refresh rate was not applied

KWin, Mutter, or the graphics driver may reject a mode. Check the status message and verify that the selected resolution and refresh rate are supported by the system. On KDE the output can remain at its default refresh rate if custom mode selection fails; on GNOME the PipeWire mode negotiation must complete for the virtual monitor to appear.

### Sunshine does not show the virtual output

Confirm the output is active in Phantom, then restart or reconnect Sunshine. Check its capture method and startup log. Native Sunshine builds can use KWin capture on KDE; Sunshine's Flatpak documentation recommends portal capture instead of KWin capture. On GNOME, make sure the `vmon` service is active and try portal capture.

### Steam shows the wrong display or a black stream

Check that Steam can capture the current Wayland session. Set the Phantom output as primary in the desktop's display settings, reconnect, and consult Steam's Remote Play logs or support guidance. Steam support depends on its own capture path; Phantom only creates the desktop output.

### The display remains after closing Phantom

That is expected. Phantom starts the display as a per-user systemd service. Reopen Phantom, select the `Virtual-Phantom-...` output, and choose **Stop selected**.

## FAQ

### Does Phantom add virtual-display support to Sunshine?

No. Sunshine remains responsible for capture and streaming. Phantom creates a KDE virtual output that Sunshine may be able to capture, depending on its capture backend and package.

### Does Phantom work on GNOME, wlroots desktops, X11, or Windows?

GNOME Wayland is supported when Mutter's virtual monitor API, `gdctl`, and `vmon` are available. wlroots desktops, X11, and Windows are not currently supported.

### Does the display stop when I close the app?

No. It remains active as a user service until you stop it from Phantom or stop that service yourself.

### Can Phantom automatically match a Moonlight or Steam Link client?

Not yet. Choose the resolution and refresh rate in Phantom before connecting, then select matching stream settings in the client where available.

### Why can the output appear in Plasma but not in my streaming app?

Each application captures displays through its own backend. KDE and GNOME virtual outputs are compositor outputs and may not be visible through a kernel-only capture method. Check the streaming app's Wayland/PipeWire or portal capture support.

### Is HDR supported?

Phantom does not currently provide HDR controls or guarantee HDR support for virtual outputs. HDR behavior depends on KWin, the graphics driver, and the streaming application's capture and encoding paths.
