#include "recorder.h"

#include <gst/gst.h>
#include <gst/app/gstappsrc.h>

#include <atomic>
#include <mutex>
#include <chrono>

namespace imac_airplay {

class Recorder::Impl {
public:
    Impl() : pipeline_(nullptr), videoSrc_(nullptr), audioSrc_(nullptr),
             recording_(false), startTime_(0), fileSize_(0) {
    }

    ~Impl() {
        stop();
    }

    bool start(const Settings& settings) {
        if (recording_) {
            return false;
        }

        settings_ = settings;

        // Build GStreamer recording pipeline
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

        // Get appsrc elements
        videoSrc_ = gst_bin_get_by_name(GST_BIN(pipeline_), "videosrc");
        if (settings_.includeAudio) {
            audioSrc_ = gst_bin_get_by_name(GST_BIN(pipeline_), "audiosrc");
        }

        if (!videoSrc_) {
            cleanup();
            return false;
        }

        // Configure video source
        g_object_set(videoSrc_,
                     "stream-type", GST_APP_STREAM_TYPE_STREAM,
                     "format", GST_FORMAT_TIME,
                     "is-live", TRUE,
                     nullptr);

        // Set video caps
        GstCaps* videoCaps = gst_caps_new_simple("video/x-raw",
                                                  "format", G_TYPE_STRING, "BGRA",
                                                  "framerate", GST_TYPE_FRACTION, 60, 1,
                                                  nullptr);
        gst_app_src_set_caps(GST_APP_SRC(videoSrc_), videoCaps);
        gst_caps_unref(videoCaps);

        if (audioSrc_) {
            g_object_set(audioSrc_,
                         "stream-type", GST_APP_STREAM_TYPE_STREAM,
                         "format", GST_FORMAT_TIME,
                         "is-live", TRUE,
                         nullptr);

            GstCaps* audioCaps = gst_caps_new_simple("audio/x-raw",
                                                      "format", G_TYPE_STRING, "S16LE",
                                                      "rate", G_TYPE_INT, 48000,
                                                      "channels", G_TYPE_INT, 2,
                                                      nullptr);
            gst_app_src_set_caps(GST_APP_SRC(audioSrc_), audioCaps);
            gst_caps_unref(audioCaps);
        }

        // Start pipeline
        GstStateChangeReturn ret = gst_element_set_state(pipeline_, GST_STATE_PLAYING);
        if (ret == GST_STATE_CHANGE_FAILURE) {
            cleanup();
            return false;
        }

        recording_ = true;
        startTime_ = std::chrono::steady_clock::now().time_since_epoch().count();
        frameCount_ = 0;

        return true;
    }

    void stop() {
        if (!recording_) {
            return;
        }

        recording_ = false;

        // Send EOS
        if (videoSrc_) {
            gst_app_src_end_of_stream(GST_APP_SRC(videoSrc_));
        }
        if (audioSrc_) {
            gst_app_src_end_of_stream(GST_APP_SRC(audioSrc_));
        }

        // Wait for EOS to propagate
        if (pipeline_) {
            GstBus* bus = gst_element_get_bus(pipeline_);
            gst_bus_timed_pop_filtered(bus, 3 * GST_SECOND, 
                                       static_cast<GstMessageType>(GST_MESSAGE_EOS | GST_MESSAGE_ERROR));
            gst_object_unref(bus);
        }

        cleanup();
    }

    bool isRecording() const {
        return recording_;
    }

    void writeVideoFrame(const DecodedFrame& frame) {
        if (!recording_ || !videoSrc_) {
            return;
        }

        std::lock_guard<std::mutex> lock(mutex_);

        // Create buffer
        size_t size = frame.data.size();
        GstBuffer* buffer = gst_buffer_new_allocate(nullptr, size, nullptr);
        if (!buffer) {
            return;
        }

        // Copy frame data
        GstMapInfo mapInfo;
        if (gst_buffer_map(buffer, &mapInfo, GST_MAP_WRITE)) {
            memcpy(mapInfo.data, frame.data.data(), size);
            gst_buffer_unmap(buffer, &mapInfo);
        }

        // Update caps if resolution changed
        if (frame.width != currentWidth_ || frame.height != currentHeight_) {
            GstCaps* caps = gst_caps_new_simple("video/x-raw",
                                                "format", G_TYPE_STRING, "BGRA",
                                                "width", G_TYPE_INT, frame.width,
                                                "height", G_TYPE_INT, frame.height,
                                                "framerate", GST_TYPE_FRACTION, 60, 1,
                                                nullptr);
            gst_app_src_set_caps(GST_APP_SRC(videoSrc_), caps);
            gst_caps_unref(caps);
            
            currentWidth_ = frame.width;
            currentHeight_ = frame.height;
        }

        // Set timestamp
        GST_BUFFER_PTS(buffer) = frameCount_ * GST_SECOND / 60;
        GST_BUFFER_DURATION(buffer) = GST_SECOND / 60;
        frameCount_++;

        // Push buffer
        gst_app_src_push_buffer(GST_APP_SRC(videoSrc_), buffer);

        fileSize_ += size;
    }

