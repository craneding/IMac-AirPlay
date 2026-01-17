#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace imac_airplay {

// Forward declarations
class MdnsService;
class RaopServer;
class MirrorServer;
class VideoDecoder;
class AudioDecoder;
class Recorder;
class QualityManager;

/**
 * Quality settings for the AirPlay receiver
 */
struct QualitySettings {
    int maxWidth = 3840;          // Maximum width (4K)
    int maxHeight = 2160;         // Maximum height (4K)
    int maxFps = 60;              // Maximum frame rate
    bool preferHEVC = true;       // Prefer H.265 over H.264
    bool retinaScaling = true;    // Enable Retina scaling
    int videoBitrate = 20000000;  // Max video bitrate (20 Mbps)
    int audioBitrate = 256000;    // Audio bitrate (256 kbps)
};

/**
 * Recording settings
 */
struct RecordingSettings {
    std::string outputPath;       // Output file path
    std::string format = "mp4";   // mp4 or mov
    std::string videoCodec = "h264";  // h264 or prores
    std::string audioCodec = "aac";   // aac or pcm
    bool includeAudio = true;
};

/**
 * Callback types for event notifications
 */
using ConnectionCallback = std::function<void(const std::string& deviceName, const std::string& deviceId)>;
using DisconnectionCallback = std::function<void()>;
using VideoFrameCallback = std::function<void(const uint8_t* data, size_t size, int width, int height)>;
using AudioSampleCallback = std::function<void(const uint8_t* data, size_t size, int sampleRate, int channels)>;
using ErrorCallback = std::function<void(const std::string& error)>;

/**
 * AirPlayServer - Main class for the AirPlay receiver
 * 
 * This class manages all components of the AirPlay receiver including:
 * - Bonjour/mDNS service registration
 * - RAOP (Remote Audio Output Protocol) server
 * - Screen mirroring server
 * - Video and audio decoding
 * - Recording functionality
 */
class AirPlayServer {
public:
    /**
     * Create a new AirPlay server instance
     * @param name The name to advertise via Bonjour (appears on iOS devices)
     */
    explicit AirPlayServer(const std::string& name = "");
    ~AirPlayServer();

    // Non-copyable, non-movable
    AirPlayServer(const AirPlayServer&) = delete;
    AirPlayServer& operator=(const AirPlayServer&) = delete;
    AirPlayServer(AirPlayServer&&) = delete;
    AirPlayServer& operator=(AirPlayServer&&) = delete;

    /**
     * Start the AirPlay server
     * @return true if started successfully
     */
    bool start();

    /**
     * Stop the AirPlay server
     */
    void stop();

    /**
     * Check if server is running
     */
    bool isRunning() const;

    /**
     * Set quality settings
     */
    void setQualitySettings(const QualitySettings& settings);
    QualitySettings getQualitySettings() const;

    /**
     * Set the server name (Bonjour name)
     */
    void setName(const std::string& name);
    std::string getName() const;

    /**
     * Enable/disable microphone sharing
     */
    void setMicrophoneEnabled(bool enabled);
    bool isMicrophoneEnabled() const;

    /**
     * Recording controls
     */
    bool startRecording(const RecordingSettings& settings);
    void stopRecording();
    bool isRecording() const;

    /**
     * Get the current connected device info
     */
    std::string getConnectedDeviceName() const;
    bool isConnected() const;

    // Callbacks
    void setConnectionCallback(ConnectionCallback callback);
    void setDisconnectionCallback(DisconnectionCallback callback);
    void setVideoFrameCallback(VideoFrameCallback callback);
    void setAudioSampleCallback(AudioSampleCallback callback);
    void setErrorCallback(ErrorCallback callback);

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

/**
 * Get version string
 */
std::string getVersion();

/**
 * Initialize GStreamer (call once at startup)
 */
bool initializeGStreamer(int* argc, char*** argv);

} // namespace imac_airplay
