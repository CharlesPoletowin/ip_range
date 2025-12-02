#include <iostream>
#include <vector>
#include <string>
#include <algorithm> // For std::sort, std::upper_bound
#include <arpa/inet.h> // For inet_pton
#include <array>
#include <cstring>

// ---------------------------------------------------------
// 1. Data Structures
// ---------------------------------------------------------

// Determine which result we want to return
struct GPSResult {
    double latitude;
    double longitude;
    std::string city;
};

// IPv4 Range Structure
// We use uint32_t. MUST store in Host Byte Order for correct integer sorting.
struct RangeIPv4 {
    uint32_t start_ip;
    uint32_t end_ip;
    GPSResult data;
};

// IPv6 Range Structure
// We use a 16-byte array. This handles the 128-bit address safely.
struct RangeIPv6 {
    std::array<uint8_t, 16> start_ip;
    std::array<uint8_t, 16> end_ip;
    GPSResult data;
};

// ---------------------------------------------------------
// 2. Helpers
// ---------------------------------------------------------

// Helper to convert string IPv4 to uint32_t (Host Byte Order)
bool parseIPv4(const std::string& ipStr, uint32_t& outVal) {
    struct in_addr addr;
    if (inet_pton(AF_INET, ipStr.c_str(), &addr) == 1) {
        // inet_pton returns Network Byte Order (Big Endian).
        // We convert to Host Byte Order (usually Little Endian) so 
        // arithmetic comparisons (<, >) work correctly.
        outVal = ntohl(addr.s_addr); 
        return true;
    }
    return false;
}

// Helper to convert string IPv6 to 16-byte array
bool parseIPv6(const std::string& ipStr, std::array<uint8_t, 16>& outVal) {
    struct in6_addr addr;
    if (inet_pton(AF_INET6, ipStr.c_str(), &addr) == 1) {
        // memcpy bytes directly. 
        // Since IPv6 is Big Endian by definition, and std::array comparison
        // compares element 0, then 1... it naturally sorts correctly without swapping.
        std::memcpy(outVal.data(), addr.s6_addr, 16);
        return true;
    }
    return false;
}

// ---------------------------------------------------------
// 3. The Database Class
// ---------------------------------------------------------

class IPLocationDB {
private:
    std::vector<RangeIPv4> v4Ranges;
    std::vector<RangeIPv6> v6Ranges;

public:
    // --- Data Loading ---
    
    void addRangeV4(std::string start, std::string end, double lat, double lon, std::string city) {
        RangeIPv4 r;
        if (parseIPv4(start, r.start_ip) && parseIPv4(end, r.end_ip)) {
            r.data = {lat, lon, city};
            v4Ranges.push_back(r);
        }
    }

    void addRangeV6(std::string start, std::string end, double lat, double lon, std::string city) {
        RangeIPv6 r;
        if (parseIPv6(start, r.start_ip) && parseIPv6(end, r.end_ip)) {
            r.data = {lat, lon, city};
            v6Ranges.push_back(r);
        }
    }

    // Call this after adding all ranges to prepare the binary search structures
    void prepare() {
        // Sort IPv4 by start_ip
        std::sort(v4Ranges.begin(), v4Ranges.end(), 
            [](const RangeIPv4& a, const RangeIPv4& b) {
                return a.start_ip < b.start_ip;
            });

        // Sort IPv6 by start_ip (std::array supports lexicographical comparison natively)
        std::sort(v6Ranges.begin(), v6Ranges.end(), 
            [](const RangeIPv6& a, const RangeIPv6& b) {
                return a.start_ip < b.start_ip;
            });
    }

    // --- The Query Logic ---

    bool find(std::string ip_address, GPSResult& result) {
        // 1. Detect Type and Parse
        if (ip_address.find(':') != std::string::npos) {
            // It's likely IPv6
            std::array<uint8_t, 16> queryVal;
            if (!parseIPv6(ip_address, queryVal)) return false;
            return findV6(queryVal, result);
        } else {
            // It's likely IPv4
            uint32_t queryVal;
            if (!parseIPv4(ip_address, queryVal)) return false;
            return findV4(queryVal, result);
        }
    }

private:
    bool findV4(uint32_t queryIP, GPSResult& result) {
        if (v4Ranges.empty()) return false;

        // BINARY SEARCH ALGORITHM
        // std::upper_bound returns the first element that is strictly GREATER than queryIP.
        // We use a lambda to compare the query value (uint32) vs the Range struct.
        auto it = std::upper_bound(v4Ranges.begin(), v4Ranges.end(), queryIP,
            [](uint32_t val, const RangeIPv4& r) {
                return val < r.start_ip;
            });

        // 'it' points to the range AFTER the one we might be in.
        // If 'it' is begin(), then our IP is smaller than the very first range.
        if (it == v4Ranges.begin()) return false;

        // Go back one step to find the range that *started* before or at our IP.
        --it;

        // Verify the IP is actually inside the range ( <= end_ip )
        if (queryIP <= it->end_ip) {
            result = it->data;
            return true;
        }

        return false; // Found a start_ip candidate, but the queryIP was past the end_ip (gap)
    }

    bool findV6(const std::array<uint8_t, 16>& queryIP, GPSResult& result) {
        if (v6Ranges.empty()) return false;

        // Same logic as V4, but std::array handles the comparison operator automatically
        auto it = std::upper_bound(v6Ranges.begin(), v6Ranges.end(), queryIP,
            [](const std::array<uint8_t, 16>& val, const RangeIPv6& r) {
                return val < r.start_ip;
            });

        if (it == v6Ranges.begin()) return false;
        
        --it;

        // Check if queryIP <= end_ip
        if (queryIP <= it->end_ip) {
            result = it->data;
            return true;
        }

        return false;
    }
};

// ---------------------------------------------------------
// 4. Usage Example
// ---------------------------------------------------------
int main() {
    IPLocationDB db;

    // --- 1. Load Data (Simulating Database Load) ---
    // IPv4 Examples
    db.addRangeV4("192.168.1.0", "192.168.1.255", 34.05, -118.25, "Los Angeles Local");
    db.addRangeV4("8.8.8.0", "8.8.8.255", 37.38, -122.08, "Google Mountain View");
    db.addRangeV4("1.1.1.0", "1.1.1.255", -33.86, 151.20, "Cloudflare Australia");

    // IPv6 Example (2001:db8:: to 2001:db8::ffff)
    db.addRangeV6("2001:db8::", "2001:db8::ffff", 51.50, -0.12, "London IPv6 Test");

    // IMPORTANT: Sort the data after loading
    db.prepare();

    // --- 2. Query Data ---
    std::string queries[] = {
        "8.8.8.8",          // Should match Google
        "192.168.1.50",     // Should match LA
        "10.0.0.1",         // No match
        "2001:db8::1",      // Should match London
        "2001:db8::1000:1"  // No match (outside range)
    };

    GPSResult res;
    for (const auto& ip : queries) {
        std::cout << "Querying " << ip << "... ";
        if (db.find(ip, res)) {
            std::cout << "FOUND: " << res.city 
                      << " (" << res.latitude << ", " << res.longitude << ")\n";
        } else {
            std::cout << "NOT FOUND\n";
        }
    }

    return 0;
}
