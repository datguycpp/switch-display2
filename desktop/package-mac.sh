#!/bin/sh
set -eu
cd "$(dirname "$0")"
cargo build --release --locked
app="../build/Switch Display.app"
mkdir -p "$app/Contents/MacOS"
cp target/release/switch-display "$app/Contents/MacOS/"
swiftc -parse-as-library -O ../host/SystemAudio.swift -o "$app/Contents/MacOS/SystemAudio"
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleName</key><string>Switch Display</string>
<key>CFBundleIdentifier</key><string>com.datguycpp.switch-display</string>
<key>CFBundleExecutable</key><string>switch-display</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>0.5.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>NSHighResolutionCapable</key><true/>
<key>NSAudioCaptureUsageDescription</key><string>Stream system sound to the connected Switch when audio is enabled.</string>
</dict></plist>
PLIST
codesign --force --sign - "$app/Contents/MacOS/SystemAudio"
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"
ditto -c -k --keepParent "$app" ../build/Switch-Display-Mac.zip
