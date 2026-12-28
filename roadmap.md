# Phantom Roadmap

This roadmap lists planned features, open decisions, verification and technical debt. Items are in suggested
order within each section. Nothing here is a promise, and items marked **Investigate** may turn out not to be
possible with KWin's private screencast protocol.

Development happens on `main`, which uses Qt Widgets. The Qt Quick rebuild in `ui-redesign` is not being continued.

## Next: reliability

- **Restore displays after a crash or login.** The service keeps active displays in memory, so they are lost when
  it stops. Save them to disk, offer to recreate them, and add an opt-in to start with the Plasma session. Never
  restore a layout that did not survive its preview.
- **Clean up after streams.** Release a Sunshine display when its session is gone and the undo command never ran,
  after a grace period that allows a reconnect. Displays the user created must never be touched.
- **Safety shortcut.** A global shortcut that restores the desktop when the main screen is unreachable.
- **Handle monitor changes.** Keep virtual displays placed sensibly when a monitor is plugged in, unplugged or
  wakes from sleep. The service currently leaves the new layout to KWin.
- **Clear notifications.** Tell the user when a display is created, lost or restored while the window is closed.

## Then: everyday use

- **Layout profiles.** Save several virtual displays, their placement and the primary choice as one profile, such as
  Desk or Couch. Existing single-display profiles must keep working.
- **Global shortcuts and KRunner.** Toggle a display or switch profile without opening the window.
- **Plasma widget.** Show active displays and switch profiles from the panel.
- **Device presets.** Ready-made sizes for common tablets, handhelds, phones and TVs, plus the user's own.
- **Import and export.** Share profiles as a file. Validate everything on import.
- **Move windows.** Send a chosen window to a virtual display, and bring its windows back before it is removed.
- **Undo.** Return to the previous layout after a change was confirmed.

## Streaming

- **Privacy mode.** Turn physical screens off while streaming. This needs a tested way to bring them back after a
  crash, a lost connection or a sleep cycle, so it depends on the reliability work above.
- **Guided Sunshine setup.** Detect Sunshine, show whether it sees the display, and explain common failures.
  Changes to its configuration stay opt-in, with a backup.
- **Fallback modes.** Let a stream choose the closest working resolution or rate instead of failing to start.
- **Session view.** Show the running app, requested and actual mode, and how long the stream has been active.
- **Tablet as a second screen.** Document and test receivers beyond Moonlight, such as KRDP or KRFB.

## Display features

- **Live previews.** Show each display's contents in the layout view, only while the window is visible.
- **Snap and align tools.** Center, match edges and reorder displays from the keyboard as well as the pointer.
- **Mirror a display.** Copy a physical screen to a virtual one, with scaling.
- **HDR and wide color.** *Investigate.* KWin reported the virtual output as incapable of both. See DESIGN.md.
- **Variable refresh rate.** *Investigate.* Virtual outputs use a fixed synthetic refresh.

## Diagnostics

- **Health check.** One page that tests the protocol, KScreen, PipeWire and permissions, with a fix for each failure.
- **Compare measurements.** Keep past presentation tests and plot frame pacing between runs.
- **Report bundle.** Export versions, state and logs with display names and paths removed.

## Decisions to make

- **License.** The repository has none, so others cannot clearly reuse or package Phantom. This blocks the AUR and
  distribution packages.
- **Private protocol.** Decide which KWin versions are supported and how Phantom reports one it does not know.

## Verification

- Test real Sunshine and Moonlight sessions, including reconnects, crashes and two clients.
- Test display creation and rollback on hardware with several monitors and mixed scaling.
- Test locking, sleep, user switching and logout with active displays.
- Check dragging, edge resizing and animations with different window button layouts.
- Check screen readers, keyboard-only use and high-contrast color schemes.
- Measure idle and streaming CPU, GPU and memory use.

## Technical debt

- Move the interface tests used during development into the repository. They cover opening, page changes, scaling,
  animations off and a clean exit.
- Run the unit, interface and integration tests in CI on every push.
- Split `ui.cpp` into one file per page.
- Replace `kscreen-doctor` calls with the KScreen library, so changes do not depend on a command's output format.
- Remove custom modes that Phantom added to KWin, once they can be identified safely.
- Update DESIGN.md for the 0.25 Hz rounding, the blended title bar and the animation system.

## Distribution and translations

- Build and publish release packages from CI, with signatures.
- Publish to the AUR, then add Fedora and openSUSE packages.
- Add AppStream metadata and screenshots so Phantom appears properly in Discover.
- Make the interface translatable, starting with Spanish.
