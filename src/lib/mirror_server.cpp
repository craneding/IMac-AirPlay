#include "mirror_server.h"
#include "rtsp_server.h"
#include "crypto.h"
#include "fairplay.h"

#include <plist/plist.h>

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <poll.h>

#include <atomic>
#include <thread>
#include <mutex>
#include <vector>
#include <map>
#include <sstream>

namespace imac_airplay {

class MirrorServer::Impl {
public:
    Impl() : running_(false), connected_(false), 
             maxWidth_(3840), maxHeight_(2160), hevcEnabled_(true) {
        rtspServer_ = std::make_unique<RtspServer>();
        fairplay_ = std::make_unique<FairPlay>();
    }

    ~Impl() {
        stop();
    }

    bool start(int port) {
        if (running_) {
            return true;
        }

        port_ = port;

        // Generate server keys
        serverKeys_ = Crypto::generateCurve25519KeyPair();
        edKeys_ = Crypto::generateEd25519KeyPair();

        // Setup RTSP handlers
        setupRtspHandlers();

        // Start RTSP server
        if (!rtspServer_->start(port)) {
            return false;
        }

        // Start data receiver threads
        running_ = true;

        return true;
    }

    void stop() {
        if (!running_) {
            return;
        }

        running_ = false;
        connected_ = false;

        rtspServer_->stop();

        // Close data sockets
        if (videoSocket_ >= 0) {
            close(videoSocket_);
            videoSocket_ = -1;
        }
        if (audioSocket_ >= 0) {
            close(audioSocket_);
            audioSocket_ = -1;
        }

        if (videoThread_.joinable()) {
            videoThread_.join();
        }
        if (audioThread_.joinable()) {
            audioThread_.join();
        }
    }

    bool isRunning() const {
        return running_;
    }

    bool isConnected() const {
        return connected_;
    }

    ClientInfo getClientInfo() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return clientInfo_;
    }

    void setVideoCallback(VideoCallback callback) {
        videoCallback_ = std::move(callback);
    }

    void setAudioCallback(AudioCallback callback) {
        audioCallback_ = std::move(callback);
    }

    void setConnectionCallback(MirrorConnectionCallback callback) {
        connectionCallback_ = std::move(callback);
    }

    void setDisconnectionCallback(MirrorDisconnectionCallback callback) {
        disconnectionCallback_ = std::move(callback);
    }

    void setMaxResolution(int width, int height) {
        maxWidth_ = width;
        maxHeight_ = height;
    }

    void setHEVCEnabled(bool enabled) {
        hevcEnabled_ = enabled;
    }

private:
    void setupRtspHandlers() {
        // OPTIONS handler
        rtspServer_->setHandler("OPTIONS", [this](const HttpRequest& req) {
            return handleOptions(req);
        });

        // GET /info handler
        rtspServer_->setHandler("GET", [this](const HttpRequest& req) {
            if (req.path == "/info") {
                return handleGetInfo(req);
            }
            HttpResponse resp;
            resp.statusCode = 404;
            resp.statusMessage = "Not Found";
            return resp;
        });

        // POST handlers for pairing and setup
        rtspServer_->setHandler("POST", [this](const HttpRequest& req) {
            if (req.path == "/pair-setup") {
                return handlePairSetup(req);
            } else if (req.path == "/pair-verify") {
                return handlePairVerify(req);
            } else if (req.path == "/fp-setup") {
                return handleFairPlaySetup(req);
            }
            HttpResponse resp;
            resp.statusCode = 404;
            resp.statusMessage = "Not Found";
            return resp;
        });

        // SETUP handler
        rtspServer_->setHandler("SETUP", [this](const HttpRequest& req) {
            return handleSetup(req);
        });

        // RECORD handler
        rtspServer_->setHandler("RECORD", [this](const HttpRequest& req) {
            return handleRecord(req);
        });

        // GET_PARAMETER / SET_PARAMETER
        rtspServer_->setHandler("GET_PARAMETER", [this](const HttpRequest& req) {
            return handleGetParameter(req);
        });

        rtspServer_->setHandler("SET_PARAMETER", [this](const HttpRequest& req) {
            return handleSetParameter(req);
        });

        // TEARDOWN handler
        rtspServer_->setHandler("TEARDOWN", [this](const HttpRequest& req) {
            return handleTeardown(req);
        });
    }

    HttpResponse handleOptions(const HttpRequest& req) {
        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        resp.setHeader("Public", "ANNOUNCE, SETUP, RECORD, PAUSE, FLUSH, TEARDOWN, "
                                 "OPTIONS, GET_PARAMETER, SET_PARAMETER, POST, GET");
        return resp;
    }

