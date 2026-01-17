#pragma once

#include <string>
#include <functional>
#include <memory>
#include <map>

namespace imac_airplay {

/**
 * MdnsService - Bonjour/mDNS service registration for AirPlay discovery
 * 
 * Registers the following services:
 * - _airplay._tcp for screen mirroring and video
 * - _raop._tcp for audio streaming (Remote Audio Output Protocol)
 */
class MdnsService {
public:
    MdnsService();
    ~MdnsService();

    MdnsService(const MdnsService&) = delete;
    MdnsService& operator=(const MdnsService&) = delete;

    /**
     * Register AirPlay services via Bonjour
     * @param name Service name to advertise
     * @param airplayPort Port for AirPlay service
     * @param raopPort Port for RAOP service
     * @return true if registration successful
     */
    bool registerService(const std::string& name, int airplayPort, int raopPort);

    /**
     * Unregister all services
     */
    void unregisterService();

    /**
     * Update the service name
     */
    bool updateServiceName(const std::string& name);

    /**
     * Check if services are registered
     */
    bool isRegistered() const;

    /**
     * Get the hardware address (used in service registration)
     */
    static std::string getHardwareAddress();

private:
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace imac_airplay
