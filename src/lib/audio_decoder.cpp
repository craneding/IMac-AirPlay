#include "audio_decoder.h"

#include <gst/gst.h>
#include <gst/app/gstappsrc.h>
#include <gst/app/gstappsink.h>
#include <gst/audio/audio.h>

#include <mutex>
#include <atomic>

namespace imac_airplay {

class AudioDecoder::Impl {
public:
    Impl() : pipeline_(nullptr), appsrc_(nullptr), appsink_(nullptr),
             running_(false), outputSampleRate_(48000) {
    }

    ~Impl() {
        cleanup();
    }

    bool initialize() {
        if (running_) {
            return true;
        }

        // Build GStreamer pipeline for audio decoding
        std::string pipelineStr = buildPipelineString(AudioCodec::AAC);
        
        GError* error = nullptr;
        pipeline_ = gst_parse_launch(pipelineStr.c_str(), &error);
        
        if (error) {
            g_error_free(error);
            return false;
        }

        if (!pipeline_) {
            return false;
        }

        // Get elements
        appsrc_ = gst_bin_get_by_name(GST_BIN(pipeline_), "src");
        appsink_ = gst_bin_get_by_name(GST_BIN(pipeline_), "sink");

        if (!appsrc_ || !appsink_) {
            cleanup();
            return false;
        }

        // Configure appsrc
        g_object_set(appsrc_,
                     "stream-type", GST_APP_STREAM_TYPE_STREAM,
                     "format", GST_FORMAT_TIME,
                     "is-live", TRUE,
                     nullptr);

        // Configure appsink
        g_object_set(appsink_,
                     "emit-signals", FALSE,
                     "sync", FALSE,
                     "max-buffers", 10,
                     "drop", FALSE,
                     nullptr);

        // Set output caps (S16LE PCM)
        GstCaps* caps = gst_caps_new_simple("audio/x-raw",
                                            "format", G_TYPE_STRING, "S16LE",
                                            "rate", G_TYPE_INT, outputSampleRate_,
                                            "channels", G_TYPE_INT, 2,
                                            nullptr);
        gst_app_sink_set_caps(GST_APP_SINK(appsink_), caps);
        gst_caps_unref(caps);

        // Start pipeline
        GstStateChangeReturn ret = gst_element_set_state(pipeline_, GST_STATE_PLAYING);
        if (ret == GST_STATE_CHANGE_FAILURE) {
            cleanup();
            return false;
        }

        running_ = true;
        currentCodec_ = AudioCodec::AAC;
        return true;
    }

    bool decode(const uint8_t* data, size_t size,
                const AudioSampleInfo& info, DecodedAudio& output) {
        
        // Reinitialize if codec changed
        if (!running_ || info.codec != currentCodec_) {
            cleanup();
            
            std::string pipelineStr = buildPipelineString(info.codec);
            GError* error = nullptr;
            pipeline_ = gst_parse_launch(pipelineStr.c_str(), &error);
            
            if (error || !pipeline_) {
                if (error) g_error_free(error);
                return false;
            }

            appsrc_ = gst_bin_get_by_name(GST_BIN(pipeline_), "src");
            appsink_ = gst_bin_get_by_name(GST_BIN(pipeline_), "sink");

            if (!appsrc_ || !appsink_) {
                cleanup();
                return false;
            }

            g_object_set(appsrc_,
                         "stream-type", GST_APP_STREAM_TYPE_STREAM,
                         "format", GST_FORMAT_TIME,
                         "is-live", TRUE,
                         nullptr);

            g_object_set(appsink_,
                         "emit-signals", FALSE,
                         "sync", FALSE,
                         nullptr);

            // Set source caps
            GstCaps* srcCaps = buildSourceCaps(info);
            gst_app_src_set_caps(GST_APP_SRC(appsrc_), srcCaps);
            gst_caps_unref(srcCaps);

            // Set output caps
            GstCaps* sinkCaps = gst_caps_new_simple("audio/x-raw",
                                                    "format", G_TYPE_STRING, "S16LE",
                                                    "rate", G_TYPE_INT, outputSampleRate_,
                                                    "channels", G_TYPE_INT, info.channels,
                                                    nullptr);
            gst_app_sink_set_caps(GST_APP_SINK(appsink_), sinkCaps);
            gst_caps_unref(sinkCaps);

            gst_element_set_state(pipeline_, GST_STATE_PLAYING);
            running_ = true;
            currentCodec_ = info.codec;
        }

        // Handle PCM passthrough (no decoding needed)
        if (info.codec == AudioCodec::PCM) {
            output.data.assign(data, data + size);
            output.sampleRate = info.sampleRate;
            output.channels = info.channels;
            output.bitsPerSample = info.bitsPerSample;
            output.pts = info.pts;
            stats_.samplesDecoded += size / (info.channels * info.bitsPerSample / 8);
            return true;
        }

        // Create buffer with encoded data
        GstBuffer* buffer = gst_buffer_new_allocate(nullptr, size, nullptr);
        if (!buffer) {
            return false;
        }

        GstMapInfo mapInfo;
        if (gst_buffer_map(buffer, &mapInfo, GST_MAP_WRITE)) {
            memcpy(mapInfo.data, data, size);
            gst_buffer_unmap(buffer, &mapInfo);
        }

        GST_BUFFER_PTS(buffer) = info.pts * GST_USECOND;

        GstFlowReturn flowRet = gst_app_src_push_buffer(GST_APP_SRC(appsrc_), buffer);
        if (flowRet != GST_FLOW_OK) {
            stats_.samplesDropped++;
            return false;
        }

        // Pull decoded samples
        GstSample* sample = gst_app_sink_try_pull_sample(GST_APP_SINK(appsink_), 0);
        if (!sample) {
            return false;
        }

        GstBuffer* outBuffer = gst_sample_get_buffer(sample);
        GstCaps* outCaps = gst_sample_get_caps(sample);

        if (outBuffer && outCaps) {
            GstAudioInfo audioInfo;
            if (gst_audio_info_from_caps(&audioInfo, outCaps)) {
                output.sampleRate = GST_AUDIO_INFO_RATE(&audioInfo);
                output.channels = GST_AUDIO_INFO_CHANNELS(&audioInfo);
                output.bitsPerSample = GST_AUDIO_INFO_DEPTH(&audioInfo);
                output.pts = info.pts;

                GstMapInfo outMapInfo;
                if (gst_buffer_map(outBuffer, &outMapInfo, GST_MAP_READ)) {
                    output.data.assign(outMapInfo.data, outMapInfo.data + outMapInfo.size);
                    gst_buffer_unmap(outBuffer, &outMapInfo);

                    stats_.samplesDecoded += output.data.size() / 
                        (output.channels * output.bitsPerSample / 8);
                }
            }
        }

        gst_sample_unref(sample);
        return !output.data.empty();
    }

