#!/bin/bash
# iMac-AirPlay Dependency Installer
# This script installs all required dependencies for building iMac-AirPlay

set -e

echo "🚀 iMac-AirPlay Dependency Installer"
echo "====================================="

# Check for Homebrew
if ! command -v brew &> /dev/null; then
    echo "❌ Homebrew not found. Installing..."
    /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
else
    echo "✅ Homebrew found"
fi

# Install required dependencies
echo ""
echo "📦 Installing dependencies..."

# Build tools
brew install cmake pkg-config

# Core libraries
brew install openssl@3
brew install libplist
brew install gstreamer

# Additional GStreamer plugins for full functionality
brew install gst-plugins-base
brew install gst-plugins-good
brew install gst-plugins-bad
brew install gst-libav

echo ""
echo "✅ All dependencies installed successfully!"
echo ""
echo "📋 Installed packages:"
echo "   - cmake (build system)"
echo "   - pkg-config (library discovery)"
echo "   - openssl@3 (encryption)"
echo "   - libplist (Apple plist parsing)"
echo "   - gstreamer (multimedia framework)"
echo "   - gst-plugins-* (media codecs)"
echo ""
echo "🎉 Ready to build iMac-AirPlay!"
