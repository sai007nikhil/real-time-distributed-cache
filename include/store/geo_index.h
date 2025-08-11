#pragma once

#include <string>
#include <vector>
#include <optional>
#include <cmath>
#include <unordered_map>

namespace distcache::store {

// Geographical coordinate
struct GeoCoordinate {
    double longitude;  // -180 to 180
    double latitude;   // -90 to 90
    
    GeoCoordinate() : longitude(0), latitude(0) {}
    GeoCoordinate(double lon, double lat) : longitude(lon), latitude(lat) {}
    
    bool is_valid() const {
        return longitude >= -180 && longitude <= 180 &&
               latitude >= -90 && latitude <= 90;
    }
    
    // Calculate distance to another coordinate (in meters)
    double distance_to(const GeoCoordinate& other) const;
    
    // Convert to geohash
    std::string to_geohash(size_t precision = 11) const;
    static GeoCoordinate from_geohash(const std::string& geohash);
};

// Geo member with score
struct GeoMember {
    std::string member;
    GeoCoordinate coord;
    double score;  // Distance or other metric
    std::string geohash;
};

// Units for distance
enum class GeoUnit {
    METERS,
    KILOMETERS,
    MILES,
    FEET
};

// Search options
struct GeoSearchOptions {
    enum class Shape {
        RADIUS,      // Circular search
        BOX          // Rectangular search
    };
    
    Shape shape = Shape::RADIUS;
    double radius = 0;  // For RADIUS
    double width = 0;   // For BOX
    double height = 0;  // For BOX
    GeoUnit unit = GeoUnit::METERS;
    
    bool with_coord = false;
    bool with_dist = false;
    bool with_hash = false;
    
    enum class Sort {
        NONE,
        ASC,   // Nearest first
        DESC   // Farthest first
    };
    Sort sort = Sort::NONE;
    
    std::optional<size_t> count;
};

// Geo-spatial index using geohash and R-tree
class GeoIndex {
public:
    GeoIndex();
    ~GeoIndex();
    
    // Add/update members
    size_t add(const std::vector<std::tuple<double, double, std::string>>& members);
    bool update(const std::string& member, const GeoCoordinate& coord);
    
    // Remove members
    bool remove(const std::string& member);
    size_t remove_many(const std::vector<std::string>& members);
    
    // Get position
    std::optional<GeoCoordinate> get_pos(const std::string& member);
    std::vector<std::optional<GeoCoordinate>> get_pos_many(
        const std::vector<std::string>& members);
    
    // Get geohash
    std::optional<std::string> get_hash(const std::string& member, size_t precision = 11);
    
    // Distance between members
    std::optional<double> distance(const std::string& member1,
                                  const std::string& member2,
                                  GeoUnit unit = GeoUnit::METERS);
    
    // Search operations
    std::vector<GeoMember> search_by_radius(
        const GeoCoordinate& center,
        double radius,
        GeoUnit unit,
        const GeoSearchOptions& options = {});
    
    std::vector<GeoMember> search_by_member(
        const std::string& member,
        double radius,
        GeoUnit unit,
        const GeoSearchOptions& options = {});
    
    std::vector<GeoMember> search_by_box(
        const GeoCoordinate& center,
        double width,
        double height,
        GeoUnit unit,
        const GeoSearchOptions& options = {});
    
    // Store search results in another key
    size_t search_store(const std::string& dest_key,
                       const std::vector<GeoMember>& results,
                       bool store_dist = false);
    
    // Statistics
    size_t size() const;
    void clear();
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

// Geo commands manager
class GeoManager {
public:
    GeoManager();
    ~GeoManager();
    
    // GEOADD key longitude latitude member [longitude latitude member ...]
    size_t geoadd(const std::string& key,
                 const std::vector<std::tuple<double, double, std::string>>& members);
    
    // GEOPOS key member [member ...]
    std::vector<std::optional<GeoCoordinate>> geopos(
        const std::string& key,
        const std::vector<std::string>& members);
    
    // GEODIST key member1 member2 [unit]
    std::optional<double> geodist(const std::string& key,
                                 const std::string& member1,
                                 const std::string& member2,
                                 GeoUnit unit = GeoUnit::METERS);
    
    // GEORADIUS key longitude latitude radius unit [WITHCOORD] [WITHDIST] [WITHHASH] [COUNT count] [ASC|DESC]
    std::vector<GeoMember> georadius(
        const std::string& key,
        double longitude,
        double latitude,
        double radius,
        GeoUnit unit,
        const GeoSearchOptions& options = {});
    
    // GEORADIUSBYMEMBER key member radius unit [WITHCOORD] [WITHDIST] [WITHHASH] [COUNT count] [ASC|DESC]
    std::vector<GeoMember> georadiusbymember(
        const std::string& key,
        const std::string& member,
        double radius,
        GeoUnit unit,
        const GeoSearchOptions& options = {});
    
    // GEOHASH key member [member ...]
    std::vector<std::optional<std::string>> geohash(
        const std::string& key,
        const std::vector<std::string>& members);
    
    // GEOSEARCH key [FROMMEMBER member | FROMLONLAT longitude latitude] [BYRADIUS radius | BYBOX width height] unit [ASC | DESC] [COUNT count]
    std::vector<GeoMember> geosearch(
        const std::string& key,
        const std::variant<std::string, GeoCoordinate>& from,
        const GeoSearchOptions& options);
    
    // GEOSEARCHSTORE destination source [FROMMEMBER member | FROMLONLAT longitude latitude] [BYRADIUS radius | BYBOX width height] unit [ASC | DESC] [COUNT count] [STOREDIST]
    size_t geosearchstore(
        const std::string& dest,
        const std::string& source,
        const std::variant<std::string, GeoCoordinate>& from,
        const GeoSearchOptions& options,
        bool store_dist = false);
    
private:
    std::unordered_map<std::string, std::unique_ptr<GeoIndex>> indexes_;
    mutable std::shared_mutex mutex_;
};

// Utility functions
double convert_distance(double value, GeoUnit from, GeoUnit to);
uint64_t encode_geohash(double longitude, double latitude, size_t precision);
std::pair<double, double> decode_geohash(uint64_t hash, size_t precision);

} // namespace distcache::store