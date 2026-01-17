#pragma once

#include <cstdint>
#include <vector>
#include <memory>

namespace imac_airplay {

/**
 * FairPlay - Handles FairPlay DRM handshake for AirPlay
 * 
 * Note: This is a basic implementation that allows non-DRM content
 * to be streamed. Full FairPlay would require Apple licensing.
 */
class FairPlay {
public:
    FairPlay();
    ~FairPlay();

    FairPlay(const FairPlay&) = delete;
    FairPlay& operator=(const FairPlay&) = delete;

    /**
     * Handle FairPlay setup request
     * @param request FairPlay setup data from client
     * @return Response data to send back
     */
    std::vector<uint8_t> handleSetup(const std::vector<uint8_t>& request);

    /**
     * Decrypt FairPlay-encrypted data
     * @param data Encrypted data
     * @return Decrypted data
     */
    std::vector<uint8_t> decrypt(const std::vector<uint8_t>& data);

    /**
     * Check if FairPlay handshake is complete
     */
    bool isSetupComplete() const;

    /**
     * Get the decryption key (after setup)
     */
    std::vector<uint8_t> getDecryptionKey() const;

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
