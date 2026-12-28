#!/bin/bash
# Compila y arma la app: ./build.sh
set -euo pipefail
cd "$(dirname "$0")"
name=$(awk -F'"' '/^pub const NAME/{print $2}' state.blood)
id=$(awk -F'"' '/^pub const APP_ID/{print $2}' state.blood)
app="build/$name.app"
version=$(awk -F'"' '/version: /{print $2; exit}' package.blood)
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
blood build limpia_blood.main -o "$app/Contents/MacOS/$name" --release
cp Akaname.icns "$app/Contents/Resources/"
cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key><string>$id</string>
    <key>CFBundleName</key><string>$name</string>
    <key>CFBundleExecutable</key><string>$name</string>
    <key>CFBundleIconFile</key><string>Akaname</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>$version</string>
    <key>CFBundleVersion</key><string>$version</string>
    <key>CFBundleDevelopmentRegion</key><string>es</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>NSDesktopFolderUsageDescription</key><string>Para medir cuánto ocupa tu Escritorio.</string>
    <key>NSDocumentsFolderUsageDescription</key><string>Para medir cuánto ocupan tus Documentos.</string>
    <key>NSDownloadsFolderUsageDescription</key><string>Para medir tus Descargas y encontrar instaladores que ya usaste.</string>
    <key>NSRemovableVolumesUsageDescription</key><string>Para medir los discos que conectes.</string>
</dict>
</plist>
PLIST
# macOS ata los permisos a la firma. Con la temporal, cada compilación los pierde; con un certificado propio, duran.
signer=$(security find-identity -v -p codesigning | awk '/Apple Development|Developer ID Application/{print $2; exit}')
[ -n "$signer" ] || echo "Sin certificado: macOS volverá a pedir los permisos en cada compilación." >&2
codesign --force --sign "${signer:--}" "$app"
echo "$PWD/$app"