    HttpResponse handleGetInfo(const HttpRequest& req) {
        HttpResponse resp;
        
        // Build info plist
        plist_t info = plist_new_dict();
        
        // Device info
        plist_dict_set_item(info, "deviceID", plist_new_string(deviceId_.c_str()));
        plist_dict_set_item(info, "model", plist_new_string("AppleTV6,2"));
        plist_dict_set_item(info, "name", plist_new_string("iMac-AirPlay"));
        plist_dict_set_item(info, "osBuildVersion", plist_new_string("17K795"));
        plist_dict_set_item(info, "osVersion", plist_new_string("11.4.1"));
        
        // Features
        plist_dict_set_item(info, "features", plist_new_uint(0x5A7FFFF7));
        plist_dict_set_item(info, "statusFlags", plist_new_uint(0x44));
        
        // Resolution capabilities
        plist_t displays = plist_new_array();
        plist_t display = plist_new_dict();
        plist_dict_set_item(display, "widthPixels", plist_new_uint(maxWidth_));
        plist_dict_set_item(display, "heightPixels", plist_new_uint(maxHeight_));
        plist_dict_set_item(display, "refreshRate", plist_new_real(60.0));
        plist_array_append_item(displays, display);
        plist_dict_set_item(info, "displays", displays);
        
        // Serialize to binary plist
        char* plistData = nullptr;
        uint32_t plistSize = 0;
        plist_to_bin(info, &plistData, &plistSize);
        
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        resp.setHeader("Content-Type", "application/x-apple-binary-plist");
        resp.body.assign(reinterpret_cast<uint8_t*>(plistData), 
                        reinterpret_cast<uint8_t*>(plistData) + plistSize);
        resp.setHeader("Content-Length", std::to_string(plistSize));
        
        plist_free(info);
        free(plistData);
        
        return resp;
    }

    HttpResponse handlePairSetup(const HttpRequest& req) {
        // Simplified pairing - in production this would implement full SRP
        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        // Return empty response for now - full SRP would be implemented here
        return resp;
    }

    HttpResponse handlePairVerify(const HttpRequest& req) {
        // Parse client's public key from request body
        if (req.body.size() >= 4) {
            // Extract stage from first byte
            uint8_t stage = req.body[0];
            
            if (stage == 1 && req.body.size() >= 36) {
                // Stage 1: Client sends public key
                clientPublicKey_.assign(req.body.begin() + 4, req.body.begin() + 36);
                
                // Compute shared secret
                sharedSecret_ = Crypto::curve25519SharedSecret(serverKeys_.privateKey, 
                                                                clientPublicKey_);
                
                // Build response with our public key and signature
                HttpResponse resp;
                resp.statusCode = 200;
                resp.statusMessage = "OK";
                resp.body.push_back(2); // Stage 2
                resp.body.insert(resp.body.end(), 
                               serverKeys_.publicKey.begin(), 
                               serverKeys_.publicKey.end());
                return resp;
            }
            else if (stage == 3) {
                // Stage 3: Verification complete
                HttpResponse resp;
                resp.statusCode = 200;
                resp.statusMessage = "OK";
                return resp;
            }
        }

        HttpResponse resp;
        resp.statusCode = 400;
        resp.statusMessage = "Bad Request";
        return resp;
    }

    HttpResponse handleFairPlaySetup(const HttpRequest& req) {
        // FairPlay setup - delegate to FairPlay handler
        auto response = fairplay_->handleSetup(req.body);
        
        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        resp.body = response;
        resp.setHeader("Content-Type", "application/octet-stream");
        return resp;
    }

    HttpResponse handleSetup(const HttpRequest& req) {
        // Parse setup request (contains stream configuration)
        plist_t setup = nullptr;
        plist_from_bin(reinterpret_cast<const char*>(req.body.data()), 
                      req.body.size(), &setup);
        
        if (!setup) {
            HttpResponse resp;
            resp.statusCode = 400;
            resp.statusMessage = "Bad Request";
            return resp;
        }

        // Get stream type
        plist_t streamsNode = plist_dict_get_item(setup, "streams");
        if (streamsNode && plist_get_node_type(streamsNode) == PLIST_ARRAY) {
            plist_t streamNode = plist_array_get_item(streamsNode, 0);
            if (streamNode) {
                plist_t typeNode = plist_dict_get_item(streamNode, "type");
                if (typeNode) {
                    uint64_t streamType = 0;
                    plist_get_uint_val(typeNode, &streamType);
                    
                    // Type 110 = screen mirroring video, 96 = audio
                    if (streamType == 110) {
                        setupVideoStream();
                    } else if (streamType == 96) {
                        setupAudioStream();
                    }
                }
            }
        }

        // Build response with allocated ports
        plist_t response = plist_new_dict();
        
        plist_t streams = plist_new_array();
        plist_t stream = plist_new_dict();
        plist_dict_set_item(stream, "dataPort", plist_new_uint(videoPort_));
        plist_dict_set_item(stream, "type", plist_new_uint(110));
        plist_array_append_item(streams, stream);
        plist_dict_set_item(response, "streams", streams);
        
        char* plistData = nullptr;
        uint32_t plistSize = 0;
        plist_to_bin(response, &plistData, &plistSize);
        
        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        resp.setHeader("Content-Type", "application/x-apple-binary-plist");
        resp.body.assign(reinterpret_cast<uint8_t*>(plistData), 
                        reinterpret_cast<uint8_t*>(plistData) + plistSize);
        
        plist_free(response);
        plist_free(setup);
        free(plistData);
        
        return resp;
    }

