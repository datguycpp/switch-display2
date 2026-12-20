#!/bin/sh
set -eu
cd "$(dirname "$0")"
sh build-ffmpeg.sh
cargo build --release --locked
app="../build/Switch Display.app"
mkdir -p "$app/Contents/MacOS"
cp target/release/switch-display "$app/Contents/MacOS/"
swiftc -parse-as-library -O ../host/SystemAudio.swift -o "$app/Contents/MacOS/SystemAudio"
media=../build/media
ffmpeg="$app/Contents/MacOS/ffmpeg"
cp "$media/out-$(uname -m)/ffmpeg" "$ffmpeg"
# Reject accidental references to the build machine or Homebrew.
otool -L "$ffmpeg" | awk 'NR > 1 && $1 !~ /^\/(usr\/lib|System\/Library)\// { print "Unexpected dependency", $1; exit 1 }'
check_feature() {
    "$ffmpeg" -hide_banner "$1" 2>&1 | grep -qw "$2" || { echo "Missing $2"; exit 1; }
}
check_feature -devices avfoundation
check_feature -encoders h264_videotoolbox
check_feature -encoders mjpeg
check_feature -muxers mpjpeg
check_feature -bsfs h264_metadata
check_feature -filters aevalsrc
check_feature -filters testsrc2
resources="$app/Contents/Resources/FFmpeg"
mkdir -p "$resources"
cp "$media/ffmpeg-9.1/COPYING.LGPLv2.1" "$media/ffmpeg-9.1/LICENSE.md" \
   "$media/ffmpeg-9.1.tar.xz" build-ffmpeg.sh "$resources/"
echo 'FFmpeg 9.1, Copyright the FFmpeg developers, https://ffmpeg.org/.
This standalone program is licensed under LGPL 2.1 or later. The original
source archive, license and build script are included in this folder.' > "$resources/NOTICE.txt"
codesign --force --sign - "$ffmpeg"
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

# Keep the disk image staging directory separate from other build artifacts.
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
ditto "$app" "$stage/Switch Display.app"
ln -s /Applications "$stage/Applications"
version=$(plutil -extract CFBundleShortVersionString raw "$app/Contents/Info.plist")
arch=$(lipo -archs "$app/Contents/MacOS/switch-display" | tr ' ' '-')
image="../build/SwitchDisplay-$version-macOS-$arch.dmg"
hdiutil create -ov -fs HFS+ -format UDZO -volname "Switch Display" \
    -srcfolder "$stage" "$image"
hdiutil verify "$image"
