#pragma once

#include <memory>
#include <functional>
#include <cstdint>

namespace imac_airplay {

/**
 * MicStreamer - Captures and streams microphone audio back to iOS device
 * 
 * Uses CoreAudio for low-latency microphone capture on macOS
 */
class MicStreamer {
public:
    MicStreamer();
    ~MicStreamer();

    MicStreamer(const MicStreamer&) = delete;
    MicStreamer& operator=(const MicStreamer&) = delete;

    /**
     * Start capturing microphone audio
     * @return true if started successfully
     */
    bool start();

    /**
     * Stop capturing
     */
    void stop();

    /**
     * Check if capturing
     */
    bool isCapturing() const;

    /**
     * Set audio data callback
     * Called with captured PCM audio data
     */
    using AudioCallback = std::function<void(const uint8_t* data, size_t size,
                                              int sampleRate, int channels)>;
    void setAudioCallback(AudioCallback callback);

    /**
     * Set the target client for streaming
     */
    void setTargetClient(const std::string& clientId);

    /**
     * Set capture sample rate
     */
    void setSampleRate(int sampleRate);
    int getSampleRate() const;

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
