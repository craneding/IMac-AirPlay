#include "video_decoder.h"

#include <gst/gst.h>
#include <gst/app/gstappsrc.h>
#include <gst/app/gstappsink.h>
#include <gst/video/video.h>

#include <mutex>
#include <queue>
#include <chrono>
#include <atomic>

namespace imac_airplay {

class VideoDecoder::Impl {
public:
    Impl() : pipeline_(nullptr), appsrc_(nullptr), appsink_(nullptr),
             hwAccel_(true), running_(false), maxWidth_(3840), maxHeight_(2160) {
    }

    ~Impl() {
        cleanup();
    }

    bool initialize() {
        if (running_) {
            return true;
        }

        // Build GStreamer pipeline for video decoding
        std::string pipelineStr = buildPipelineString();
        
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
                     "max-buffers", 1,
                     "drop", TRUE,
                     nullptr);

        // Set caps for appsink (BGRA output for easy rendering)
        GstCaps* caps = gst_caps_new_simple("video/x-raw",
                                            "format", G_TYPE_STRING, "BGRA",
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
        return true;
    }

    bool decode(const uint8_t* data, size_t size,
                const VideoFrameInfo& info, DecodedFrame& output) {
        
        if (!running_) {
            if (!initialize()) {
                return false;
            }
        }

        auto startTime = std::chrono::high_resolution_clock::now();

        // Update caps if codec changed
        updateCaps(info);

        // Create buffer with encoded data
        GstBuffer* buffer = gst_buffer_new_allocate(nullptr, size, nullptr);
        if (!buffer) {
            return false;
        }

        // Copy data to buffer
        GstMapInfo mapInfo;
        if (gst_buffer_map(buffer, &mapInfo, GST_MAP_WRITE)) {
            memcpy(mapInfo.data, data, size);
            gst_buffer_unmap(buffer, &mapInfo);
        }

        // Set timestamps
        GST_BUFFER_PTS(buffer) = info.pts * GST_USECOND;
        GST_BUFFER_DTS(buffer) = info.dts * GST_USECOND;

        // Push buffer to pipeline
        GstFlowReturn flowRet = gst_app_src_push_buffer(GST_APP_SRC(appsrc_), buffer);
        if (flowRet != GST_FLOW_OK) {
            stats_.framesDropped++;
            return false;
        }

        // Pull decoded frame
        GstSample* sample = gst_app_sink_try_pull_sample(GST_APP_SINK(appsink_), 0);
        if (!sample) {
            // No frame ready yet (normal for initial frames)
            return false;
        }

        // Get frame data
        GstBuffer* outBuffer = gst_sample_get_buffer(sample);
        GstCaps* outCaps = gst_sample_get_caps(sample);

        if (outBuffer && outCaps) {
            GstVideoInfo videoInfo;
            if (gst_video_info_from_caps(&videoInfo, outCaps)) {
                output.width = GST_VIDEO_INFO_WIDTH(&videoInfo);
                output.height = GST_VIDEO_INFO_HEIGHT(&videoInfo);
                output.stride = GST_VIDEO_INFO_PLANE_STRIDE(&videoInfo, 0);
                output.pts = info.pts;

                GstMapInfo outMapInfo;
                if (gst_buffer_map(outBuffer, &outMapInfo, GST_MAP_READ)) {
                    output.data.assign(outMapInfo.data, outMapInfo.data + outMapInfo.size);
                    gst_buffer_unmap(outBuffer, &outMapInfo);

                    stats_.framesDecoded++;
                }
            }
        }

        gst_sample_unref(sample);

        // Update decode time stats
        auto endTime = std::chrono::high_resolution_clock::now();
        double decodeTimeMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();
        
        // Simple moving average
        stats_.avgDecodeTimeMs = stats_.avgDecodeTimeMs * 0.9 + decodeTimeMs * 0.1;

        return !output.data.empty();
    }

    void setHardwareAcceleration(bool enabled) {
        if (hwAccel_ != enabled) {
            hwAccel_ = enabled;
            // Need to reinitialize pipeline if running
            if (running_) {
                cleanup();
            }
        }
    }

    bool isHardwareAccelerated() const {
        return hwAccel_;
    }

    void setMaxResolution(int width, int height) {
        maxWidth_ = width;
        maxHeight_ = height;
    }

    Stats getStats() const {
        return stats_;
    }

    void reset() {
        cleanup();
        stats_ = Stats();
    }

private:
    std::string buildPipelineString() {
        std::string pipeline = "appsrc name=src ! ";
        
        // Add parser based on codec (H.264 by default, will be updated dynamically)
        pipeline += "h264parse ! ";
        
        // Add decoder
        if (hwAccel_) {
            // macOS VideoToolbox hardware decoder
            pipeline += "vtdec ! ";
        } else {
            // Software decoder
            pipeline += "avdec_h264 ! ";
        }
        
        // Convert to BGRA for display
        pipeline += "videoconvert ! video/x-raw,format=BGRA ! ";
        
        // Output sink
        pipeline += "appsink name=sink";
        
        return pipeline;
    }

    void updateCaps(const VideoFrameInfo& info) {
        // Update source caps if needed
        std::string codecStr = (info.codec == VideoCodec::H265) ? "video/x-h265" : "video/x-h264";
        
        GstCaps* caps = gst_caps_new_simple(codecStr.c_str(),
                                            "stream-format", G_TYPE_STRING, "byte-stream",
                                            "alignment", G_TYPE_STRING, "au",
                                            nullptr);
        
        if (info.width > 0 && info.height > 0) {
            gst_caps_set_simple(caps,
                               "width", G_TYPE_INT, info.width,
                               "height", G_TYPE_INT, info.height,
                               nullptr);
        }

        gst_app_src_set_caps(GST_APP_SRC(appsrc_), caps);
        gst_caps_unref(caps);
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
    
    bool hwAccel_;
    std::atomic<bool> running_;
    int maxWidth_;
    int maxHeight_;
    
    VideoCodec currentCodec_ = VideoCodec::H264;
    Stats stats_;
    
    std::mutex mutex_;
};

VideoDecoder::VideoDecoder() : pImpl_(std::make_unique<Impl>()) {}
VideoDecoder::~VideoDecoder() = default;

bool VideoDecoder::initialize() {
    return pImpl_->initialize();
}

bool VideoDecoder::decode(const uint8_t* data, size_t size,
                          const VideoFrameInfo& info, DecodedFrame& output) {
    return pImpl_->decode(data, size, info, output);
}

void VideoDecoder::setHardwareAcceleration(bool enabled) {
    pImpl_->setHardwareAcceleration(enabled);
}

bool VideoDecoder::isHardwareAccelerated() const {
    return pImpl_->isHardwareAccelerated();
}

void VideoDecoder::setMaxResolution(int width, int height) {
    pImpl_->setMaxResolution(width, height);
}

VideoDecoder::Stats VideoDecoder::getStats() const {
    return pImpl_->getStats();
}

void VideoDecoder::reset() {
    pImpl_->reset();
}

} // namespace imac_airplay
