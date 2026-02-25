#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT_DIR"

APP_NAME="Civilization"
APP_DIR="$ROOT_DIR/${APP_NAME}.app"
BIN="$ROOT_DIR/civilization"

make

rm -rf "$APP_DIR"
mkdir -p "$APP_DIR/Contents/MacOS"
mkdir -p "$APP_DIR/Contents/Resources"

cat > "$APP_DIR/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>${APP_NAME}</string>
  <key>CFBundleDisplayName</key><string>${APP_NAME}</string>
  <key>CFBundleIdentifier</key><string>com.civilization.game</string>
  <key>CFBundleVersion</key><string>1.0.0</string>
  <key>CFBundleShortVersionString</key><string>1.0.0</string>
  <key>CFBundleExecutable</key><string>civilization</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>LSMinimumSystemVersion</key><string>12.0</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST

cp "$BIN" "$APP_DIR/Contents/MacOS/civilization"
chmod +x "$APP_DIR/Contents/MacOS/civilization"

# Optional seed DB: copied into app resources, first launch imports it into AppData dir if no save exists.
if [[ -f "$ROOT_DIR/civilization.db" ]]; then
  cp "$ROOT_DIR/civilization.db" "$APP_DIR/Contents/Resources/civilization_seed.db"
fi

# Avoid pulling optional plugins that can introduce unresolved deps (e.g. QtPdf).
macdeployqt "$APP_DIR" -always-overwrite -no-plugins

QT_PLUGINS_DIR="$(qtpaths --query QT_INSTALL_PLUGINS)"
mkdir -p "$APP_DIR/Contents/PlugIns/platforms"
cp "$QT_PLUGINS_DIR/platforms/libqcocoa.dylib" "$APP_DIR/Contents/PlugIns/platforms/"

# Optional but useful on macOS for native style.
mkdir -p "$APP_DIR/Contents/PlugIns/styles"
if [[ -f "$QT_PLUGINS_DIR/styles/libqmacstyle.dylib" ]]; then
  cp "$QT_PLUGINS_DIR/styles/libqmacstyle.dylib" "$APP_DIR/Contents/PlugIns/styles/"
fi

cat > "$APP_DIR/Contents/Resources/qt.conf" <<QTCONF
[Paths]
Plugins = PlugIns
QTCONF

echo "Signing app bundle..."
/usr/bin/codesign --force --deep --sign - --timestamp=none "$APP_DIR"

echo "Verifying signature..."
/usr/bin/codesign --verify --deep --strict --verbose=2 "$APP_DIR"

echo "Packaged: $APP_DIR"
echo "Database runtime path: ~/Library/Application Support/Civilization/civilization.db"
