#include "http_parser.h"

#include <sstream>
#include <algorithm>
#include <cctype>

namespace imac_airplay {

std::string HttpRequest::getHeader(const std::string& name) const {
    // Case-insensitive header lookup
    std::string lowerName = name;
    std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(), ::tolower);
    
    for (const auto& [key, value] : headers) {
        std::string lowerKey = key;
        std::transform(lowerKey.begin(), lowerKey.end(), lowerKey.begin(), ::tolower);
        if (lowerKey == lowerName) {
            return value;
        }
    }
    return "";
}

int HttpRequest::getContentLength() const {
    std::string value = getHeader("Content-Length");
    if (value.empty()) {
        return 0;
    }
    return std::stoi(value);
}

void HttpResponse::setHeader(const std::string& name, const std::string& value) {
    headers[name] = value;
}

void HttpResponse::setBody(const std::string& content) {
    body.assign(content.begin(), content.end());
    headers["Content-Length"] = std::to_string(body.size());
}

void HttpResponse::setBody(const std::vector<uint8_t>& content) {
    body = content;
    headers["Content-Length"] = std::to_string(body.size());
}

std::vector<uint8_t> HttpResponse::serialize() const {
    std::ostringstream oss;
    
    // Status line
    oss << "RTSP/1.0 " << statusCode << " " << statusMessage << "\r\n";
    
    // Headers
    for (const auto& [name, value] : headers) {
        oss << name << ": " << value << "\r\n";
    }
    
    // End of headers
    oss << "\r\n";
    
    std::string headerStr = oss.str();
    std::vector<uint8_t> result(headerStr.begin(), headerStr.end());
    
    // Append body
    result.insert(result.end(), body.begin(), body.end());
    
    return result;
}

class HttpParser::Impl {
public:
    Impl() : state_(State::RequestLine), contentLength_(0), complete_(false) {}

    bool parse(const uint8_t* data, size_t length) {
        buffer_.insert(buffer_.end(), data, data + length);
        
        while (!complete_ && processBuffer()) {
            // Continue processing
        }
        
        return complete_;
    }

    const HttpRequest& getRequest() const {
        return request_;
    }

    void reset() {
        request_ = HttpRequest();
        buffer_.clear();
        state_ = State::RequestLine;
        contentLength_ = 0;
        complete_ = false;
    }

    bool isComplete() const {
        return complete_;
    }

private:
    enum class State {
        RequestLine,
        Headers,
        Body
    };

    bool processBuffer() {
        switch (state_) {
            case State::RequestLine:
                return parseRequestLine();
            case State::Headers:
                return parseHeaders();
            case State::Body:
                return parseBody();
        }
        return false;
    }

    bool parseRequestLine() {
        // Look for end of line
        auto it = std::search(buffer_.begin(), buffer_.end(),
                              std::begin("\r\n"), std::end("\r\n") - 1);
        if (it == buffer_.end()) {
            return false;
        }

        std::string line(buffer_.begin(), it);
        buffer_.erase(buffer_.begin(), it + 2);

        // Parse: METHOD path VERSION
        std::istringstream iss(line);
        iss >> request_.method >> request_.path >> request_.version;

        state_ = State::Headers;
        return true;
    }

    bool parseHeaders() {
        while (true) {
            auto it = std::search(buffer_.begin(), buffer_.end(),
                                  std::begin("\r\n"), std::end("\r\n") - 1);
            if (it == buffer_.end()) {
                return false;
            }

            std::string line(buffer_.begin(), it);
            buffer_.erase(buffer_.begin(), it + 2);

            if (line.empty()) {
                // End of headers
                contentLength_ = request_.getContentLength();
                if (contentLength_ > 0) {
                    state_ = State::Body;
                    request_.body.reserve(contentLength_);
                } else {
                    complete_ = true;
                }
                return true;
            }

            // Parse header: Name: Value
            size_t colonPos = line.find(':');
            if (colonPos != std::string::npos) {
                std::string name = line.substr(0, colonPos);
                std::string value = line.substr(colonPos + 1);
                
                // Trim whitespace
                while (!name.empty() && std::isspace(name.back())) {
                    name.pop_back();
                }
                while (!value.empty() && std::isspace(value.front())) {
                    value.erase(0, 1);
                }
                
                request_.headers[name] = value;
            }
        }
    }

    bool parseBody() {
        size_t needed = contentLength_ - request_.body.size();
        size_t available = std::min(needed, buffer_.size());
        
        request_.body.insert(request_.body.end(),
                            buffer_.begin(), buffer_.begin() + available);
        buffer_.erase(buffer_.begin(), buffer_.begin() + available);
        
        if (request_.body.size() >= static_cast<size_t>(contentLength_)) {
            complete_ = true;
            return true;
        }
        
        return false;
    }

    HttpRequest request_;
    std::vector<uint8_t> buffer_;
    State state_;
    int contentLength_;
    bool complete_;
};

HttpParser::HttpParser() : pImpl_(std::make_unique<Impl>()) {}
HttpParser::~HttpParser() = default;

bool HttpParser::parse(const uint8_t* data, size_t length) {
    return pImpl_->parse(data, length);
}

const HttpRequest& HttpParser::getRequest() const {
    return pImpl_->getRequest();
}

void HttpParser::reset() {
    pImpl_->reset();
}

bool HttpParser::isComplete() const {
    return pImpl_->isComplete();
}

} // namespace imac_airplay
