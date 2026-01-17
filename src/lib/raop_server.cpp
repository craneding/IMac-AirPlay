#include "raop_server.h"
#include "rtsp_server.h"
#include "crypto.h"
#include "audio_decoder.h"

#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <poll.h>

#include <atomic>
#include <thread>
#include <mutex>

namespace imac_airplay {

class RaopServer::Impl {
public:
    Impl() : running_(false), volume_(1.0f), dataSocket_(-1) {
        rtspServer_ = std::make_unique<RtspServer>();
    }

    ~Impl() {
        stop();
    }

    bool start(int port) {
        if (running_) {
            return true;
        }

        port_ = port;

        // Setup RTSP handlers for RAOP
        setupHandlers();

        // Start RTSP server
        if (!rtspServer_->start(port)) {
            return false;
        }

        running_ = true;
        return true;
    }

    void stop() {
        if (!running_) {
            return;
        }

        running_ = false;
        rtspServer_->stop();

        if (dataSocket_ >= 0) {
            close(dataSocket_);
            dataSocket_ = -1;
        }

        if (audioThread_.joinable()) {
            audioThread_.join();
        }
    }

    bool isRunning() const {
        return running_;
    }

    void setAudioCallback(AudioDataCallback callback) {
        audioCallback_ = std::move(callback);
    }

    void setMetadataCallback(MetadataCallback callback) {
        metadataCallback_ = std::move(callback);
    }

    void setCoverArtCallback(CoverArtCallback callback) {
        coverArtCallback_ = std::move(callback);
    }

    void setVolume(float volume) {
        volume_ = std::max(0.0f, std::min(1.0f, volume));
    }

    float getVolume() const {
        return volume_;
    }

private:
    void setupHandlers() {
        // ANNOUNCE - start of audio stream
        rtspServer_->setHandler("ANNOUNCE", [this](const HttpRequest& req) {
            return handleAnnounce(req);
        });

        // SETUP - configure data ports
        rtspServer_->setHandler("SETUP", [this](const HttpRequest& req) {
            return handleSetup(req);
        });

        // RECORD - start playback
        rtspServer_->setHandler("RECORD", [this](const HttpRequest& req) {
            return handleRecord(req);
        });

        // SET_PARAMETER - metadata, volume, progress
        rtspServer_->setHandler("SET_PARAMETER", [this](const HttpRequest& req) {
            return handleSetParameter(req);
        });

        // FLUSH - clear buffer
        rtspServer_->setHandler("FLUSH", [this](const HttpRequest& req) {
            return handleFlush(req);
        });

        // TEARDOWN - end session
        rtspServer_->setHandler("TEARDOWN", [this](const HttpRequest& req) {
            return handleTeardown(req);
        });
    }

    HttpResponse handleAnnounce(const HttpRequest& req) {
        // Parse SDP to get codec info
        std::string sdp(req.body.begin(), req.body.end());
        
        // Extract codec from SDP (simplified parsing)
        if (sdp.find("AppleLossless") != std::string::npos) {
            currentCodec_ = "alac";
        } else {
            currentCodec_ = "aac";
        }

        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        return resp;
    }

    HttpResponse handleSetup(const HttpRequest& req) {
        // Create UDP socket for audio data
        dataSocket_ = socket(AF_INET, SOCK_DGRAM, 0);
        if (dataSocket_ < 0) {
            HttpResponse resp;
            resp.statusCode = 500;
            resp.statusMessage = "Internal Server Error";
            return resp;
        }

        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = 0;

        bind(dataSocket_, (struct sockaddr*)&addr, sizeof(addr));

        socklen_t addrLen = sizeof(addr);
        getsockname(dataSocket_, (struct sockaddr*)&addr, &addrLen);
        dataPort_ = ntohs(addr.sin_port);

        // Create control socket
        controlSocket_ = socket(AF_INET, SOCK_DGRAM, 0);
        struct sockaddr_in ctrlAddr;
        memset(&ctrlAddr, 0, sizeof(ctrlAddr));
        ctrlAddr.sin_family = AF_INET;
        ctrlAddr.sin_addr.s_addr = INADDR_ANY;
        ctrlAddr.sin_port = 0;
        bind(controlSocket_, (struct sockaddr*)&ctrlAddr, sizeof(ctrlAddr));
        
        socklen_t ctrlAddrLen = sizeof(ctrlAddr);
        getsockname(controlSocket_, (struct sockaddr*)&ctrlAddr, &ctrlAddrLen);
        controlPort_ = ntohs(ctrlAddr.sin_port);

        // Parse transport header and build response
        std::string transport = req.getHeader("Transport");
        
        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        resp.setHeader("Transport", "RTP/AVP/UDP;unicast;server_port=" + 
                       std::to_string(dataPort_) + "-" + 
                       std::to_string(controlPort_));
        resp.setHeader("Session", "1");
        
        return resp;
    }

    HttpResponse handleRecord(const HttpRequest& req) {
        // Start audio receiver thread
        audioThread_ = std::thread([this]() {
            receiveAudioLoop();
        });

        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        return resp;
    }

