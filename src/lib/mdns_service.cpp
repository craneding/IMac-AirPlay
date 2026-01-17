#include "mdns_service.h"

#include <dns_sd.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <ifaddrs.h>
#include <sys/socket.h>
#include <netdb.h>

#include <atomic>
#include <thread>
#include <cstring>
#include <sstream>
#include <iomanip>

#ifdef __APPLE__
#include <net/if_dl.h>
#endif

namespace imac_airplay {

/**
 * TXT record keys for AirPlay service
 * These are required for iOS devices to recognize the receiver
 */
static const std::map<std::string, std::string> AIRPLAY_TXT_RECORD = {
    {"deviceid", ""},          // Will be set to MAC address
    {"features", "0x5A7FFFF7,0x1E"}, // AirPlay features bitmask
    {"flags", "0x44"},         // Server flags
    {"model", "AppleTV6,2"},   // Device model (pretend to be AppleTV)
    {"pi", ""},                // Pairing ID (generated)
    {"pk", ""},                // Public key (generated)
    {"srcvers", "377.40.00"},  // AirPlay version
    {"vv", "2"},               // Protocol version
};

static const std::map<std::string, std::string> RAOP_TXT_RECORD = {
    {"ch", "2"},               // Audio channels
    {"cn", "0,1,2,3"},         // Codecs: PCM, ALAC, AAC, AAC-ELD
    {"da", "true"},            // Digest auth
    {"et", "0,3,5"},           // Encryption types
    {"ft", "0x5A7FFFF7,0x1E"}, // Features (same as AirPlay)
    {"md", "0,1,2"},           // Metadata types
    {"sf", "0x44"},            // Flags
    {"sv", "false"},           // Supervised device
    {"tp", "UDP"},             // Transport protocol
    {"vn", "65537"},           // Version number
    {"vs", "377.40.00"},       // Server version
    {"vv", "2"},               // Protocol version
};

class MdnsService::Impl {
public:
    Impl() : registered_(false), airplayRef_(nullptr), raopRef_(nullptr) {
        hwAddress_ = getHardwareAddressInternal();
    }

    ~Impl() {
        unregisterService();
    }

    bool registerService(const std::string& name, int airplayPort, int raopPort) {
        if (registered_) {
            unregisterService();
        }

        name_ = name;
        airplayPort_ = airplayPort;
        raopPort_ = raopPort;

        // Register AirPlay service
        if (!registerAirPlayService()) {
            return false;
        }

        // Register RAOP service
        if (!registerRaopService()) {
            DNSServiceRefDeallocate(airplayRef_);
            airplayRef_ = nullptr;
            return false;
        }

        registered_ = true;

        // Start processing thread
        running_ = true;
        processThread_ = std::thread([this]() {
            processLoop();
        });

        return true;
    }

    void unregisterService() {
        if (!registered_) {
            return;
        }

        running_ = false;
        if (processThread_.joinable()) {
            processThread_.join();
        }

        if (airplayRef_) {
            DNSServiceRefDeallocate(airplayRef_);
            airplayRef_ = nullptr;
        }

        if (raopRef_) {
            DNSServiceRefDeallocate(raopRef_);
            raopRef_ = nullptr;
        }

        registered_ = false;
    }

    bool updateServiceName(const std::string& name) {
        if (!registered_) {
            return false;
        }

        // Need to re-register with new name
        int airplayPort = airplayPort_;
        int raopPort = raopPort_;
        unregisterService();
        return registerService(name, airplayPort, raopPort);
    }

    bool isRegistered() const {
        return registered_;
    }

    static std::string getHardwareAddressInternal() {
        std::string result = "00:11:22:33:44:55"; // Default fallback

#ifdef __APPLE__
        struct ifaddrs* ifaddr = nullptr;
        if (getifaddrs(&ifaddr) == 0) {
            for (struct ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
                if (ifa->ifa_addr == nullptr) continue;
                
                // Look for en0 (primary ethernet/wifi)
                if (ifa->ifa_addr->sa_family == AF_LINK && 
                    strcmp(ifa->ifa_name, "en0") == 0) {
                    struct sockaddr_dl* sdl = (struct sockaddr_dl*)ifa->ifa_addr;
                    unsigned char* mac = (unsigned char*)LLADDR(sdl);
                    
                    std::ostringstream oss;
                    oss << std::hex << std::setfill('0');
                    for (int i = 0; i < 6; i++) {
                        if (i > 0) oss << ":";
                        oss << std::setw(2) << (int)mac[i];
                    }
                    result = oss.str();
                    break;
                }
            }
            freeifaddrs(ifaddr);
        }
#endif
        return result;
    }

private:
    bool registerAirPlayService() {
        // Build TXT record
        TXTRecordRef txtRecord;
        TXTRecordCreate(&txtRecord, 0, nullptr);

        // Add all AirPlay TXT record fields
        for (const auto& [key, value] : AIRPLAY_TXT_RECORD) {
            std::string actualValue = value;
            if (key == "deviceid") {
                actualValue = hwAddress_;
            }
            TXTRecordSetValue(&txtRecord, key.c_str(), 
                             actualValue.length(), actualValue.c_str());
        }

        // Register the service
        DNSServiceErrorType err = DNSServiceRegister(
            &airplayRef_,
            0,                          // Flags
            kDNSServiceInterfaceIndexAny,
            name_.c_str(),              // Service name
            "_airplay._tcp",            // Service type
            nullptr,                    // Domain (default)
            nullptr,                    // Host (default)
            htons(airplayPort_),        // Port
            TXTRecordGetLength(&txtRecord),
            TXTRecordGetBytesPtr(&txtRecord),
            registerCallback,
            this
        );

        TXTRecordDeallocate(&txtRecord);

        return err == kDNSServiceErr_NoError;
    }

