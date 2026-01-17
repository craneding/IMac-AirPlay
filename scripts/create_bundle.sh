#!/bin/bash
# Create a portable macOS application bundle
# This bundles all dependencies so it can run on other Macs

set -e

APP_NAME="iMac-AirPlay"
APP_DIR="${APP_NAME}.app"
CONTENTS="${APP_DIR}/Contents"
MACOS="${CONTENTS}/MacOS"
FRAMEWORKS="${CONTENTS}/Frameworks"
RESOURCES="${CONTENTS}/Resources"

EXE_PATH="./build/imac-airplay"

echo "📦 Creating ${APP_NAME}.app bundle..."

# Create directory structure
rm -rf "${APP_DIR}"
mkdir -p "${MACOS}" "${FRAMEWORKS}" "${RESOURCES}"

# Copy executable
cp "${EXE_PATH}" "${MACOS}/${APP_NAME}"

# Create Info.plist
cat > "${CONTENTS}/Info.plist" << EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key>
    <string>${APP_NAME}</string>
    <key>CFBundleIdentifier</key>
    <string>com.imac-airplay.app</string>
    <key>CFBundleName</key>
    <string>${APP_NAME}</string>
    <key>CFBundleVersion</key>
    <string>1.0.0</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>LSMinimumSystemVersion</key>
    <string>10.15</string>
    <key>NSHighResolutionCapable</key>
    <true/>
</dict>
</plist>
EOF

# Function to copy a dylib and fix its path
copy_dylib() {
    local lib_path="$1"
    local lib_name=$(basename "$lib_path")
    
    if [ -f "$lib_path" ] && [ ! -f "${FRAMEWORKS}/${lib_name}" ]; then
        echo "  Copying: ${lib_name}"
        cp "$lib_path" "${FRAMEWORKS}/"
        chmod 755 "${FRAMEWORKS}/${lib_name}"
    fi
}

# Function to fix library paths in a binary
fix_paths() {
    local binary="$1"
    
    # Get all linked libraries
    otool -L "$binary" | grep -E "^\s+/usr/local" | awk '{print $1}' | while read lib_path; do
        local lib_name=$(basename "$lib_path")
        
        # Copy the library
        copy_dylib "$lib_path"
        
        # Fix the path in the binary
        install_name_tool -change "$lib_path" "@executable_path/../Frameworks/${lib_name}" "$binary" 2>/dev/null || true
    done
}

echo "📚 Copying libraries..."
fix_paths "${MACOS}/${APP_NAME}"

# Also fix paths in the copied libraries (they may reference each other)
echo "🔧 Fixing library cross-references..."
for lib in "${FRAMEWORKS}"/*.dylib; do
    if [ -f "$lib" ]; then
        fix_paths "$lib"
        
        # Fix the library's own ID
        lib_name=$(basename "$lib")
        install_name_tool -id "@executable_path/../Frameworks/${lib_name}" "$lib" 2>/dev/null || true
    fi
done

# Run fix_paths again for nested dependencies
for lib in "${FRAMEWORKS}"/*.dylib; do
    if [ -f "$lib" ]; then
        fix_paths "$lib"
    fi
done

# One more pass for deeply nested dependencies
for lib in "${FRAMEWORKS}"/*.dylib; do
    if [ -f "$lib" ]; then
        fix_paths "$lib"
    fi
done

# Create a simple launcher script
cat > "${MACOS}/launcher.sh" << 'EOF'
#!/bin/bash
DIR="$(cd "$(dirname "$0")" && pwd)"
export DYLD_LIBRARY_PATH="${DIR}/../Frameworks:${DYLD_LIBRARY_PATH}"
export GST_PLUGIN_PATH="${DIR}/../Frameworks/gstreamer-1.0"
exec "${DIR}/iMac-AirPlay" "$@"
EOF
chmod +x "${MACOS}/launcher.sh"

echo ""
echo "✅ Created ${APP_DIR}"
echo ""
echo "📊 Bundle size:"
du -sh "${APP_DIR}"
echo ""
echo "🚀 To run on any Mac:"
echo "   ./${APP_DIR}/Contents/MacOS/launcher.sh"

# Verify the bundle
echo ""
echo "📋 Verifying dependencies..."
otool -L "${MACOS}/${APP_NAME}" | head -10
