#pragma once

#include "http_parser.h"
#include <string>
#include <functional>
#include <memory>
#include <map>

namespace imac_airplay {

/**
 * RTSP request handler callback
 */
using RtspHandler = std::function<HttpResponse(const HttpRequest&)>;

/**
 * RtspServer - RTSP server for AirPlay protocol
 * 
 * Handles RTSP commands for screen mirroring setup:
 * - OPTIONS
 * - ANNOUNCE
 * - SETUP
 * - RECORD
 * - GET_PARAMETER
 * - SET_PARAMETER
 * - TEARDOWN
 */
class RtspServer {
public:
    RtspServer();
    ~RtspServer();

    RtspServer(const RtspServer&) = delete;
    RtspServer& operator=(const RtspServer&) = delete;

    /**
     * Start the RTSP server
     * @param port Port to listen on
     * @return true if started successfully
     */
    bool start(int port);

    /**
     * Stop the RTSP server
     */
    void stop();

    /**
     * Check if server is running
     */
    bool isRunning() const;

    /**
     * Register a handler for a specific RTSP method
     */
    void setHandler(const std::string& method, RtspHandler handler);

    /**
     * Set default handler for unhandled methods
     */
    void setDefaultHandler(RtspHandler handler);

    /**
     * Get the port the server is listening on
     */
    int getPort() const;

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
