#pragma once

#include "video_decoder.h"
#include "audio_decoder.h"
#include <string>
#include <functional>
#include <memory>
#include <cstdint>

namespace imac_airplay {

/**
 * Callbacks for mirror server events
 */
using VideoCallback = std::function<void(const uint8_t* data, size_t size, const VideoFrameInfo& info)>;
using AudioCallback = std::function<void(const uint8_t* data, size_t size, const AudioSampleInfo& info)>;
using MirrorConnectionCallback = std::function<void(const ClientInfo& client)>;
using MirrorDisconnectionCallback = std::function<void()>;

/**
 * MirrorServer - AirPlay screen mirroring server
 * 
 * Handles:
 * - RTSP session setup for mirroring
 * - FairPlay authentication
 * - Video stream reception (H.264/H.265 over RTP)
 * - Audio stream reception (AAC over RTP)
 */
class MirrorServer {
public:
    MirrorServer();
    ~MirrorServer();

    MirrorServer(const MirrorServer&) = delete;
    MirrorServer& operator=(const MirrorServer&) = delete;

    /**
     * Start the mirror server
     * @param port Base port for RTSP server
     * @return true if started successfully
     */
    bool start(int port);

    /**
     * Stop the mirror server
     */
    void stop();

    /**
     * Check if server is running
     */
    bool isRunning() const;

    /**
     * Check if a client is connected
     */
    bool isConnected() const;

    /**
     * Get connected client info
     */
    ClientInfo getClientInfo() const;

    /**
     * Set video frame callback
     */
    void setVideoCallback(VideoCallback callback);

    /**
     * Set audio sample callback
     */
    void setAudioCallback(AudioCallback callback);

    /**
     * Set connection callback
     */
    void setConnectionCallback(MirrorConnectionCallback callback);

    /**
     * Set disconnection callback
     */
    void setDisconnectionCallback(MirrorDisconnectionCallback callback);

    /**
     * Set maximum resolution
     */
    void setMaxResolution(int width, int height);

    /**
     * Enable/disable HEVC (H.265) support
     */
    void setHEVCEnabled(bool enabled);

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
