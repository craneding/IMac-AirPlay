#include "crypto.h"

#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <openssl/kdf.h>
#include <openssl/err.h>
#include <openssl/core_names.h>

#include <stdexcept>
#include <sstream>
#include <iomanip>
#include <cstring>

namespace imac_airplay {

class Crypto::Impl {
public:
    Impl() = default;
    ~Impl() = default;
};

Crypto::Crypto() : pImpl_(std::make_unique<Impl>()) {}
Crypto::~Crypto() = default;

Crypto::KeyPair Crypto::generateCurve25519KeyPair() {
    KeyPair result;
    result.privateKey.resize(32);
    result.publicKey.resize(32);

    EVP_PKEY* pkey = nullptr;
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, nullptr);
    
    if (!ctx) {
        throw std::runtime_error("Failed to create EVP_PKEY_CTX for X25519");
    }

    if (EVP_PKEY_keygen_init(ctx) <= 0 ||
        EVP_PKEY_keygen(ctx, &pkey) <= 0) {
        EVP_PKEY_CTX_free(ctx);
        throw std::runtime_error("Failed to generate X25519 key pair");
    }

    size_t len = 32;
    EVP_PKEY_get_raw_private_key(pkey, result.privateKey.data(), &len);
    len = 32;
    EVP_PKEY_get_raw_public_key(pkey, result.publicKey.data(), &len);

    EVP_PKEY_free(pkey);
    EVP_PKEY_CTX_free(ctx);

    return result;
}

Crypto::KeyPair Crypto::generateEd25519KeyPair() {
    KeyPair result;
    result.privateKey.resize(64); // Ed25519 private key is 64 bytes (seed + public)
    result.publicKey.resize(32);

    EVP_PKEY* pkey = nullptr;
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, nullptr);
    
    if (!ctx) {
        throw std::runtime_error("Failed to create EVP_PKEY_CTX for Ed25519");
    }

    if (EVP_PKEY_keygen_init(ctx) <= 0 ||
        EVP_PKEY_keygen(ctx, &pkey) <= 0) {
        EVP_PKEY_CTX_free(ctx);
        throw std::runtime_error("Failed to generate Ed25519 key pair");
    }

    size_t len = 64;
    EVP_PKEY_get_raw_private_key(pkey, result.privateKey.data(), &len);
    result.privateKey.resize(len);
    
    len = 32;
    EVP_PKEY_get_raw_public_key(pkey, result.publicKey.data(), &len);

    EVP_PKEY_free(pkey);
    EVP_PKEY_CTX_free(ctx);

    return result;
}

std::vector<uint8_t> Crypto::curve25519SharedSecret(
    const std::vector<uint8_t>& privateKey,
    const std::vector<uint8_t>& peerPublicKey) {
    
    std::vector<uint8_t> result(32);

    // Create our private key from raw bytes
    EVP_PKEY* myKey = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr,
                                                    privateKey.data(), privateKey.size());
    if (!myKey) {
        throw std::runtime_error("Failed to create private key");
    }

    // Create peer public key from raw bytes
    EVP_PKEY* peerKey = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, nullptr,
                                                     peerPublicKey.data(), peerPublicKey.size());
    if (!peerKey) {
        EVP_PKEY_free(myKey);
        throw std::runtime_error("Failed to create peer public key");
    }

    // Derive shared secret
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new(myKey, nullptr);
    if (!ctx) {
        EVP_PKEY_free(myKey);
        EVP_PKEY_free(peerKey);
        throw std::runtime_error("Failed to create derivation context");
    }

    size_t secretLen = 32;
    if (EVP_PKEY_derive_init(ctx) <= 0 ||
        EVP_PKEY_derive_set_peer(ctx, peerKey) <= 0 ||
        EVP_PKEY_derive(ctx, result.data(), &secretLen) <= 0) {
        EVP_PKEY_CTX_free(ctx);
        EVP_PKEY_free(myKey);
        EVP_PKEY_free(peerKey);
        throw std::runtime_error("Failed to derive shared secret");
    }

    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(myKey);
    EVP_PKEY_free(peerKey);

    return result;
}

