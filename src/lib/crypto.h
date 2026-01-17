#pragma once

#include <cstdint>
#include <vector>
#include <string>
#include <memory>

namespace imac_airplay {

/**
 * Crypto utilities for AirPlay protocol
 * 
 * Implements:
 * - Curve25519 key exchange
 * - Ed25519 signatures
 * - AES-CTR and AES-CBC encryption/decryption
 * - SRP (Secure Remote Password) for pairing
 */
class Crypto {
public:
    Crypto();
    ~Crypto();

    // Key pair generation
    struct KeyPair {
        std::vector<uint8_t> publicKey;
        std::vector<uint8_t> privateKey;
    };

    /**
     * Generate Curve25519 key pair for key exchange
     */
    static KeyPair generateCurve25519KeyPair();

    /**
     * Generate Ed25519 key pair for signing
     */
    static KeyPair generateEd25519KeyPair();

    /**
     * Compute Curve25519 shared secret
     */
    static std::vector<uint8_t> curve25519SharedSecret(
        const std::vector<uint8_t>& privateKey,
        const std::vector<uint8_t>& peerPublicKey);

    /**
     * Sign data with Ed25519
     */
    static std::vector<uint8_t> ed25519Sign(
        const std::vector<uint8_t>& privateKey,
        const std::vector<uint8_t>& message);

    /**
     * Verify Ed25519 signature
     */
    static bool ed25519Verify(
        const std::vector<uint8_t>& publicKey,
        const std::vector<uint8_t>& message,
        const std::vector<uint8_t>& signature);

    /**
     * AES-CTR encryption
     */
    static std::vector<uint8_t> aesCtrEncrypt(
        const std::vector<uint8_t>& key,
        const std::vector<uint8_t>& iv,
        const std::vector<uint8_t>& data);

    /**
     * AES-CTR decryption (same as encrypt for CTR mode)
     */
    static std::vector<uint8_t> aesCtrDecrypt(
        const std::vector<uint8_t>& key,
        const std::vector<uint8_t>& iv,
        const std::vector<uint8_t>& data);

    /**
     * AES-CBC encryption
     */
    static std::vector<uint8_t> aesCbcEncrypt(
        const std::vector<uint8_t>& key,
        const std::vector<uint8_t>& iv,
        const std::vector<uint8_t>& data);

    /**
     * AES-CBC decryption
     */
    static std::vector<uint8_t> aesCbcDecrypt(
        const std::vector<uint8_t>& key,
        const std::vector<uint8_t>& iv,
        const std::vector<uint8_t>& data);

    /**
     * SHA-512 hash
     */
    static std::vector<uint8_t> sha512(const std::vector<uint8_t>& data);

    /**
     * HKDF (HMAC-based Key Derivation Function)
     */
    static std::vector<uint8_t> hkdf(
        const std::vector<uint8_t>& key,
        const std::vector<uint8_t>& salt,
        const std::vector<uint8_t>& info,
        size_t length);

    /**
     * Generate random bytes
     */
    static std::vector<uint8_t> randomBytes(size_t length);

    /**
     * Hex encoding/decoding utilities
     */
    static std::string toHex(const std::vector<uint8_t>& data);
    static std::vector<uint8_t> fromHex(const std::string& hex);

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
