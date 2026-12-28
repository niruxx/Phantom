#!/bin/sh
# Always create an isolated compositor and configuration before testing.
set -eu
p=$(realpath "${1:-build/phantom}")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export XDG_CONFIG_HOME="$tmp/config" XDG_DATA_HOME="$tmp/data" QT_QPA_PLATFORM=wayland
export WAYLAND_DISPLAY=phantom-test-$$
mkdir -p "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"
dbus-run-session -- sh -eu -c '
p=$1
kwin_wayland --virtual --no-lockscreen --socket "$WAYLAND_DISPLAY" >"$XDG_CONFIG_HOME/kwin.log" 2>&1 &
pid=$!
trap "kill $pid" EXIT
sleep 1
kill -0 $pid
"$p" list | grep Virtual-0
if "$p" remove Virtual-0; then exit 1; fi
if "$p" create --width 0; then exit 1; fi
"$p" create --name First --scale 1.25
if "$p" create --name First; then exit 1; fi
"$p" update --name First --width 1280 --height 720 --rotation left --primary --x -720 --y 0 --preview
"$p" revert
"$p" list | grep "First.*1920.*1080"
"$p" create --name Second --preview
"$p" confirm
"$p" disable Second
"$p" enable Second
"$p" remove Second
"$p" restore
"$p" profile save Work "{\"name\":\"Work\",\"width\":1280,\"height\":720,\"scale\":1,\"rotation\":\"none\",\"refresh\":60,\"primary\":false}"
"$p" stop
sleep 0.3
"$p" profile activate Work
"$p" status --json | grep -q "\"managed\":\"Work\""
"$p" measure Virtual-Phantom-Work | grep -q presentedHz
"$p" profile deactivate
# Supply the same per-process environment as Sunshine preparation commands.
export SUNSHINE_APP_ID=123 SUNSHINE_CLIENT_NAME=Handheld SUNSHINE_CLIENT_WIDTH=1280
export SUNSHINE_CLIENT_HEIGHT=800 SUNSHINE_CLIENT_FPS=60 SUNSHINE_CLIENT_HDR=false
"$p" create --name Manual
"$p" stream stop Manual
"$p" list | grep Manual
if "$p" stream start Manual; then exit 1; fi
if SUNSHINE_CLIENT_HDR=true "$p" stream start Deck; then exit 1; fi
"$p" stream start Deck --primary | grep "1280.*800"
if SUNSHINE_CLIENT_NAME=TV "$p" stream stop Deck; then exit 1; fi
if SUNSHINE_APP_ID=99 "$p" stream stop Deck; then exit 1; fi
SUNSHINE_CLIENT_NAME=TV "$p" stream start Sofa --profile Work | grep "1280.*720"
"$p" stream stop Deck
"$p" stream stop Deck
"$p" list | grep "Sofa.*Sunshine"
"$p" list | grep Manual
"$p" create --name Preview --preview
SUNSHINE_CLIENT_NAME=TV "$p" stream stop Sofa --json | grep deferred
"$p" revert
if "$p" list | grep Sofa; then exit 1; fi
"$p" remove Manual
SUNSHINE_CLIENT_WIDTH=1920 SUNSHINE_CLIENT_HEIGHT=1080 SUNSHINE_CLIENT_FPS=144 "$p" stream start Fast --allow-rounded-hz --json | grep Virtual-Phantom-Fast
"$p" stream stop Fast
"$p" profile delete Work
"$p" create --name Rate --refresh 144
"$p" status --json | grep "requestedHz..144"
"$p" disable Rate
"$p" enable Rate
"$p" remove Rate
"$p" create --name Timeout --preview
sleep 21
if "$p" list | grep Timeout; then exit 1; fi
"$p" list | grep Virtual-0
' sh "$p"