std::vector<uint8_t> Crypto::ed25519Sign(
    const std::vector<uint8_t>& privateKey,
    const std::vector<uint8_t>& message) {
    
    std::vector<uint8_t> signature(64);

    EVP_PKEY* pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, nullptr,
                                                   privateKey.data(), privateKey.size());
    if (!pkey) {
        throw std::runtime_error("Failed to create Ed25519 private key");
    }

    EVP_MD_CTX* mdCtx = EVP_MD_CTX_new();
    if (!mdCtx) {
        EVP_PKEY_free(pkey);
        throw std::runtime_error("Failed to create MD context");
    }

    size_t sigLen = 64;
    if (EVP_DigestSignInit(mdCtx, nullptr, nullptr, nullptr, pkey) <= 0 ||
        EVP_DigestSign(mdCtx, signature.data(), &sigLen, message.data(), message.size()) <= 0) {
        EVP_MD_CTX_free(mdCtx);
        EVP_PKEY_free(pkey);
        throw std::runtime_error("Failed to sign message");
    }

    EVP_MD_CTX_free(mdCtx);
    EVP_PKEY_free(pkey);

    signature.resize(sigLen);
    return signature;
}

bool Crypto::ed25519Verify(
    const std::vector<uint8_t>& publicKey,
    const std::vector<uint8_t>& message,
    const std::vector<uint8_t>& signature) {
    
    EVP_PKEY* pkey = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr,
                                                  publicKey.data(), publicKey.size());
    if (!pkey) {
        return false;
    }

    EVP_MD_CTX* mdCtx = EVP_MD_CTX_new();
    if (!mdCtx) {
        EVP_PKEY_free(pkey);
        return false;
    }

    int result = 0;
    if (EVP_DigestVerifyInit(mdCtx, nullptr, nullptr, nullptr, pkey) > 0) {
        result = EVP_DigestVerify(mdCtx, signature.data(), signature.size(),
                                  message.data(), message.size());
    }

    EVP_MD_CTX_free(mdCtx);
    EVP_PKEY_free(pkey);

    return result == 1;
}

std::vector<uint8_t> Crypto::aesCtrEncrypt(
    const std::vector<uint8_t>& key,
    const std::vector<uint8_t>& iv,
    const std::vector<uint8_t>& data) {
    
    std::vector<uint8_t> result(data.size() + EVP_MAX_BLOCK_LENGTH);
    int outLen = 0;
    int finalLen = 0;

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) {
        throw std::runtime_error("Failed to create cipher context");
    }

    const EVP_CIPHER* cipher = nullptr;
    if (key.size() == 16) {
        cipher = EVP_aes_128_ctr();
    } else if (key.size() == 32) {
        cipher = EVP_aes_256_ctr();
    } else {
        EVP_CIPHER_CTX_free(ctx);
        throw std::runtime_error("Invalid key size");
    }

    if (EVP_EncryptInit_ex(ctx, cipher, nullptr, key.data(), iv.data()) != 1 ||
        EVP_EncryptUpdate(ctx, result.data(), &outLen, data.data(), data.size()) != 1 ||
        EVP_EncryptFinal_ex(ctx, result.data() + outLen, &finalLen) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        throw std::runtime_error("AES-CTR encryption failed");
    }

    EVP_CIPHER_CTX_free(ctx);
    result.resize(outLen + finalLen);
    return result;
}

std::vector<uint8_t> Crypto::aesCtrDecrypt(
    const std::vector<uint8_t>& key,
    const std::vector<uint8_t>& iv,
    const std::vector<uint8_t>& data) {
    // CTR mode: encryption and decryption are the same
    return aesCtrEncrypt(key, iv, data);
}

std::vector<uint8_t> Crypto::aesCbcEncrypt(
    const std::vector<uint8_t>& key,
    const std::vector<uint8_t>& iv,
    const std::vector<uint8_t>& data) {
    
    std::vector<uint8_t> result(data.size() + EVP_MAX_BLOCK_LENGTH);
    int outLen = 0;
    int finalLen = 0;

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) {
        throw std::runtime_error("Failed to create cipher context");
    }

    const EVP_CIPHER* cipher = nullptr;
    if (key.size() == 16) {
        cipher = EVP_aes_128_cbc();
    } else if (key.size() == 32) {
        cipher = EVP_aes_256_cbc();
    } else {
        EVP_CIPHER_CTX_free(ctx);
        throw std::runtime_error("Invalid key size");
    }

    if (EVP_EncryptInit_ex(ctx, cipher, nullptr, key.data(), iv.data()) != 1 ||
        EVP_EncryptUpdate(ctx, result.data(), &outLen, data.data(), data.size()) != 1 ||
        EVP_EncryptFinal_ex(ctx, result.data() + outLen, &finalLen) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        throw std::runtime_error("AES-CBC encryption failed");
    }

    EVP_CIPHER_CTX_free(ctx);
    result.resize(outLen + finalLen);
    return result;
}

