/**
 * Unit tests for crypto functions
 */

#include "crypto.h"
#include <iostream>
#include <cassert>
#include <cstring>

using namespace imac_airplay;

void testCurve25519KeyGeneration() {
    std::cout << "Testing Curve25519 key generation... ";
    
    auto keyPair1 = Crypto::generateCurve25519KeyPair();
    auto keyPair2 = Crypto::generateCurve25519KeyPair();
    
    assert(keyPair1.publicKey.size() == 32);
    assert(keyPair1.privateKey.size() == 32);
    assert(keyPair2.publicKey.size() == 32);
    assert(keyPair2.privateKey.size() == 32);
    
    // Keys should be different
    assert(keyPair1.publicKey != keyPair2.publicKey);
    
    std::cout << "PASSED" << std::endl;
}

void testCurve25519KeyExchange() {
    std::cout << "Testing Curve25519 key exchange... ";
    
    auto alice = Crypto::generateCurve25519KeyPair();
    auto bob = Crypto::generateCurve25519KeyPair();
    
    // Compute shared secrets
    auto aliceShared = Crypto::curve25519SharedSecret(alice.privateKey, bob.publicKey);
    auto bobShared = Crypto::curve25519SharedSecret(bob.privateKey, alice.publicKey);
    
    assert(aliceShared.size() == 32);
    assert(bobShared.size() == 32);
    
    // Shared secrets should be equal
    assert(aliceShared == bobShared);
    
    std::cout << "PASSED" << std::endl;
}

void testEd25519Signing() {
    std::cout << "Testing Ed25519 signing... ";
    
    auto keyPair = Crypto::generateEd25519KeyPair();
    
    std::vector<uint8_t> message = {'H', 'e', 'l', 'l', 'o', ' ', 'W', 'o', 'r', 'l', 'd'};
    
    auto signature = Crypto::ed25519Sign(keyPair.privateKey, message);
    
    assert(signature.size() == 64);
    
    // Verify signature
    bool valid = Crypto::ed25519Verify(keyPair.publicKey, message, signature);
    assert(valid);
    
    // Modify message and verify fails
    message[0] = 'X';
    valid = Crypto::ed25519Verify(keyPair.publicKey, message, signature);
    assert(!valid);
    
    std::cout << "PASSED" << std::endl;
}

void testAesCtr() {
    std::cout << "Testing AES-CTR encryption/decryption... ";
    
    std::vector<uint8_t> key(16);
    std::vector<uint8_t> iv(16);
    std::vector<uint8_t> plaintext = {'T', 'e', 's', 't', ' ', 'm', 'e', 's', 's', 'a', 'g', 'e'};
    
    // Generate random key and IV
    key = Crypto::randomBytes(16);
    iv = Crypto::randomBytes(16);
    
    // Encrypt
    auto ciphertext = Crypto::aesCtrEncrypt(key, iv, plaintext);
    
    // Should be different from plaintext
    assert(ciphertext != plaintext);
    
    // Decrypt
    auto decrypted = Crypto::aesCtrDecrypt(key, iv, ciphertext);
    
    // Should match original
    assert(decrypted == plaintext);
    
    std::cout << "PASSED" << std::endl;
}

void testAesCbc() {
    std::cout << "Testing AES-CBC encryption/decryption... ";
    
    std::vector<uint8_t> key = Crypto::randomBytes(16);
    std::vector<uint8_t> iv = Crypto::randomBytes(16);
    std::vector<uint8_t> plaintext = {'T', 'e', 's', 't', ' ', 'm', 'e', 's', 's', 'a', 'g', 'e', '!', '!', '!', '!'};
    
    // Encrypt
    auto ciphertext = Crypto::aesCbcEncrypt(key, iv, plaintext);
    
    assert(ciphertext != plaintext);
    
    // Decrypt
    auto decrypted = Crypto::aesCbcDecrypt(key, iv, ciphertext);
    
    assert(decrypted == plaintext);
    
    std::cout << "PASSED" << std::endl;
}

void testSha512() {
    std::cout << "Testing SHA-512... ";
    
    std::vector<uint8_t> data = {'t', 'e', 's', 't'};
    
    auto hash = Crypto::sha512(data);
    
    assert(hash.size() == 64); // SHA-512 produces 64 bytes
    
    // Same input should produce same hash
    auto hash2 = Crypto::sha512(data);
    assert(hash == hash2);
    
    // Different input should produce different hash
    data[0] = 'T';
    auto hash3 = Crypto::sha512(data);
    assert(hash != hash3);
    
    std::cout << "PASSED" << std::endl;
}

void testHkdf() {
    std::cout << "Testing HKDF... ";
    
    std::vector<uint8_t> key = Crypto::randomBytes(32);
    std::vector<uint8_t> salt = {'s', 'a', 'l', 't'};
    std::vector<uint8_t> info = {'i', 'n', 'f', 'o'};
    
    auto derived1 = Crypto::hkdf(key, salt, info, 32);
    auto derived2 = Crypto::hkdf(key, salt, info, 32);
    
    // Same inputs should produce same output
    assert(derived1 == derived2);
    assert(derived1.size() == 32);
    
    // Different info should produce different output
    info[0] = 'I';
    auto derived3 = Crypto::hkdf(key, salt, info, 32);
    assert(derived1 != derived3);
    
    std::cout << "PASSED" << std::endl;
}

void testHexConversion() {
    std::cout << "Testing hex conversion... ";
    
    std::vector<uint8_t> data = {0x00, 0x11, 0x22, 0x33, 0xaa, 0xbb, 0xcc, 0xff};
    
    std::string hex = Crypto::toHex(data);
    assert(hex == "00112233aabbccff");
    
    auto restored = Crypto::fromHex(hex);
    assert(restored == data);
    
    std::cout << "PASSED" << std::endl;
}

int main() {
    std::cout << "\n=== Crypto Unit Tests ===\n\n";
    
    try {
        testCurve25519KeyGeneration();
        testCurve25519KeyExchange();
        testEd25519Signing();
        testAesCtr();
        testAesCbc();
        testSha512();
        testHkdf();
        testHexConversion();
        
        std::cout << "\n✅ All tests passed!\n" << std::endl;
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "\n❌ Test failed with exception: " << e.what() << std::endl;
        return 1;
    }
}