    bool registerRaopService() {
        // Build RAOP service name: <hwaddr>@<name>
        std::string raopName = hwAddress_;
        // Remove colons for RAOP name
        raopName.erase(std::remove(raopName.begin(), raopName.end(), ':'), raopName.end());
        raopName = raopName + "@" + name_;

        // Build TXT record
        TXTRecordRef txtRecord;
        TXTRecordCreate(&txtRecord, 0, nullptr);

        for (const auto& [key, value] : RAOP_TXT_RECORD) {
            TXTRecordSetValue(&txtRecord, key.c_str(), 
                             value.length(), value.c_str());
        }

        // Register the service
        DNSServiceErrorType err = DNSServiceRegister(
            &raopRef_,
            0,
            kDNSServiceInterfaceIndexAny,
            raopName.c_str(),
            "_raop._tcp",
            nullptr,
            nullptr,
            htons(raopPort_),
            TXTRecordGetLength(&txtRecord),
            TXTRecordGetBytesPtr(&txtRecord),
            registerCallback,
            this
        );

        TXTRecordDeallocate(&txtRecord);

        return err == kDNSServiceErr_NoError;
    }

    void processLoop() {
        while (running_) {
            // Process DNS-SD events
            int fd = -1;
            if (airplayRef_) {
                fd = DNSServiceRefSockFD(airplayRef_);
                if (fd >= 0) {
                    fd_set readfds;
                    FD_ZERO(&readfds);
                    FD_SET(fd, &readfds);
                    
                    struct timeval tv;
                    tv.tv_sec = 0;
                    tv.tv_usec = 100000; // 100ms timeout
                    
                    if (select(fd + 1, &readfds, nullptr, nullptr, &tv) > 0) {
                        DNSServiceProcessResult(airplayRef_);
                    }
                }
            }

            if (raopRef_) {
                fd = DNSServiceRefSockFD(raopRef_);
                if (fd >= 0) {
                    fd_set readfds;
                    FD_ZERO(&readfds);
                    FD_SET(fd, &readfds);
                    
                    struct timeval tv;
                    tv.tv_sec = 0;
                    tv.tv_usec = 100000;
                    
                    if (select(fd + 1, &readfds, nullptr, nullptr, &tv) > 0) {
                        DNSServiceProcessResult(raopRef_);
                    }
                }
            }
        }
    }

    static void registerCallback(DNSServiceRef sdRef, DNSServiceFlags flags,
                                  DNSServiceErrorType errorCode, const char* name,
                                  const char* regtype, const char* domain,
                                  void* context) {
        if (errorCode == kDNSServiceErr_NoError) {
            // Service registered successfully
        }
    }

    std::string name_;
    std::string hwAddress_;
    int airplayPort_ = 0;
    int raopPort_ = 0;
    
    std::atomic<bool> registered_;
    std::atomic<bool> running_;
    
    DNSServiceRef airplayRef_;
    DNSServiceRef raopRef_;
    
    std::thread processThread_;
};

// MdnsService implementation

MdnsService::MdnsService() : pImpl_(std::make_unique<Impl>()) {}

MdnsService::~MdnsService() = default;

bool MdnsService::registerService(const std::string& name, int airplayPort, int raopPort) {
    return pImpl_->registerService(name, airplayPort, raopPort);
}

void MdnsService::unregisterService() {
    pImpl_->unregisterService();
}

bool MdnsService::updateServiceName(const std::string& name) {
    return pImpl_->updateServiceName(name);
}

bool MdnsService::isRegistered() const {
    return pImpl_->isRegistered();
}

std::string MdnsService::getHardwareAddress() {
    return Impl::getHardwareAddressInternal();
}

} // namespace imac_airplay
