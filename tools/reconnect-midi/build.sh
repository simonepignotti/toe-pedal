#!/bin/sh
# Builds "Reconnect MIDI.app" into build/ here. Needs Apple's command line tools (xcode-select --install).
set -e
cd "$(dirname "$0")"
app="build/Reconnect MIDI.app"
rm -rf "$app"
mkdir -p "$app/Contents/MacOS"
cp Info.plist "$app/Contents/"
swiftc -O -module-cache-path build/cache -target "$(uname -m)-apple-macos13.0" main.swift -o "$app/Contents/MacOS/reconnect-midi"
codesign --force --sign - "$app"
echo "built $PWD/$app"
