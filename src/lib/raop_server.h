#pragma once

#include <string>
#include <functional>
#include <memory>
#include <cstdint>

namespace imac_airplay {

/**
 * RaopServer - Remote Audio Output Protocol server
 * 
 * Handles AirPlay Audio-only streaming (not mirror mode):
 * - ALAC (Apple Lossless) audio
 * - AAC audio
 * - Metadata and cover art
 */
class RaopServer {
public:
    RaopServer();
    ~RaopServer();

    RaopServer(const RaopServer&) = delete;
    RaopServer& operator=(const RaopServer&) = delete;

    /**
     * Start the RAOP server
     * @param port Port to listen on
     * @return true if started successfully
     */
    bool start(int port);

    /**
     * Stop the RAOP server
     */
    void stop();

    /**
     * Check if server is running
     */
    bool isRunning() const;

    /**
     * Set audio data callback
     */
    using AudioDataCallback = std::function<void(const uint8_t* data, size_t size, 
                                                  int sampleRate, int channels)>;
    void setAudioCallback(AudioDataCallback callback);

    /**
     * Set metadata callback (title, artist, album)
     */
    using MetadataCallback = std::function<void(const std::string& title,
                                                 const std::string& artist,
                                                 const std::string& album)>;
    void setMetadataCallback(MetadataCallback callback);

    /**
     * Set cover art callback
     */
    using CoverArtCallback = std::function<void(const uint8_t* data, size_t size,
                                                 const std::string& mimeType)>;
    void setCoverArtCallback(CoverArtCallback callback);

    /**
     * Set volume (0.0 to 1.0)
     */
    void setVolume(float volume);
    float getVolume() const;

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