std::vector<uint8_t> Crypto::aesCbcDecrypt(
    const std::vector<uint8_t>& key,
    const std::vector<uint8_t>& iv,
    const std::vector<uint8_t>& data) {
    
    std::vector<uint8_t> result(data.size() + EVP_MAX_BLOCK_LENGTH);
    int outLen = 0;
    int finalLen = 0;

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) {
        throw std::runtime_error("Failed to create cipher context");
    }

    const EVP_CIPHER* cipher = nullptr;
    if (key.size() == 16) {
        cipher = EVP_aes_128_cbc();
    } else if (key.size() == 32) {
        cipher = EVP_aes_256_cbc();
    } else {
        EVP_CIPHER_CTX_free(ctx);
        throw std::runtime_error("Invalid key size");
    }

    if (EVP_DecryptInit_ex(ctx, cipher, nullptr, key.data(), iv.data()) != 1 ||
        EVP_DecryptUpdate(ctx, result.data(), &outLen, data.data(), data.size()) != 1 ||
        EVP_DecryptFinal_ex(ctx, result.data() + outLen, &finalLen) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        throw std::runtime_error("AES-CBC decryption failed");
    }

    EVP_CIPHER_CTX_free(ctx);
    result.resize(outLen + finalLen);
    return result;
}

std::vector<uint8_t> Crypto::sha512(const std::vector<uint8_t>& data) {
    std::vector<uint8_t> result(SHA512_DIGEST_LENGTH);
    SHA512(data.data(), data.size(), result.data());
    return result;
}

std::vector<uint8_t> Crypto::hkdf(
    const std::vector<uint8_t>& key,
    const std::vector<uint8_t>& salt,
    const std::vector<uint8_t>& info,
    size_t length) {
    
    std::vector<uint8_t> result(length);

    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, nullptr);
    if (!ctx) {
        throw std::runtime_error("Failed to create HKDF context");
    }

    if (EVP_PKEY_derive_init(ctx) <= 0 ||
        EVP_PKEY_CTX_set_hkdf_md(ctx, EVP_sha256()) <= 0 ||
        EVP_PKEY_CTX_set1_hkdf_salt(ctx, salt.data(), salt.size()) <= 0 ||
        EVP_PKEY_CTX_set1_hkdf_key(ctx, key.data(), key.size()) <= 0 ||
        EVP_PKEY_CTX_add1_hkdf_info(ctx, info.data(), info.size()) <= 0 ||
        EVP_PKEY_derive(ctx, result.data(), &length) <= 0) {
        EVP_PKEY_CTX_free(ctx);
        throw std::runtime_error("HKDF derivation failed");
    }

    EVP_PKEY_CTX_free(ctx);
    result.resize(length);
    return result;
}

std::vector<uint8_t> Crypto::randomBytes(size_t length) {
    std::vector<uint8_t> result(length);
    if (RAND_bytes(result.data(), length) != 1) {
        throw std::runtime_error("Failed to generate random bytes");
    }
    return result;
}

std::string Crypto::toHex(const std::vector<uint8_t>& data) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (uint8_t byte : data) {
        oss << std::setw(2) << static_cast<int>(byte);
    }
    return oss.str();
}

std::vector<uint8_t> Crypto::fromHex(const std::string& hex) {
    std::vector<uint8_t> result;
    result.reserve(hex.length() / 2);
    
    for (size_t i = 0; i < hex.length(); i += 2) {
        std::string byteStr = hex.substr(i, 2);
        uint8_t byte = static_cast<uint8_t>(std::stoul(byteStr, nullptr, 16));
        result.push_back(byte);
    }
    
    return result;
}

} // namespace imac_airplay
