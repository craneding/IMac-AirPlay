#pragma once

#include "video_decoder.h"
#include "audio_decoder.h"
#include <string>
#include <memory>

namespace imac_airplay {

/**
 * Recorder - Records mirrored content to video files
 * 
 * Supports:
 * - MP4 (H.264 + AAC)
 * - MOV (ProRes + PCM)
 */
class Recorder {
public:
    Recorder();
    ~Recorder();

    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    struct Settings {
        std::string outputPath;
        std::string format = "mp4";      // "mp4" or "mov"
        std::string videoCodec = "h264"; // "h264" or "prores"
        std::string audioCodec = "aac";  // "aac" or "pcm"
        int videoBitrate = 10000000;     // 10 Mbps
        int audioBitrate = 256000;       // 256 kbps
        bool includeAudio = true;
    };

    /**
     * Start recording
     * @param settings Recording settings
     * @return true if started successfully
     */
    bool start(const Settings& settings);

    /**
     * Stop recording
     */
    void stop();

    /**
     * Check if recording
     */
    bool isRecording() const;

    /**
     * Write a video frame
     */
    void writeVideoFrame(const DecodedFrame& frame);

    /**
     * Write audio samples
     */
    void writeAudioSample(const DecodedAudio& audio);

    /**
     * Get current recording duration in seconds
     */
    double getDuration() const;

    /**
     * Get current file size in bytes
     */
    size_t getFileSize() const;

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