    void writeAudioSample(const DecodedAudio& audio) {
        if (!recording_ || !audioSrc_) {
            return;
        }

        std::lock_guard<std::mutex> lock(mutex_);

        size_t size = audio.data.size();
        GstBuffer* buffer = gst_buffer_new_allocate(nullptr, size, nullptr);
        if (!buffer) {
            return;
        }

        GstMapInfo mapInfo;
        if (gst_buffer_map(buffer, &mapInfo, GST_MAP_WRITE)) {
            memcpy(mapInfo.data, audio.data.data(), size);
            gst_buffer_unmap(buffer, &mapInfo);
        }

        GST_BUFFER_PTS(buffer) = audio.pts * GST_USECOND;

        gst_app_src_push_buffer(GST_APP_SRC(audioSrc_), buffer);

        fileSize_ += size;
    }

    double getDuration() const {
        if (!recording_) {
            return 0.0;
        }
        auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        return (now - startTime_) / 1e9;
    }

    size_t getFileSize() const {
        return fileSize_;
    }

private:
    std::string buildPipelineString() {
        std::string pipeline;
        
        // Video source and encoder
        pipeline += "appsrc name=videosrc ! videoconvert ! ";
        
        if (settings_.videoCodec == "prores") {
            pipeline += "avenc_prores_ks ! ";
        } else {
            // H.264 with VideoToolbox on macOS
            pipeline += "vtenc_h264 bitrate=" + std::to_string(settings_.videoBitrate / 1000) + " ! ";
            pipeline += "video/x-h264,profile=high ! h264parse ! ";
        }

        // Muxer
        if (settings_.format == "mov") {
            pipeline += "queue name=videoqueue ! qtmux name=mux ! ";
        } else {
            pipeline += "queue name=videoqueue ! mp4mux name=mux ! ";
        }

        // Output file  
        pipeline += "filesink location=\"" + settings_.outputPath + "\" ";

        // Audio source and encoder (if enabled)
        if (settings_.includeAudio) {
            pipeline += "appsrc name=audiosrc ! audioconvert ! audioresample ! ";
            
            if (settings_.audioCodec == "pcm") {
                pipeline += "audio/x-raw,format=S16LE ! ";
            } else {
                pipeline += "avenc_aac bitrate=" + std::to_string(settings_.audioBitrate) + " ! ";
                pipeline += "aacparse ! ";
            }
            
            pipeline += "queue name=audioqueue ! mux.";
        }

        return pipeline;
    }

    void cleanup() {
        if (videoSrc_) {
            gst_object_unref(videoSrc_);
            videoSrc_ = nullptr;
        }

        if (audioSrc_) {
            gst_object_unref(audioSrc_);
            audioSrc_ = nullptr;
        }

        if (pipeline_) {
            gst_element_set_state(pipeline_, GST_STATE_NULL);
            gst_object_unref(pipeline_);
            pipeline_ = nullptr;
        }
    }

    GstElement* pipeline_;
    GstElement* videoSrc_;
    GstElement* audioSrc_;

    Settings settings_;
    std::atomic<bool> recording_;
    int64_t startTime_;
    std::atomic<size_t> fileSize_;
    uint64_t frameCount_ = 0;
    int currentWidth_ = 0;
    int currentHeight_ = 0;

    std::mutex mutex_;
};

Recorder::Recorder() : pImpl_(std::make_unique<Impl>()) {}
Recorder::~Recorder() = default;

bool Recorder::start(const Settings& settings) {
    return pImpl_->start(settings);
}

void Recorder::stop() {
    pImpl_->stop();
}

bool Recorder::isRecording() const {
    return pImpl_->isRecording();
}

void Recorder::writeVideoFrame(const DecodedFrame& frame) {
    pImpl_->writeVideoFrame(frame);
}

void Recorder::writeAudioSample(const DecodedAudio& audio) {
    pImpl_->writeAudioSample(audio);
}

double Recorder::getDuration() const {
    return pImpl_->getDuration();
}

size_t Recorder::getFileSize() const {
    return pImpl_->getFileSize();
}

} // namespace imac_airplay
