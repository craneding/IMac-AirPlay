/**
 * iMac-AirPlay - AirPlay Receiver for macOS
 * 
 * Command-line interface for the AirPlay receiver.
 * 
 * Usage: imac-airplay [options]
 */

#include "airplay_server.h"

#include <iostream>
#include <string>
#include <csignal>
#include <getopt.h>
#include <unistd.h>

using namespace imac_airplay;

// Global server instance for signal handling
static AirPlayServer* g_server = nullptr;

void signalHandler(int signal) {
    std::cout << "\n📴 Stopping AirPlay server..." << std::endl;
    if (g_server) {
        g_server->stop();
    }
}

void printUsage(const char* programName) {
    std::cout << "iMac-AirPlay - AirPlay Receiver for macOS\n";
    std::cout << "Version: " << getVersion() << "\n\n";
    std::cout << "Usage: " << programName << " [options]\n\n";
    std::cout << "Options:\n";
    std::cout << "  -n, --name <name>       Set the AirPlay device name (default: hostname)\n";
    std::cout << "  -r, --resolution <res>  Max resolution: 1080p, 1440p, 4k (default: 4k)\n";
    std::cout << "  -f, --fps <fps>         Max frame rate: 30, 60 (default: 60)\n";
    std::cout << "  -m, --mic               Enable microphone sharing\n";
    std::cout << "  -R, --record <path>     Record to file\n";
    std::cout << "  -h, --help              Show this help message\n";
    std::cout << "\nExamples:\n";
    std::cout << "  " << programName << " -n \"My Mac\"\n";
    std::cout << "  " << programName << " -r 1080p -f 30\n";
    std::cout << "  " << programName << " -m -R ~/Desktop/recording.mp4\n";
}

int main(int argc, char* argv[]) {
    // Initialize GStreamer
    if (!initializeGStreamer(&argc, &argv)) {
        std::cerr << "❌ Failed to initialize GStreamer" << std::endl;
        return 1;
    }

    // Default settings
    std::string name;
    QualitySettings quality;
    quality.maxWidth = 3840;
    quality.maxHeight = 2160;
    quality.maxFps = 60;
    quality.preferHEVC = true;

    bool enableMic = false;
    std::string recordPath;

    // Parse command line options
    static struct option longOptions[] = {
        {"name", required_argument, nullptr, 'n'},
        {"resolution", required_argument, nullptr, 'r'},
        {"fps", required_argument, nullptr, 'f'},
        {"mic", no_argument, nullptr, 'm'},
        {"record", required_argument, nullptr, 'R'},
        {"help", no_argument, nullptr, 'h'},
        {nullptr, 0, nullptr, 0}
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "n:r:f:mR:h", longOptions, nullptr)) != -1) {
        switch (opt) {
            case 'n':
                name = optarg;
                break;
            case 'r':
                if (std::string(optarg) == "1080p") {
                    quality.maxWidth = 1920;
                    quality.maxHeight = 1080;
                } else if (std::string(optarg) == "1440p") {
                    quality.maxWidth = 2560;
                    quality.maxHeight = 1440;
                } else if (std::string(optarg) == "4k") {
                    quality.maxWidth = 3840;
                    quality.maxHeight = 2160;
                } else {
                    std::cerr << "Invalid resolution: " << optarg << std::endl;
                    return 1;
                }
                break;
            case 'f':
                quality.maxFps = std::stoi(optarg);
                if (quality.maxFps != 30 && quality.maxFps != 60) {
                    std::cerr << "Invalid FPS: " << optarg << " (use 30 or 60)" << std::endl;
                    return 1;
                }
                break;
            case 'm':
                enableMic = true;
                break;
            case 'R':
                recordPath = optarg;
                break;
            case 'h':
                printUsage(argv[0]);
                return 0;
            default:
                printUsage(argv[0]);
                return 1;
        }
    }

    // Get hostname if no name specified
    if (name.empty()) {
        char hostname[256];
        if (gethostname(hostname, sizeof(hostname)) == 0) {
            name = hostname;
        } else {
            name = "iMac-AirPlay";
        }
    }

    std::cout << "🖥️  iMac-AirPlay v" << getVersion() << std::endl;
    std::cout << "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━" << std::endl;

    // Create server
    AirPlayServer server(name);
    g_server = &server;

    // Configure settings
    server.setQualitySettings(quality);
    server.setMicrophoneEnabled(enableMic);

    // Set up callbacks
    server.setConnectionCallback([](const std::string& deviceName, const std::string& deviceId) {
        std::cout << "📱 Connected: " << deviceName << " (" << deviceId << ")" << std::endl;
    });

    server.setDisconnectionCallback([]() {
        std::cout << "📴 Disconnected" << std::endl;
    });

    server.setErrorCallback([](const std::string& error) {
        std::cerr << "❌ Error: " << error << std::endl;
    });

    // Set up signal handling
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    // Start server
    if (!server.start()) {
        std::cerr << "❌ Failed to start AirPlay server" << std::endl;
        return 1;
    }

    std::cout << "📡 AirPlay server started" << std::endl;
    std::cout << "   Name: " << name << std::endl;
    std::cout << "   Resolution: " << quality.maxWidth << "x" << quality.maxHeight << std::endl;
    std::cout << "   FPS: " << quality.maxFps << std::endl;
    std::cout << "   Microphone: " << (enableMic ? "Enabled" : "Disabled") << std::endl;
    std::cout << std::endl;
    std::cout << "📲 Open Control Center on your iOS device to connect" << std::endl;
    std::cout << "   Press Ctrl+C to stop" << std::endl;
    std::cout << std::endl;

    // Start recording if requested
    if (!recordPath.empty()) {
        RecordingSettings recordSettings;
        recordSettings.outputPath = recordPath;
        
        // Determine format from extension
        if (recordPath.find(".mov") != std::string::npos) {
            recordSettings.format = "mov";
        } else {
            recordSettings.format = "mp4";
        }

        if (server.startRecording(recordSettings)) {
            std::cout << "🔴 Recording to: " << recordPath << std::endl;
        } else {
            std::cerr << "⚠️  Failed to start recording" << std::endl;
        }
    }

    // Main loop
    while (server.isRunning()) {
        sleep(1);

        // Print status periodically if connected
        static int statusCounter = 0;
        if (server.isConnected() && ++statusCounter >= 10) {
            statusCounter = 0;
            if (server.isRecording()) {
                std::cout << "🔴 Recording... " << std::endl;
            }
        }
    }

    std::cout << "👋 Server stopped" << std::endl;
    g_server = nullptr;

    return 0;
}
