#pragma once

#include <string>
#include <functional>
#include <memory>
#include <map>
#include <vector>
#include <cstdint>

namespace imac_airplay {

/**
 * HTTP request parsed from client
 */
struct HttpRequest {
    std::string method;
    std::string path;
    std::string version;
    std::map<std::string, std::string> headers;
    std::vector<uint8_t> body;
    
    std::string getHeader(const std::string& name) const;
    int getContentLength() const;
};

/**
 * HTTP response to send to client
 */
struct HttpResponse {
    int statusCode = 200;
    std::string statusMessage = "OK";
    std::map<std::string, std::string> headers;
    std::vector<uint8_t> body;
    
    void setHeader(const std::string& name, const std::string& value);
    void setBody(const std::string& content);
    void setBody(const std::vector<uint8_t>& content);
    std::vector<uint8_t> serialize() const;
};

/**
 * HTTP/RTSP parser for AirPlay protocol messages
 */
class HttpParser {
public:
    HttpParser();
    ~HttpParser();

    /**
     * Parse incoming data
     * @return true if a complete request has been parsed
     */
    bool parse(const uint8_t* data, size_t length);

    /**
     * Get the parsed request
     */
    const HttpRequest& getRequest() const;

    /**
     * Reset parser for next request
     */
    void reset();

    /**
     * Check if parser has a complete request ready
     */
    bool isComplete() const;

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
