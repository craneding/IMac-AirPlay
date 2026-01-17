#include "airplay_server.h"
#include "mdns_service.h"
#include "raop_server.h"
#include "mirror_server.h"
#include "video_decoder.h"
#include "audio_decoder.h"
#include "recorder.h"
#include "quality_manager.h"
#include "mic_streamer.h"

#include <gst/gst.h>
#include <unistd.h>
#include <atomic>
#include <thread>
#include <mutex>

namespace imac_airplay {

static const char* VERSION = "1.0.0";

std::string getVersion() {
    return VERSION;
}

bool initializeGStreamer(int* argc, char*** argv) {
    GError* error = nullptr;
    if (!gst_init_check(argc, argv, &error)) {
        if (error) {
            g_error_free(error);
        }
        return false;
    }
    return true;
}

class AirPlayServer::Impl {
public:
    explicit Impl(const std::string& name)
        : name_(name.empty() ? getDefaultName() : name)
        , running_(false)
        , micEnabled_(false)
        , recording_(false) {
        
        mdnsService_ = std::make_unique<MdnsService>();
        raopServer_ = std::make_unique<RaopServer>();
        mirrorServer_ = std::make_unique<MirrorServer>();
        videoDecoder_ = std::make_unique<VideoDecoder>();
        audioDecoder_ = std::make_unique<AudioDecoder>();
        recorder_ = std::make_unique<Recorder>();
        qualityManager_ = std::make_unique<QualityManager>();
        micStreamer_ = std::make_unique<MicStreamer>();
    }

    ~Impl() {
        stop();
    }

    bool start() {
        if (running_) {
            return true;
        }

        // Initialize quality settings
        qualityManager_->setSettings(qualitySettings_);

        // Configure video decoder with hardware acceleration
        videoDecoder_->setHardwareAcceleration(true);
        videoDecoder_->setMaxResolution(qualitySettings_.maxWidth, qualitySettings_.maxHeight);

        // Register Bonjour service
        if (!mdnsService_->registerService(name_, AIRPLAY_PORT, RAOP_PORT)) {
            if (errorCallback_) {
                errorCallback_("Failed to register Bonjour service");
            }
            return false;
        }

        // Setup connection callbacks
        mirrorServer_->setVideoCallback([this](const uint8_t* data, size_t size, 
                                                const VideoFrameInfo& info) {
            handleVideoFrame(data, size, info);
        });

        mirrorServer_->setAudioCallback([this](const uint8_t* data, size_t size,
                                                const AudioSampleInfo& info) {
            handleAudioSample(data, size, info);
        });

        mirrorServer_->setConnectionCallback([this](const ClientInfo& client) {
            handleConnection(client);
        });

        mirrorServer_->setDisconnectionCallback([this]() {
            handleDisconnection();
        });

        // Start RTSP/Mirror server
        if (!mirrorServer_->start(MIRROR_PORT)) {
            mdnsService_->unregisterService();
            if (errorCallback_) {
                errorCallback_("Failed to start mirror server");
            }
            return false;
        }

        // Start RAOP server for audio
        if (!raopServer_->start(RAOP_PORT)) {
            mirrorServer_->stop();
            mdnsService_->unregisterService();
            if (errorCallback_) {
                errorCallback_("Failed to start RAOP server");
            }
            return false;
        }

        running_ = true;
        return true;
    }

    void stop() {
        if (!running_) {
            return;
        }

        stopRecording();
        
        if (micEnabled_) {
            micStreamer_->stop();
        }

        raopServer_->stop();
        mirrorServer_->stop();
        mdnsService_->unregisterService();

        running_ = false;
    }

    bool isRunning() const {
        return running_;
    }

    void setQualitySettings(const QualitySettings& settings) {
        std::lock_guard<std::mutex> lock(mutex_);
        qualitySettings_ = settings;
        if (running_) {
            qualityManager_->setSettings(settings);
            videoDecoder_->setMaxResolution(settings.maxWidth, settings.maxHeight);
        }
    }

    QualitySettings getQualitySettings() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return qualitySettings_;
    }

    void setName(const std::string& name) {
        std::lock_guard<std::mutex> lock(mutex_);
        name_ = name;
        if (running_) {
            mdnsService_->updateServiceName(name);
        }
    }

    std::string getName() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return name_;
    }

    void setMicrophoneEnabled(bool enabled) {
        std::lock_guard<std::mutex> lock(mutex_);
        micEnabled_ = enabled;
        if (running_ && connected_) {
            if (enabled) {
                micStreamer_->start();
            } else {
                micStreamer_->stop();
            }
        }
    }

    bool isMicrophoneEnabled() const {
        return micEnabled_;
    }

    bool startRecording(const RecordingSettings& settings) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (recording_) {
            return false;
        }

        // Convert RecordingSettings to Recorder::Settings
        Recorder::Settings recSettings;
        recSettings.outputPath = settings.outputPath;
        recSettings.format = settings.format;
        recSettings.videoCodec = settings.videoCodec;
        recSettings.audioCodec = settings.audioCodec;
        recSettings.includeAudio = settings.includeAudio;

        if (!recorder_->start(recSettings)) {
            if (errorCallback_) {
                errorCallback_("Failed to start recording");
            }
            return false;
        }

        recordingSettings_ = settings;
        recording_ = true;
        return true;
    }

    void stopRecording() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (recording_) {
            recorder_->stop();
            recording_ = false;
        }
    }

    bool isRecording() const {
        return recording_;
    }

    std::string getConnectedDeviceName() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return connectedDevice_;
    }

    bool isConnected() const {
        return connected_;
    }

    // Callbacks
    ConnectionCallback connectionCallback_;
    DisconnectionCallback disconnectionCallback_;
    VideoFrameCallback videoFrameCallback_;
    AudioSampleCallback audioSampleCallback_;
    ErrorCallback errorCallback_;

