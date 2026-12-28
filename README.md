# Phantom

Phantom manages virtual displays in an existing KDE Plasma Wayland session. It uses a native Qt 6 desktop window, an optional tray menu and a local CLI. **Experimental** on KWin 6.8. The KDE protocol used to create outputs is private. Keep a working physical monitor connected.

## Build and install

Use Linux with a C++20 compiler, CMake 3.22+, Ninja, pkg-config, Qt 6 Core, Network, Widgets, SVG and Wayland platform support, libwayland-client and wayland-scanner. Runtime requires Plasma Wayland, PipeWire and libkscreen with kscreen-doctor. The installed Breeze icon theme supplies standard actions. The protocol definitions are included. No custom compositor or privileged service is needed.

On Arch, the quickest route is the package from the [latest release](https://github.com/niruxx/Phantom/releases/latest), installed with `sudo pacman -U phantom-displays-*.pkg.tar.zst`. To build it yourself, install base-devel, cmake, ninja, pkgconf, wayland, qt6-base, qt6-svg, libkscreen, kwin and pipewire. From this checkout run `makepkg -si` to build and install the local PKGBUILD, or use a user prefix.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build
~/.local/bin/phantom
```

Include ~/.local/bin on PATH for the desktop entry. To run without installing, use `./build/phantom` from a terminal inside Plasma. If the compositor filters screencast access, install the desktop entry and start from the application launcher. A missing global or a denied request cannot be fixed by changing a resolution. Do not run Phantom as root.

To uninstall, close the manager, run `phantom restore` then `phantom stop`. For a package install use `sudo pacman -R phantom-displays`. For the user prefix above, remove ~/.local/bin/phantom, ~/.local/share/applications/org.phantom.Displays.desktop and ~/.local/share/icons/hicolor/scalable/apps/phantom.svg. Profiles remain under $XDG_CONFIG_HOME/Phantom (normally ~/.config/Phantom). No project redistribution license has been specified. The XML files carry their upstream terms.

## Everyday use

Choose **Add display**. A stream starts at the requested pixel size. KScreen applies scale, rotation, placement, priority and an exact mode when available. Presets are requests. KWin cannot enumerate hypothetical modes before an output exists. 60 Hz is the conservative starting point. For example, a 144 Hz request on our test system generated 143.878 Hz at 1080p. Phantom accepts a rate within 0.25 Hz of the request and reports the applied value. Larger mismatches are rejected. Sunshine stream hooks require an exact rate unless given --allow-rounded-hz.

Select an owned display and drag it against a neighbor. Arrow keys move by one logical pixel and Shift moves by ten. Use Apply and confirm within the preview window. The service rolls back after 20 seconds without confirmation. Revert before Apply discards local edits. A resolution change recreates the stream and can interrupt capture or change its PipeWire node. Names are fixed at creation. Use a new name for an additional output.

Profiles store one display each. Duplicate and edit them for different clients. Disable releases the stream and remembers settings in the session service. Remove also forgets that session entry. Closing or quitting the GUI leaves active streams alone. Close to tray is opt-in. Use Refresh from the menu after external changes. The layout groups KWin Virtual- connectors separately. Other software-defined connectors may appear under Connected. Only outputs owned by the current service are editable.

## CLI

```sh
phantom list
phantom status --json
phantom create --name Gaming --width 2560 --height 1440 --refresh 60
phantom update --name Gaming --width 1920 --height 1080 --refresh 60 --scale 1.25 --rotation left --x -864 --y 0 --primary --preview
phantom confirm
phantom measure Virtual-Phantom-Gaming --json
phantom disable Gaming
phantom enable Gaming
phantom remove Gaming
phantom profile save Work '{"name":"Desk","width":1920,"height":1080,"refresh":60,"scale":1,"rotation":"none","primary":false}'
phantom profile activate Work
phantom profile deactivate
phantom profile delete Work
phantom restore
phantom stop
```

Use `--json` on operational commands for a single object with ok or error. Exit 0 indicates success and 1 indicates failure. Run `phantom --help` for syntax. Create and update take a complete specification. Omitted fields default to Gaming, 1920×1080, 60 Hz, scale 1, rotation none, secondary and right of the layout. Rotations are none, left, right and inverted. Supply x and y together. KScreen normalizes the origin, so negative placement is verified relative to another output. CLI changes apply immediately unless create, update or profile activate receives --preview. Use confirm or revert before the deadline. Only one preview may be pending.

**restore, disable-all and profile deactivate release all Phantom streams for this session.** Use remove NAME for per-client cleanup. Stop exits the idle service and discards disabled entries. The service rejects stop while a display is active. A failed request can leave a KWin custom mode definition cached even after stream removal.

## Sunshine and Moonlight

Configure the following as application preparation and undo commands yourself. Use a distinct fixed name per independently managed application. Run Sunshine under the same user and Wayland session, with the installed binary accessible. Use a shell for variable expansion.

```sh
sh -c 'phantom create --name Stream --width "$SUNSHINE_CLIENT_WIDTH" --height "$SUNSHINE_CLIENT_HEIGHT" --refresh "$SUNSHINE_CLIENT_FPS"'
phantom remove Stream
```

[Sunshine's launch code](https://github.com/LizardByte/Sunshine/blob/master/src/process.cpp) provides those variables. Unsupported requests fail the preparation step. For a pretested mode, substitute `phantom profile activate Work` and `phantom remove Desk`. Verify the actual connector name in Sunshine's logs and select it using the installed version's [capture and output settings](https://docs.lizardbyte.dev/projects/sunshine/master/md_docs_2configuration.html). [Sunshine's KWin capture implementation](https://github.com/LizardByte/Sunshine/blob/master/src/platform/linux/kwingrab.cpp) enumerates wl_output names and opens its own screencast. A build with that backend may discover Virtual-Phantom-Stream. If enumeration happens too early, create the profile before Sunshine starts. Portal capture may require interactive selection. A compositor-only screen has no corresponding hardware KMS connector.

Phantom never edits Sunshine settings. It does not count clients or detect disconnections. Undo follows the Sunshine application lifetime. A crash, a shared session or a reconnect may leave a stream active. Check status before cleanup and avoid using one output name for concurrent jobs. Physical display power controls, unattended lock-screen handling, automatic restart recovery and HDR streaming are outside this implementation.

## Tests

Run `sh integration.sh build/phantom` in a session with PipeWire, dbus-run-session and kwin_wayland supporting --virtual. It uses a separate D-Bus session, Wayland socket and temporary configuration. It exercises actual creation, duplicate rejection, readback, rotation, primary selection, negative placement, rollback, concurrent displays, disable/enable, profile persistence across service restart, presentation feedback and cleanup. Allow about 35 seconds including the unattended timeout. No Sunshine, physical hardware or encoder test is included.

See [Architecture and measurement notes](DESIGN.md) for protocol dependencies, limitations and test results.
