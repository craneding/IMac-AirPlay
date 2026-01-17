#include "rtsp_server.h"

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>

#include <atomic>
#include <thread>
#include <mutex>
#include <vector>
#include <map>
#include <algorithm>

namespace imac_airplay {

class RtspServer::Impl {
public:
    Impl() : serverFd_(-1), port_(0), running_(false) {}

    ~Impl() {
        stop();
    }

    bool start(int port) {
        if (running_) {
            return true;
        }

        // Create socket
        serverFd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (serverFd_ < 0) {
            return false;
        }

        // Set socket options
        int opt = 1;
        setsockopt(serverFd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        // Make socket non-blocking
        int flags = fcntl(serverFd_, F_GETFL, 0);
        fcntl(serverFd_, F_SETFL, flags | O_NONBLOCK);

        // Bind
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(port);

        if (bind(serverFd_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(serverFd_);
            serverFd_ = -1;
            return false;
        }

        // Listen
        if (listen(serverFd_, 5) < 0) {
            close(serverFd_);
            serverFd_ = -1;
            return false;
        }

        // Get actual port (in case port was 0)
        socklen_t addrLen = sizeof(addr);
        getsockname(serverFd_, (struct sockaddr*)&addr, &addrLen);
        port_ = ntohs(addr.sin_port);

        // Start accept thread
        running_ = true;
        acceptThread_ = std::thread([this]() {
            acceptLoop();
        });

        return true;
    }

    void stop() {
        if (!running_) {
            return;
        }

        running_ = false;

        // Close server socket to unblock accept
        if (serverFd_ >= 0) {
            close(serverFd_);
            serverFd_ = -1;
        }

        if (acceptThread_.joinable()) {
            acceptThread_.join();
        }

        // Close all client connections
        std::lock_guard<std::mutex> lock(clientsMutex_);
        for (int fd : clientFds_) {
            close(fd);
        }
        clientFds_.clear();
    }

    bool isRunning() const {
        return running_;
    }

    void setHandler(const std::string& method, RtspHandler handler) {
        std::lock_guard<std::mutex> lock(handlersMutex_);
        handlers_[method] = std::move(handler);
    }

    void setDefaultHandler(RtspHandler handler) {
        std::lock_guard<std::mutex> lock(handlersMutex_);
        defaultHandler_ = std::move(handler);
    }

    int getPort() const {
        return port_;
    }

private:
    void acceptLoop() {
        while (running_) {
            struct pollfd pfd;
            pfd.fd = serverFd_;
            pfd.events = POLLIN;

            int ret = poll(&pfd, 1, 100); // 100ms timeout
            if (ret <= 0) {
                continue;
            }

            struct sockaddr_in clientAddr;
            socklen_t clientAddrLen = sizeof(clientAddr);
            int clientFd = accept(serverFd_, (struct sockaddr*)&clientAddr, &clientAddrLen);
            
            if (clientFd < 0) {
                continue;
            }

            // Add to client list
            {
                std::lock_guard<std::mutex> lock(clientsMutex_);
                clientFds_.push_back(clientFd);
            }

            // Start client handler thread
            std::thread([this, clientFd]() {
                handleClient(clientFd);
            }).detach();
        }
    }

    void handleClient(int clientFd) {
        HttpParser parser;
        uint8_t buffer[8192];

        while (running_) {
            struct pollfd pfd;
            pfd.fd = clientFd;
            pfd.events = POLLIN;

            int ret = poll(&pfd, 1, 100);
            if (ret < 0) {
                break;
            }
            if (ret == 0) {
                continue;
            }

            ssize_t bytesRead = recv(clientFd, buffer, sizeof(buffer), 0);
            if (bytesRead <= 0) {
                break;
            }

            if (parser.parse(buffer, bytesRead)) {
                // Request complete, handle it
                HttpResponse response = handleRequest(parser.getRequest());
                
                // Send response
                std::vector<uint8_t> responseData = response.serialize();
                send(clientFd, responseData.data(), responseData.size(), 0);
                
                // Reset parser for next request
                parser.reset();
            }
        }

        // Remove from client list
        {
            std::lock_guard<std::mutex> lock(clientsMutex_);
            clientFds_.erase(
                std::remove(clientFds_.begin(), clientFds_.end(), clientFd),
                clientFds_.end()
            );
        }

        close(clientFd);
    }

    HttpResponse handleRequest(const HttpRequest& request) {
        std::lock_guard<std::mutex> lock(handlersMutex_);
        
        auto it = handlers_.find(request.method);
        if (it != handlers_.end()) {
            return it->second(request);
        }
        
        if (defaultHandler_) {
            return defaultHandler_(request);
        }

        // Default response for unhandled methods
        HttpResponse response;
        response.statusCode = 501;
        response.statusMessage = "Not Implemented";
        return response;
    }

    int serverFd_;
    int port_;
    std::atomic<bool> running_;
    
    std::thread acceptThread_;
    
    std::mutex clientsMutex_;
    std::vector<int> clientFds_;
    
    std::mutex handlersMutex_;
    std::map<std::string, RtspHandler> handlers_;
    RtspHandler defaultHandler_;
};

RtspServer::RtspServer() : pImpl_(std::make_unique<Impl>()) {}
RtspServer::~RtspServer() = default;

bool RtspServer::start(int port) {
    return pImpl_->start(port);
}

void RtspServer::stop() {
    pImpl_->stop();
}

bool RtspServer::isRunning() const {
    return pImpl_->isRunning();
}

void RtspServer::setHandler(const std::string& method, RtspHandler handler) {
    pImpl_->setHandler(method, std::move(handler));
}

void RtspServer::setDefaultHandler(RtspHandler handler) {
    pImpl_->setDefaultHandler(std::move(handler));
}

int RtspServer::getPort() const {
    return pImpl_->getPort();
}

} // namespace imac_airplay
