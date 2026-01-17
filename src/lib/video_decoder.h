#pragma once

#include <cstdint>
#include <vector>
#include <functional>
#include <memory>
#include <string>

namespace imac_airplay {

/**
 * Video frame codec type
 */
enum class VideoCodec {
    H264,
    H265
};

/**
 * Information about a received video frame
 */
struct VideoFrameInfo {
    VideoCodec codec = VideoCodec::H264;
    int width = 0;
    int height = 0;
    int64_t pts = 0;          // Presentation timestamp
    int64_t dts = 0;          // Decode timestamp
    bool isKeyframe = false;
};

/**
 * Decoded video frame data
 */
struct DecodedFrame {
    std::vector<uint8_t> data;    // Raw frame data (BGRA format)
    int width = 0;
    int height = 0;
    int stride = 0;               // Bytes per row
    int64_t pts = 0;
};

/**
 * Client information
 */
struct ClientInfo {
    std::string name;
    std::string id;
    std::string model;
    std::string osVersion;
};

/**
 * VideoDecoder - Decodes H.264/H.265 video using GStreamer
 * 
 * Features:
 * - Hardware-accelerated decoding via VideoToolbox on macOS
 * - Fallback to software decoding
 * - Up to 4K resolution support
 */
class VideoDecoder {
public:
    VideoDecoder();
    ~VideoDecoder();

    VideoDecoder(const VideoDecoder&) = delete;
    VideoDecoder& operator=(const VideoDecoder&) = delete;

    /**
     * Initialize the decoder
     * @return true if successful
     */
    bool initialize();

    /**
     * Decode a video frame
     * @param data Encoded frame data
     * @param size Size of encoded data
     * @param info Frame metadata
     * @param output Decoded frame output
     * @return true if frame was decoded successfully
     */
    bool decode(const uint8_t* data, size_t size, 
                const VideoFrameInfo& info, DecodedFrame& output);

    /**
     * Enable/disable hardware acceleration
     */
    void setHardwareAcceleration(bool enabled);
    bool isHardwareAccelerated() const;

    /**
     * Set maximum resolution
     */
    void setMaxResolution(int width, int height);

    /**
     * Get current decoder statistics
     */
    struct Stats {
        uint64_t framesDecoded = 0;
        uint64_t framesDropped = 0;
        double avgDecodeTimeMs = 0;
    };
    Stats getStats() const;

    /**
     * Reset the decoder
     */
    void reset();

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
