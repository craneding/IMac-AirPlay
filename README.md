# iMac-AirPlay

🖥️ **Turn your Mac into an AirPlay Receiver**

A high-quality, open-source AirPlay receiver for macOS that supports screen mirroring, audio streaming, microphone sharing, and recording.

## Features

- 📱 **Screen Mirroring**: Mirror your iPhone, iPad, or Mac screen
- 🔊 **Audio Streaming**: High-quality audio with AAC and ALAC support
- 🎤 **Microphone Sharing**: Use your Mac's microphone on iOS devices
- 🎬 **Recording**: Record mirrored content to video files
- 🖼️ **4K/Retina Support**: Crystal clear high-resolution display
- ⚡ **Low Latency**: Optimized for minimal delay

## Requirements

- macOS 10.15 (Catalina) or later
- Xcode Command Line Tools
- Homebrew

## Quick Start

### 1. Install Dependencies

```bash
# Make the installer executable
chmod +x scripts/install_deps.sh

# Run the installer
./scripts/install_deps.sh
```

### 2. Build

```bash
mkdir build && cd build
cmake ..
make -j$(sysctl -n hw.ncpu)
```

### 3. Run

```bash
./imac-airplay
```

Your Mac will now appear as an AirPlay receiver on your iOS devices!

## Usage

```
imac-airplay [options]

Options:
  -n, --name <name>     Set the AirPlay device name (default: hostname)
  -r, --resolution      Maximum resolution: 1080p, 1440p, 4k (default: 4k)
  -f, --fps <fps>       Maximum frame rate: 30, 60 (default: 60)
  -a, --audio <device>  Audio output device
  -m, --mic             Enable microphone sharing
  -R, --record <path>   Record to file
  -h, --help            Show this help message
```

## Building the macOS App

For the native macOS application with GUI:

```bash
cd IMacAirPlay
xcodebuild -scheme IMacAirPlay -configuration Release
```

## Architecture

```
┌─────────────────────────────────────────────────────────┐
│                    iOS/macOS Client                      │
└─────────────────────────┬───────────────────────────────┘
                          │ AirPlay Protocol
                          ▼
┌─────────────────────────────────────────────────────────┐
│                    iMac-AirPlay                          │
│  ┌──────────────┐  ┌──────────────┐  ┌──────────────┐   │
│  │   Bonjour    │  │    RTSP      │  │   Crypto     │   │
│  │   Service    │  │   Server     │  │  (AES/Ed25519)│  │
│  └──────────────┘  └──────────────┘  └──────────────┘   │
│  ┌──────────────┐  ┌──────────────┐  ┌──────────────┐   │
│  │   Video      │  │   Audio      │  │  Recorder    │   │
│  │  (H.264/5)   │  │ (AAC/ALAC)   │  │  (MP4/MOV)   │   │
│  └──────────────┘  └──────────────┘  └──────────────┘   │
│  ┌─────────────────────────────────────────────────────┐│
│  │              GStreamer Pipeline                      ││
│  └─────────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────┘
```

## License

GPLv3 - See [LICENSE](LICENSE) for details.

## Acknowledgments

This project builds upon the excellent work of:
- [UxPlay](https://github.com/FDH2/UxPlay)
- [RPiPlay](https://github.com/FD-/RPiPlay)
- [shairplay](https://github.com/juhovh/shairplay)

## Contributing

Contributions are welcome! Please read our contributing guidelines before submitting PRs.
