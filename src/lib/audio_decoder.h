#pragma once

#include <cstdint>
#include <vector>
#include <functional>
#include <memory>
#include <string>

namespace imac_airplay {

/**
 * Audio codec type
 */
enum class AudioCodec {
    AAC,
    AAC_ELD,
    ALAC,
    PCM
};

/**
 * Information about received audio data
 */
struct AudioSampleInfo {
    AudioCodec codec = AudioCodec::AAC;
    int sampleRate = 44100;
    int channels = 2;
    int bitsPerSample = 16;
    int64_t pts = 0;
};

/**
 * Decoded audio data
 */
struct DecodedAudio {
    std::vector<uint8_t> data;   // PCM audio data
    int sampleRate = 0;
    int channels = 0;
    int bitsPerSample = 0;
    int64_t pts = 0;
};

/**
 * AudioDecoder - Decodes AAC/ALAC audio using GStreamer
 * 
 * Supports:
 * - AAC (most common for AirPlay Mirror)
 * - AAC-ELD (Enhanced Low Delay for voice)
 * - ALAC (Apple Lossless for AirPlay Audio mode)
 * - PCM passthrough
 */
class AudioDecoder {
public:
    AudioDecoder();
    ~AudioDecoder();

    AudioDecoder(const AudioDecoder&) = delete;
    AudioDecoder& operator=(const AudioDecoder&) = delete;

    /**
     * Initialize the decoder
     * @return true if successful
     */
    bool initialize();

    /**
     * Decode audio samples
     * @param data Encoded audio data
     * @param size Size of encoded data
     * @param info Audio metadata
     * @param output Decoded audio output
     * @return true if audio was decoded successfully
     */
    bool decode(const uint8_t* data, size_t size,
                const AudioSampleInfo& info, DecodedAudio& output);

    /**
     * Set the output sample rate (for resampling)
     */
    void setOutputSampleRate(int sampleRate);
    int getOutputSampleRate() const;

    /**
     * Get decoder statistics
     */
    struct Stats {
        uint64_t samplesDecoded = 0;
        uint64_t samplesDropped = 0;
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