    HttpResponse handleSetParameter(const HttpRequest& req) {
        std::string contentType = req.getHeader("Content-Type");
        
        if (contentType.find("text/parameters") != std::string::npos) {
            // Volume or progress update
            std::string body(req.body.begin(), req.body.end());
            
            if (body.find("volume:") != std::string::npos) {
                // Parse volume value (dB, convert to linear)
                size_t pos = body.find("volume:");
                float dbVolume = std::stof(body.substr(pos + 7));
                // AirPlay volume is in dB, convert to linear
                if (dbVolume <= -144.0f) {
                    volume_ = 0.0f;
                } else {
                    volume_ = std::pow(10.0f, dbVolume / 20.0f);
                }
            }
        }
        else if (contentType.find("application/x-dmap-tagged") != std::string::npos) {
            // DMAP metadata
            parseMetadata(req.body);
        }
        else if (contentType.find("image/") != std::string::npos) {
            // Cover art
            if (coverArtCallback_) {
                coverArtCallback_(req.body.data(), req.body.size(), contentType);
            }
        }

        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        return resp;
    }

    HttpResponse handleFlush(const HttpRequest& req) {
        // Clear audio buffer
        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        return resp;
    }

    HttpResponse handleTeardown(const HttpRequest& req) {
        // Stop audio receiver
        if (dataSocket_ >= 0) {
            close(dataSocket_);
            dataSocket_ = -1;
        }

        HttpResponse resp;
        resp.statusCode = 200;
        resp.statusMessage = "OK";
        return resp;
    }

    void receiveAudioLoop() {
        uint8_t buffer[8192];
        
        while (running_ && dataSocket_ >= 0) {
            struct pollfd pfd;
            pfd.fd = dataSocket_;
            pfd.events = POLLIN;
            
            int ret = poll(&pfd, 1, 100);
            if (ret <= 0) {
                continue;
            }

            ssize_t bytesRead = recv(dataSocket_, buffer, sizeof(buffer), 0);
            if (bytesRead <= 0) {
                continue;
            }

            // Parse RTP packet
            if (bytesRead > 12) {
                const uint8_t* payload = buffer + 12;
                size_t payloadSize = bytesRead - 12;

                // Decrypt if encrypted
                if (!aesKey_.empty()) {
                    auto decrypted = Crypto::aesCbcDecrypt(aesKey_, aesIv_,
                        std::vector<uint8_t>(payload, payload + payloadSize));
                    
                    if (audioCallback_) {
                        audioCallback_(decrypted.data(), decrypted.size(), 44100, 2);
                    }
                } else {
                    if (audioCallback_) {
                        audioCallback_(payload, payloadSize, 44100, 2);
                    }
                }
            }
        }
    }

    void parseMetadata(const std::vector<uint8_t>& data) {
        // DMAP parsing (simplified)
        std::string title, artist, album;
        
        size_t i = 0;
        while (i + 8 <= data.size()) {
            std::string tag(reinterpret_cast<const char*>(&data[i]), 4);
            uint32_t len = (data[i+4] << 24) | (data[i+5] << 16) | 
                          (data[i+6] << 8) | data[i+7];
            i += 8;
            
            if (i + len > data.size()) break;
            
            std::string value(reinterpret_cast<const char*>(&data[i]), len);
            i += len;
            
            if (tag == "minm") {
                title = value;
            } else if (tag == "asar") {
                artist = value;
            } else if (tag == "asal") {
                album = value;
            }
        }

        if (metadataCallback_ && (!title.empty() || !artist.empty())) {
            metadataCallback_(title, artist, album);
        }
    }

    std::unique_ptr<RtspServer> rtspServer_;
    
    int port_ = 0;
    int dataPort_ = 0;
    int controlPort_ = 0;
    int dataSocket_ = -1;
    int controlSocket_ = -1;
    
    std::atomic<bool> running_;
    std::atomic<float> volume_;
    
    std::string currentCodec_;
    std::vector<uint8_t> aesKey_;
    std::vector<uint8_t> aesIv_;
    
    std::thread audioThread_;
    
    AudioDataCallback audioCallback_;
    MetadataCallback metadataCallback_;
    CoverArtCallback coverArtCallback_;
};

RaopServer::RaopServer() : pImpl_(std::make_unique<Impl>()) {}
RaopServer::~RaopServer() = default;

bool RaopServer::start(int port) {
    return pImpl_->start(port);
}

void RaopServer::stop() {
    pImpl_->stop();
}

bool RaopServer::isRunning() const {
    return pImpl_->isRunning();
}

void RaopServer::setAudioCallback(AudioDataCallback callback) {
    pImpl_->setAudioCallback(std::move(callback));
}

void RaopServer::setMetadataCallback(MetadataCallback callback) {
    pImpl_->setMetadataCallback(std::move(callback));
}

void RaopServer::setCoverArtCallback(CoverArtCallback callback) {
    pImpl_->setCoverArtCallback(std::move(callback));
}

void RaopServer::setVolume(float volume) {
    pImpl_->setVolume(volume);
}

float RaopServer::getVolume() const {
    return pImpl_->getVolume();
}

} // namespace imac_airplay