    HttpResponse handleRecord(const HttpRequest& req) {
        // Client is starting to stream
        connected_ = true;
        
        // Parse client info from headers
        {
            std::lock_guard<std::mutex> lock(mutex_);
            clientInfo_.name = req.getHeader("X-Apple-Device-Name");
            clientInfo_.id = req.getHeader("X-Apple-Device-ID");
            clientInfo_.model = req.getHeader("X-Apple-Model");
        }

        if (connectionCallback_) {
            connectionCallback_(clientInfo_);
        }

        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        return resp;
    }

    HttpResponse handleGetParameter(const HttpRequest& req) {
        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        return resp;
    }

    HttpResponse handleSetParameter(const HttpRequest& req) {
        // Handle various parameters (volume, progress, etc.)
        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        return resp;
    }

    HttpResponse handleTeardown(const HttpRequest& req) {
        // Client is disconnecting
        connected_ = false;
        
        if (disconnectionCallback_) {
            disconnectionCallback_();
        }

        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        return resp;
    }

    void setupVideoStream() {
        // Create UDP socket for video data
        videoSocket_ = socket(AF_INET, SOCK_DGRAM, 0);
        if (videoSocket_ < 0) {
            return;
        }

        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = 0; // Let OS assign port

        if (bind(videoSocket_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(videoSocket_);
            videoSocket_ = -1;
            return;
        }

        // Get assigned port
        socklen_t addrLen = sizeof(addr);
        getsockname(videoSocket_, (struct sockaddr*)&addr, &addrLen);
        videoPort_ = ntohs(addr.sin_port);

        // Start video receiver thread
        videoThread_ = std::thread([this]() {
            receiveVideoLoop();
        });
    }

    void setupAudioStream() {
        // Create UDP socket for audio data
        audioSocket_ = socket(AF_INET, SOCK_DGRAM, 0);
        if (audioSocket_ < 0) {
            return;
        }

        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = 0;

        if (bind(audioSocket_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(audioSocket_);
            audioSocket_ = -1;
            return;
        }

        socklen_t addrLen = sizeof(addr);
        getsockname(audioSocket_, (struct sockaddr*)&addr, &addrLen);
        audioPort_ = ntohs(addr.sin_port);

        // Start audio receiver thread
        audioThread_ = std::thread([this]() {
            receiveAudioLoop();
        });
    }

    void receiveVideoLoop() {
        uint8_t buffer[65536];
        
        while (running_) {
            struct pollfd pfd;
            pfd.fd = videoSocket_;
            pfd.events = POLLIN;
            
            int ret = poll(&pfd, 1, 100);
            if (ret <= 0) {
                continue;
            }

            struct sockaddr_in srcAddr;
            socklen_t srcAddrLen = sizeof(srcAddr);
            
            ssize_t bytesRead = recvfrom(videoSocket_, buffer, sizeof(buffer), 0,
                                         (struct sockaddr*)&srcAddr, &srcAddrLen);
            
            if (bytesRead <= 0) {
                continue;
            }

            // Parse RTP packet and extract video data
            if (bytesRead > 12) {
                // Skip RTP header (12 bytes minimum)
                const uint8_t* payload = buffer + 12;
                size_t payloadSize = bytesRead - 12;
                
                // Check for extension header
                if (buffer[0] & 0x10) {
                    // Extension present
                    if (payloadSize >= 4) {
                        uint16_t extLen = (buffer[14] << 8) | buffer[15];
                        size_t extBytes = (extLen + 1) * 4;
                        if (payloadSize > extBytes) {
                            payload += extBytes;
                            payloadSize -= extBytes;
                        }
                    }
                }

                // Decrypt if encrypted
                std::vector<uint8_t> decrypted;
                if (!sharedSecret_.empty()) {
                    decrypted = Crypto::aesCtrDecrypt(
                        std::vector<uint8_t>(sharedSecret_.begin(), sharedSecret_.begin() + 16),
                        std::vector<uint8_t>(16, 0), // IV from packet
                        std::vector<uint8_t>(payload, payload + payloadSize)
                    );
                    payload = decrypted.data();
                    payloadSize = decrypted.size();
                }

                // Build frame info
                VideoFrameInfo info;
                info.codec = hevcEnabled_ ? VideoCodec::H265 : VideoCodec::H264;
                // Extract timestamp from RTP header
                uint32_t timestamp = (buffer[4] << 24) | (buffer[5] << 16) | 
                                    (buffer[6] << 8) | buffer[7];
                info.pts = timestamp;

                if (videoCallback_) {
                    videoCallback_(payload, payloadSize, info);
                }
            }
        }
    }

    void receiveAudioLoop() {
        uint8_t buffer[8192];
        
        while (running_) {
            struct pollfd pfd;
            pfd.fd = audioSocket_;
            pfd.events = POLLIN;
            
            int ret = poll(&pfd, 1, 100);
            if (ret <= 0) {
                continue;
            }

            struct sockaddr_in srcAddr;
            socklen_t srcAddrLen = sizeof(srcAddr);
            
            ssize_t bytesRead = recvfrom(audioSocket_, buffer, sizeof(buffer), 0,
                                         (struct sockaddr*)&srcAddr, &srcAddrLen);
            
            if (bytesRead <= 0) {
                continue;
            }

            // Parse RTP packet
            if (bytesRead > 12) {
                const uint8_t* payload = buffer + 12;
                size_t payloadSize = bytesRead - 12;

                // Decrypt if needed
                std::vector<uint8_t> decrypted;
                if (!sharedSecret_.empty()) {
                    decrypted = Crypto::aesCtrDecrypt(
                        std::vector<uint8_t>(sharedSecret_.begin(), sharedSecret_.begin() + 16),
                        std::vector<uint8_t>(16, 0),
                        std::vector<uint8_t>(payload, payload + payloadSize)
                    );
                    payload = decrypted.data();
                    payloadSize = decrypted.size();
                }

                AudioSampleInfo info;
                info.codec = AudioCodec::AAC;
                info.sampleRate = 44100;
                info.channels = 2;
                
                uint32_t timestamp = (buffer[4] << 24) | (buffer[5] << 16) | 
                                    (buffer[6] << 8) | buffer[7];
                info.pts = timestamp;

                if (audioCallback_) {
                    audioCallback_(payload, payloadSize, info);
                }
            }
        }
    }

    std::unique_ptr<RtspServer> rtspServer_;
    std::unique_ptr<FairPlay> fairplay_;
    
    Crypto::KeyPair serverKeys_;
    Crypto::KeyPair edKeys_;
    std::vector<uint8_t> clientPublicKey_;
    std::vector<uint8_t> sharedSecret_;
    
    int port_ = 0;
    int videoPort_ = 0;
    int audioPort_ = 0;
    int videoSocket_ = -1;
    int audioSocket_ = -1;
    
    std::atomic<bool> running_;
    std::atomic<bool> connected_;
    
    int maxWidth_;
    int maxHeight_;
    bool hevcEnabled_;
    
    std::string deviceId_ = "AA:BB:CC:DD:EE:FF";
    ClientInfo clientInfo_;
    mutable std::mutex mutex_;
    
    std::thread videoThread_;
    std::thread audioThread_;
    
    VideoCallback videoCallback_;
    AudioCallback audioCallback_;
    MirrorConnectionCallback connectionCallback_;
    MirrorDisconnectionCallback disconnectionCallback_;
};

MirrorServer::MirrorServer() : pImpl_(std::make_unique<Impl>()) {}
MirrorServer::~MirrorServer() = default;

bool MirrorServer::start(int port) {
    return pImpl_->start(port);
}

void MirrorServer::stop() {
    pImpl_->stop();
}

bool MirrorServer::isRunning() const {
    return pImpl_->isRunning();
}

bool MirrorServer::isConnected() const {
    return pImpl_->isConnected();
}

ClientInfo MirrorServer::getClientInfo() const {
    return pImpl_->getClientInfo();
}

void MirrorServer::setVideoCallback(VideoCallback callback) {
    pImpl_->setVideoCallback(std::move(callback));
}

void MirrorServer::setAudioCallback(AudioCallback callback) {
    pImpl_->setAudioCallback(std::move(callback));
}

void MirrorServer::setConnectionCallback(MirrorConnectionCallback callback) {
    pImpl_->setConnectionCallback(std::move(callback));
}

void MirrorServer::setDisconnectionCallback(MirrorDisconnectionCallback callback) {
    pImpl_->setDisconnectionCallback(std::move(callback));
}

void MirrorServer::setMaxResolution(int width, int height) {
    pImpl_->setMaxResolution(width, height);
}

void MirrorServer::setHEVCEnabled(bool enabled) {
    pImpl_->setHEVCEnabled(enabled);
}

} // namespace imac_airplay
