#pragma once

#include "airplay_server.h"
#include <memory>

namespace imac_airplay {

/**
 * QualityManager - Manages video/audio quality settings and adaptation
 * 
 * Features:
 * - Resolution negotiation
 * - Bandwidth estimation
 * - Adaptive quality adjustment
 */
class QualityManager {
public:
    QualityManager();
    ~QualityManager();

    QualityManager(const QualityManager&) = delete;
    QualityManager& operator=(const QualityManager&) = delete;

    /**
     * Set quality settings
     */
    void setSettings(const QualitySettings& settings);
    QualitySettings getSettings() const;

    /**
     * Get negotiated resolution for client
     * Based on client capabilities and our settings
     */
    struct NegotiatedQuality {
        int width;
        int height;
        int fps;
        bool hevc;
    };
    NegotiatedQuality negotiateQuality(int clientMaxWidth, int clientMaxHeight, 
                                        bool clientSupportsHEVC);

    /**
     * Update bandwidth estimate (for adaptive quality)
     */
    void updateBandwidth(double mbps);
    double getEstimatedBandwidth() const;

    /**
     * Get recommended bitrate based on resolution and bandwidth
     */
    int getRecommendedVideoBitrate() const;
    int getRecommendedAudioBitrate() const;

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
