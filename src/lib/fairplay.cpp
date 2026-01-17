#include "fairplay.h"
#include "crypto.h"

#include <cstring>

namespace imac_airplay {

// FairPlay SAP (Secure Association Protocol) implementation
// This is a simplified version that handles the basic handshake

class FairPlay::Impl {
public:
    Impl() : setupComplete_(false), stage_(0) {}

    ~Impl() = default;

    std::vector<uint8_t> handleSetup(const std::vector<uint8_t>& request) {
        if (request.size() < 4) {
            return {};
        }

        // FairPlay setup has multiple stages
        uint8_t type = request[0];
        uint8_t seq = request[1];

        std::vector<uint8_t> response;

        switch (type) {
            case 1: // Stage 1: Client hello
                response = handleStage1(request);
                break;
            case 3: // Stage 2: Key exchange
                response = handleStage2(request);
                break;
            case 5: // Stage 3: Verify
                response = handleStage3(request);
                break;
            default:
                break;
        }

        return response;
    }

    std::vector<uint8_t> decrypt(const std::vector<uint8_t>& data) {
        if (!setupComplete_ || aesKey_.empty()) {
            return data; // Return as-is if not set up
        }

        // Use the established AES key to decrypt
        return Crypto::aesCbcDecrypt(aesKey_, aesIv_, data);
    }

    bool isSetupComplete() const {
        return setupComplete_;
    }

    std::vector<uint8_t> getDecryptionKey() const {
        return aesKey_;
    }

private:
    std::vector<uint8_t> handleStage1(const std::vector<uint8_t>& request) {
        // Client sends initial request with mode
        stage_ = 1;

        // Generate our ephemeral key pair
        auto keyPair = Crypto::generateCurve25519KeyPair();
        ephemeralPrivateKey_ = keyPair.privateKey;
        ephemeralPublicKey_ = keyPair.publicKey;

        // Response format:
        // [0]: type (2 = response to stage 1)
        // [1]: sequence
        // [2-3]: reserved
        // [4-35]: our public key
        std::vector<uint8_t> response(4 + 32);
        response[0] = 2;
        response[1] = request[1];
        std::copy(ephemeralPublicKey_.begin(), ephemeralPublicKey_.end(), 
                  response.begin() + 4);

        return response;
    }

    std::vector<uint8_t> handleStage2(const std::vector<uint8_t>& request) {
        // Client sends their public key
        if (request.size() < 4 + 32) {
            return {};
        }

        stage_ = 2;

        // Extract client's public key
        clientPublicKey_.assign(request.begin() + 4, request.begin() + 36);

        // Compute shared secret
        sharedSecret_ = Crypto::curve25519SharedSecret(ephemeralPrivateKey_, 
                                                        clientPublicKey_);

        // Derive AES key from shared secret
        std::vector<uint8_t> salt = {'A', 'i', 'r', 'P', 'l', 'a', 'y'};
        std::vector<uint8_t> info = {'F', 'a', 'i', 'r', 'P', 'l', 'a', 'y'};
        
        auto derivedKey = Crypto::hkdf(sharedSecret_, salt, info, 32);
        aesKey_.assign(derivedKey.begin(), derivedKey.begin() + 16);
        aesIv_.assign(derivedKey.begin() + 16, derivedKey.begin() + 32);

        // Response format:
        // [0]: type (4 = response to stage 2)
        // [1]: sequence
        // [2-3]: reserved
        std::vector<uint8_t> response(4);
        response[0] = 4;
        response[1] = request[1];

        return response;
    }

    std::vector<uint8_t> handleStage3(const std::vector<uint8_t>& request) {
        // Verification stage
        stage_ = 3;
        setupComplete_ = true;

        // Response format:
        // [0]: type (6 = setup complete)
        // [1]: sequence
        // [2-3]: reserved
        std::vector<uint8_t> response(4);
        response[0] = 6;
        response[1] = request[1];

        return response;
    }

    bool setupComplete_;
    int stage_;

    std::vector<uint8_t> ephemeralPrivateKey_;
    std::vector<uint8_t> ephemeralPublicKey_;
    std::vector<uint8_t> clientPublicKey_;
    std::vector<uint8_t> sharedSecret_;
    std::vector<uint8_t> aesKey_;
    std::vector<uint8_t> aesIv_;
};

FairPlay::FairPlay() : pImpl_(std::make_unique<Impl>()) {}
FairPlay::~FairPlay() = default;

std::vector<uint8_t> FairPlay::handleSetup(const std::vector<uint8_t>& request) {
    return pImpl_->handleSetup(request);
}

std::vector<uint8_t> FairPlay::decrypt(const std::vector<uint8_t>& data) {
    return pImpl_->decrypt(data);
}

bool FairPlay::isSetupComplete() const {
    return pImpl_->isSetupComplete();
}

std::vector<uint8_t> FairPlay::getDecryptionKey() const {
    return pImpl_->getDecryptionKey();
}

} // namespace imac_airplay
