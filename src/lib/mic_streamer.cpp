#include "mic_streamer.h"

#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>

#include <atomic>
#include <mutex>
#include <vector>
#include <thread>

namespace imac_airplay {

class MicStreamer::Impl {
public:
    Impl() : capturing_(false), sampleRate_(48000), audioQueue_(nullptr) {
    }

    ~Impl() {
        stop();
    }

    bool start() {
        if (capturing_) {
            return true;
        }

        // Set up audio format
        AudioStreamBasicDescription format;
        memset(&format, 0, sizeof(format));
        format.mSampleRate = sampleRate_;
        format.mFormatID = kAudioFormatLinearPCM;
        format.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | 
                              kLinearPCMFormatFlagIsPacked;
        format.mBitsPerChannel = 16;
        format.mChannelsPerFrame = 2;
        format.mBytesPerFrame = format.mBitsPerChannel / 8 * format.mChannelsPerFrame;
        format.mFramesPerPacket = 1;
        format.mBytesPerPacket = format.mBytesPerFrame * format.mFramesPerPacket;

        // Create audio queue for input
        OSStatus status = AudioQueueNewInput(
            &format,
            audioInputCallback,
            this,
            CFRunLoopGetCurrent(),
            kCFRunLoopCommonModes,
            0,
            &audioQueue_
        );

        if (status != noErr) {
            return false;
        }

        // Allocate and enqueue buffers
        const int kNumBuffers = 3;
        const int kBufferSize = 4096;

        for (int i = 0; i < kNumBuffers; i++) {
            AudioQueueBufferRef buffer;
            status = AudioQueueAllocateBuffer(audioQueue_, kBufferSize, &buffer);
            if (status != noErr) {
                AudioQueueDispose(audioQueue_, true);
                audioQueue_ = nullptr;
                return false;
            }
            
            status = AudioQueueEnqueueBuffer(audioQueue_, buffer, 0, nullptr);
            if (status != noErr) {
                AudioQueueDispose(audioQueue_, true);
                audioQueue_ = nullptr;
                return false;
            }
        }

        // Start capturing
        status = AudioQueueStart(audioQueue_, nullptr);
        if (status != noErr) {
            AudioQueueDispose(audioQueue_, true);
            audioQueue_ = nullptr;
            return false;
        }

        capturing_ = true;
        
        // Start run loop thread for audio processing
        runLoopThread_ = std::thread([this]() {
            CFRunLoopRun();
        });

        return true;
    }

    void stop() {
        if (!capturing_) {
            return;
        }

        capturing_ = false;

        if (audioQueue_) {
            AudioQueueStop(audioQueue_, true);
            AudioQueueDispose(audioQueue_, true);
            audioQueue_ = nullptr;
        }

        // Stop run loop
        CFRunLoopStop(CFRunLoopGetCurrent());
        
        if (runLoopThread_.joinable()) {
            runLoopThread_.join();
        }
    }

    bool isCapturing() const {
        return capturing_;
    }

    void setAudioCallback(AudioCallback callback) {
        std::lock_guard<std::mutex> lock(mutex_);
        audioCallback_ = std::move(callback);
    }

    void setTargetClient(const std::string& clientId) {
        targetClientId_ = clientId;
    }

    void setSampleRate(int sampleRate) {
        sampleRate_ = sampleRate;
    }

    int getSampleRate() const {
        return sampleRate_;
    }

private:
    static void audioInputCallback(
        void* userData,
        AudioQueueRef queue,
        AudioQueueBufferRef buffer,
        const AudioTimeStamp* startTime,
        UInt32 numPackets,
        const AudioStreamPacketDescription* packetDescs) {
        
        auto* self = static_cast<Impl*>(userData);
        self->handleAudioInput(buffer);

        // Re-enqueue buffer
        if (self->capturing_) {
            AudioQueueEnqueueBuffer(queue, buffer, 0, nullptr);
        }
    }

    void handleAudioInput(AudioQueueBufferRef buffer) {
        if (!capturing_ || buffer->mAudioDataByteSize == 0) {
            return;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        
        if (audioCallback_) {
            audioCallback_(
                static_cast<const uint8_t*>(buffer->mAudioData),
                buffer->mAudioDataByteSize,
                sampleRate_,
                2  // stereo
            );
        }
    }

    std::atomic<bool> capturing_;
    int sampleRate_;
    std::string targetClientId_;
    
    AudioQueueRef audioQueue_;
    std::thread runLoopThread_;
    
    std::mutex mutex_;
    AudioCallback audioCallback_;
};

MicStreamer::MicStreamer() : pImpl_(std::make_unique<Impl>()) {}
MicStreamer::~MicStreamer() = default;

bool MicStreamer::start() {
    return pImpl_->start();
}

void MicStreamer::stop() {
    pImpl_->stop();
}

bool MicStreamer::isCapturing() const {
    return pImpl_->isCapturing();
}

void MicStreamer::setAudioCallback(AudioCallback callback) {
    pImpl_->setAudioCallback(std::move(callback));
}

void MicStreamer::setTargetClient(const std::string& clientId) {
    pImpl_->setTargetClient(clientId);
}

void MicStreamer::setSampleRate(int sampleRate) {
    pImpl_->setSampleRate(sampleRate);
}

int MicStreamer::getSampleRate() const {
    return pImpl_->getSampleRate();
}

} // namespace imac_airplay