private:
    static constexpr int AIRPLAY_PORT = 7000;
    static constexpr int RAOP_PORT = 7001;
    static constexpr int MIRROR_PORT = 7100;

    std::string getDefaultName() {
        char hostname[256];
        if (gethostname(hostname, sizeof(hostname)) == 0) {
            return std::string(hostname);
        }
        return "iMac-AirPlay";
    }

    void handleVideoFrame(const uint8_t* data, size_t size, const VideoFrameInfo& info) {
        // Decode the video frame
        DecodedFrame frame;
        if (videoDecoder_->decode(data, size, info, frame)) {
            // Send to recorder if recording
            if (recording_) {
                recorder_->writeVideoFrame(frame);
            }

            // Notify callback
            if (videoFrameCallback_) {
                videoFrameCallback_(frame.data.data(), frame.data.size(), 
                                   frame.width, frame.height);
            }
        }
    }

    void handleAudioSample(const uint8_t* data, size_t size, const AudioSampleInfo& info) {
        // Decode the audio sample
        DecodedAudio audio;
        if (audioDecoder_->decode(data, size, info, audio)) {
            // Send to recorder if recording
            if (recording_) {
                recorder_->writeAudioSample(audio);
            }

            // Notify callback
            if (audioSampleCallback_) {
                audioSampleCallback_(audio.data.data(), audio.data.size(),
                                    audio.sampleRate, audio.channels);
            }
        }
    }

    void handleConnection(const ClientInfo& client) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            connectedDevice_ = client.name;
            connectedDeviceId_ = client.id;
            connected_ = true;
        }

        // Start microphone if enabled
        if (micEnabled_) {
            micStreamer_->start();
        }

        if (connectionCallback_) {
            connectionCallback_(client.name, client.id);
        }
    }

    void handleDisconnection() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            connectedDevice_.clear();
            connectedDeviceId_.clear();
            connected_ = false;
        }

        if (micEnabled_) {
            micStreamer_->stop();
        }

        if (recording_) {
            stopRecording();
        }

        if (disconnectionCallback_) {
            disconnectionCallback_();
        }
    }

    std::string name_;
    std::atomic<bool> running_;
    std::atomic<bool> connected_;
    std::atomic<bool> micEnabled_;
    std::atomic<bool> recording_;
    
    std::string connectedDevice_;
    std::string connectedDeviceId_;
    
    QualitySettings qualitySettings_;
    RecordingSettings recordingSettings_;
    
    mutable std::mutex mutex_;

    std::unique_ptr<MdnsService> mdnsService_;
    std::unique_ptr<RaopServer> raopServer_;
    std::unique_ptr<MirrorServer> mirrorServer_;
    std::unique_ptr<VideoDecoder> videoDecoder_;
    std::unique_ptr<AudioDecoder> audioDecoder_;
    std::unique_ptr<Recorder> recorder_;
    std::unique_ptr<QualityManager> qualityManager_;
    std::unique_ptr<MicStreamer> micStreamer_;
};

// AirPlayServer implementation

AirPlayServer::AirPlayServer(const std::string& name)
    : pImpl_(std::make_unique<Impl>(name)) {
}

AirPlayServer::~AirPlayServer() = default;

bool AirPlayServer::start() {
    return pImpl_->start();
}

void AirPlayServer::stop() {
    pImpl_->stop();
}

bool AirPlayServer::isRunning() const {
    return pImpl_->isRunning();
}

void AirPlayServer::setQualitySettings(const QualitySettings& settings) {
    pImpl_->setQualitySettings(settings);
}

QualitySettings AirPlayServer::getQualitySettings() const {
    return pImpl_->getQualitySettings();
}

void AirPlayServer::setName(const std::string& name) {
    pImpl_->setName(name);
}

std::string AirPlayServer::getName() const {
    return pImpl_->getName();
}

void AirPlayServer::setMicrophoneEnabled(bool enabled) {
    pImpl_->setMicrophoneEnabled(enabled);
}

bool AirPlayServer::isMicrophoneEnabled() const {
    return pImpl_->isMicrophoneEnabled();
}

bool AirPlayServer::startRecording(const RecordingSettings& settings) {
    return pImpl_->startRecording(settings);
}

void AirPlayServer::stopRecording() {
    pImpl_->stopRecording();
}

bool AirPlayServer::isRecording() const {
    return pImpl_->isRecording();
}

std::string AirPlayServer::getConnectedDeviceName() const {
    return pImpl_->getConnectedDeviceName();
}

bool AirPlayServer::isConnected() const {
    return pImpl_->isConnected();
}

void AirPlayServer::setConnectionCallback(ConnectionCallback callback) {
    pImpl_->connectionCallback_ = std::move(callback);
}

void AirPlayServer::setDisconnectionCallback(DisconnectionCallback callback) {
    pImpl_->disconnectionCallback_ = std::move(callback);
}

void AirPlayServer::setVideoFrameCallback(VideoFrameCallback callback) {
    pImpl_->videoFrameCallback_ = std::move(callback);
}

void AirPlayServer::setAudioSampleCallback(AudioSampleCallback callback) {
    pImpl_->audioSampleCallback_ = std::move(callback);
}

void AirPlayServer::setErrorCallback(ErrorCallback callback) {
    pImpl_->errorCallback_ = std::move(callback);
}

} // namespace imac_airplay
