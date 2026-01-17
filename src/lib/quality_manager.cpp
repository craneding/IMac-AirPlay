#include "quality_manager.h"

#include <algorithm>
#include <mutex>

namespace imac_airplay {

class QualityManager::Impl {
public:
    Impl() : estimatedBandwidth_(100.0) {
        // Default to 4K 60fps
        settings_.maxWidth = 3840;
        settings_.maxHeight = 2160;
        settings_.maxFps = 60;
        settings_.preferHEVC = true;
        settings_.retinaScaling = true;
        settings_.videoBitrate = 20000000;
        settings_.audioBitrate = 256000;
    }

    ~Impl() = default;

    void setSettings(const QualitySettings& settings) {
        std::lock_guard<std::mutex> lock(mutex_);
        settings_ = settings;
    }

    QualitySettings getSettings() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return settings_;
    }

    NegotiatedQuality negotiateQuality(int clientMaxWidth, int clientMaxHeight,
                                         bool clientSupportsHEVC) {
        std::lock_guard<std::mutex> lock(mutex_);

        NegotiatedQuality result;

        // Take minimum of client and server max
        result.width = std::min(clientMaxWidth, settings_.maxWidth);
        result.height = std::min(clientMaxHeight, settings_.maxHeight);

        // Adjust for bandwidth constraints
        double pixelsPerSecond = result.width * result.height * settings_.maxFps;
        double requiredBandwidth = estimateRequiredBandwidth(result.width, result.height, 
                                                              settings_.maxFps, 
                                                              clientSupportsHEVC && settings_.preferHEVC);

        // If not enough bandwidth, reduce resolution
        while (requiredBandwidth > estimatedBandwidth_ * 0.8 && result.width > 640) {
            result.width = result.width * 3 / 4;
            result.height = result.height * 3 / 4;
            requiredBandwidth = estimateRequiredBandwidth(result.width, result.height,
                                                          settings_.maxFps,
                                                          clientSupportsHEVC && settings_.preferHEVC);
        }

        // Round to nearest standard resolution
        normalizeResolution(result.width, result.height);

        result.fps = settings_.maxFps;
        result.hevc = clientSupportsHEVC && settings_.preferHEVC;

        return result;
    }

    void updateBandwidth(double mbps) {
        std::lock_guard<std::mutex> lock(mutex_);
        // Exponential moving average
        estimatedBandwidth_ = estimatedBandwidth_ * 0.7 + mbps * 0.3;
    }

    double getEstimatedBandwidth() const {
        return estimatedBandwidth_;
    }

    int getRecommendedVideoBitrate() const {
        std::lock_guard<std::mutex> lock(mutex_);
        
        // Base bitrate on resolution and bandwidth
        int baseBitrate = settings_.videoBitrate;
        
        // Cap at 80% of estimated bandwidth
        int maxFromBandwidth = static_cast<int>(estimatedBandwidth_ * 1000000 * 0.8);
        
        return std::min(baseBitrate, maxFromBandwidth);
    }

    int getRecommendedAudioBitrate() const {
        return settings_.audioBitrate;
    }

private:
    double estimateRequiredBandwidth(int width, int height, int fps, bool hevc) {
        // Rough estimate: bits per pixel varies by codec
        double bpp = hevc ? 0.1 : 0.15;  // HEVC is more efficient
        double pixelsPerSecond = width * height * fps;
        double bitsPerSecond = pixelsPerSecond * bpp;
        return bitsPerSecond / 1000000.0;  // Convert to Mbps
    }

    void normalizeResolution(int& width, int& height) {
        // Standard resolutions
        static const int standards[][2] = {
            {3840, 2160},  // 4K
            {2560, 1440},  // QHD
            {1920, 1080},  // Full HD
            {1280, 720},   // HD
            {854, 480},    // SD
            {640, 360},    // Low
        };

        for (const auto& res : standards) {
            if (width >= res[0] && height >= res[1]) {
                width = res[0];
                height = res[1];
                return;
            }
        }

        // Default to lowest
        width = 640;
        height = 360;
    }

    mutable std::mutex mutex_;
    QualitySettings settings_;
    double estimatedBandwidth_;
};

QualityManager::QualityManager() : pImpl_(std::make_unique<Impl>()) {}
QualityManager::~QualityManager() = default;

void QualityManager::setSettings(const QualitySettings& settings) {
    pImpl_->setSettings(settings);
}

QualitySettings QualityManager::getSettings() const {
    return pImpl_->getSettings();
}

QualityManager::NegotiatedQuality QualityManager::negotiateQuality(
    int clientMaxWidth, int clientMaxHeight, bool clientSupportsHEVC) {
    return pImpl_->negotiateQuality(clientMaxWidth, clientMaxHeight, clientSupportsHEVC);
}

void QualityManager::updateBandwidth(double mbps) {
    pImpl_->updateBandwidth(mbps);
}

double QualityManager::getEstimatedBandwidth() const {
    return pImpl_->getEstimatedBandwidth();
}

int QualityManager::getRecommendedVideoBitrate() const {
    return pImpl_->getRecommendedVideoBitrate();
}

int QualityManager::getRecommendedAudioBitrate() const {
    return pImpl_->getRecommendedAudioBitrate();
}

} // namespace imac_airplay