    void setOutputSampleRate(int sampleRate) {
        if (sampleRate != outputSampleRate_) {
            outputSampleRate_ = sampleRate;
            if (running_) {
                cleanup(); // Force reinitialize on next decode
            }
        }
    }

    int getOutputSampleRate() const {
        return outputSampleRate_;
    }

    Stats getStats() const {
        return stats_;
    }

    void reset() {
        cleanup();
        stats_ = Stats();
    }

private:
    std::string buildPipelineString(AudioCodec codec) {
        std::string pipeline = "appsrc name=src ! ";
        
        switch (codec) {
            case AudioCodec::AAC:
                pipeline += "aacparse ! avdec_aac ! ";
                break;
            case AudioCodec::AAC_ELD:
                pipeline += "aacparse ! avdec_aac ! ";
                break;
            case AudioCodec::ALAC:
                pipeline += "avdec_alac ! ";
                break;
            case AudioCodec::PCM:
                // No decoder needed for PCM
                break;
        }
        
        // Resample and convert to output format
        pipeline += "audioconvert ! audioresample ! ";
        pipeline += "appsink name=sink";
        
        return pipeline;
    }

    GstCaps* buildSourceCaps(const AudioSampleInfo& info) {
        GstCaps* caps = nullptr;
        
        switch (info.codec) {
            case AudioCodec::AAC:
            case AudioCodec::AAC_ELD:
                caps = gst_caps_new_simple("audio/mpeg",
                                          "mpegversion", G_TYPE_INT, 4,
                                          "stream-format", G_TYPE_STRING, "raw",
                                          "rate", G_TYPE_INT, info.sampleRate,
                                          "channels", G_TYPE_INT, info.channels,
                                          nullptr);
                break;
            case AudioCodec::ALAC:
                caps = gst_caps_new_simple("audio/x-alac",
                                          "rate", G_TYPE_INT, info.sampleRate,
                                          "channels", G_TYPE_INT, info.channels,
                                          nullptr);
                break;
            case AudioCodec::PCM:
                caps = gst_caps_new_simple("audio/x-raw",
                                          "format", G_TYPE_STRING, "S16LE",
                                          "rate", G_TYPE_INT, info.sampleRate,
                                          "channels", G_TYPE_INT, info.channels,
                                          nullptr);
                break;
        }
        
        return caps;
    }

    void cleanup() {
        if (pipeline_) {
            gst_element_set_state(pipeline_, GST_STATE_NULL);
        }

        if (appsrc_) {
            gst_object_unref(appsrc_);
            appsrc_ = nullptr;
        }

        if (appsink_) {
            gst_object_unref(appsink_);
            appsink_ = nullptr;
        }

        if (pipeline_) {
            gst_object_unref(pipeline_);
            pipeline_ = nullptr;
        }

        running_ = false;
    }

    GstElement* pipeline_;
    GstElement* appsrc_;
    GstElement* appsink_;
    
    std::atomic<bool> running_;
    int outputSampleRate_;
    AudioCodec currentCodec_ = AudioCodec::AAC;
    
    Stats stats_;
    std::mutex mutex_;
};

AudioDecoder::AudioDecoder() : pImpl_(std::make_unique<Impl>()) {}
AudioDecoder::~AudioDecoder() = default;

bool AudioDecoder::initialize() {
    return pImpl_->initialize();
}

bool AudioDecoder::decode(const uint8_t* data, size_t size,
                          const AudioSampleInfo& info, DecodedAudio& output) {
    return pImpl_->decode(data, size, info, output);
}

void AudioDecoder::setOutputSampleRate(int sampleRate) {
    pImpl_->setOutputSampleRate(sampleRate);
}

int AudioDecoder::getOutputSampleRate() const {
    return pImpl_->getOutputSampleRate();
}

AudioDecoder::Stats AudioDecoder::getStats() const {
    return pImpl_->getStats();
}

void AudioDecoder::reset() {
    pImpl_->reset();
}

} // namespace imac_airplay
