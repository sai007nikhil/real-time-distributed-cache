#pragma once

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <optional>
#include <chrono>
#include <deque>

namespace distcache::store {

// Stream entry ID (timestamp-sequence format: 1526919030474-0)
struct StreamID {
    uint64_t timestamp_ms;
    uint64_t sequence;
    
    StreamID() : timestamp_ms(0), sequence(0) {}
    StreamID(uint64_t ts, uint64_t seq) : timestamp_ms(ts), sequence(seq) {}
    
    static StreamID parse(const std::string& id);
    static StreamID generate();
    std::string to_string() const;
    
    bool operator<(const StreamID& other) const;
    bool operator==(const StreamID& other) const;
};

// Stream entry
struct StreamEntry {
    StreamID id;
    std::map<std::string, std::string> fields;
    std::chrono::system_clock::time_point created_at;
};

// Consumer group
struct ConsumerGroup {
    std::string name;
    StreamID last_delivered_id;
    std::map<std::string, StreamID> pending_entries;  // consumer -> entry_id
    std::chrono::system_clock::time_point created_at;
    
    struct Consumer {
        std::string name;
        std::vector<StreamID> pending;
        std::chrono::system_clock::time_point last_seen;
        size_t pending_count = 0;
    };
    std::map<std::string, Consumer> consumers;
};

// Stream data structure
class Stream {
public:
    Stream();
    ~Stream();
    
    // Basic operations
    StreamID add(const std::map<std::string, std::string>& fields,
                 const std::optional<StreamID>& id = std::nullopt);
    
    std::vector<StreamEntry> range(const StreamID& start, 
                                   const StreamID& end,
                                   size_t count = 0);
    
    std::vector<StreamEntry> range_reverse(const StreamID& start,
                                          const StreamID& end,
                                          size_t count = 0);
    
    size_t trim(size_t max_length);
    size_t trim_by_id(const StreamID& min_id);
    
    bool del(const StreamID& id);
    size_t len() const;
    
    // Consumer groups
    bool create_group(const std::string& group_name, 
                     const StreamID& start_id);
    bool destroy_group(const std::string& group_name);
    
    std::vector<StreamEntry> read_group(
        const std::string& group_name,
        const std::string& consumer_name,
        size_t count = 1,
        bool no_ack = false,
        std::optional<std::chrono::milliseconds> block = std::nullopt);
    
    bool ack(const std::string& group_name,
            const std::vector<StreamID>& ids);
    
    std::vector<StreamEntry> claim(
        const std::string& group_name,
        const std::string& consumer_name,
        std::chrono::milliseconds min_idle_time,
        const std::vector<StreamID>& ids);
    
    // Info and stats
    struct StreamInfo {
        size_t length;
        size_t radix_tree_keys;
        size_t radix_tree_nodes;
        StreamID first_entry;
        StreamID last_entry;
        std::vector<ConsumerGroup> groups;
    };
    StreamInfo info() const;
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

// Stream commands handler
class StreamsManager {
public:
    StreamsManager();
    ~StreamsManager();
    
    // Stream operations
    std::string xadd(const std::string& key,
                    const std::optional<std::string>& id,
                    const std::vector<std::pair<std::string, std::string>>& fields);
    
    std::vector<StreamEntry> xrange(const std::string& key,
                                   const std::string& start,
                                   const std::string& end,
                                   std::optional<size_t> count = std::nullopt);
    
    std::vector<StreamEntry> xrevrange(const std::string& key,
                                      const std::string& end,
                                      const std::string& start,
                                      std::optional<size_t> count = std::nullopt);
    
    size_t xlen(const std::string& key);
    
    size_t xtrim(const std::string& key,
                const std::string& strategy,  // MAXLEN or MINID
                const std::string& threshold);
    
    size_t xdel(const std::string& key,
               const std::vector<std::string>& ids);
    
    // Consumer group operations
    bool xgroup_create(const std::string& key,
                      const std::string& group,
                      const std::string& id);
    
    bool xgroup_destroy(const std::string& key,
                       const std::string& group);
    
    bool xgroup_setid(const std::string& key,
                     const std::string& group,
                     const std::string& id);
    
    bool xgroup_delconsumer(const std::string& key,
                           const std::string& group,
                           const std::string& consumer);
    
    // Read operations
    std::map<std::string, std::vector<StreamEntry>> xread(
        const std::vector<std::pair<std::string, std::string>>& streams,
        std::optional<size_t> count = std::nullopt,
        std::optional<std::chrono::milliseconds> block = std::nullopt);
    
    std::map<std::string, std::vector<StreamEntry>> xreadgroup(
        const std::string& group,
        const std::string& consumer,
        const std::vector<std::pair<std::string, std::string>>& streams,
        std::optional<size_t> count = std::nullopt,
        std::optional<std::chrono::milliseconds> block = std::nullopt,
        bool noack = false);
    
    size_t xack(const std::string& key,
               const std::string& group,
               const std::vector<std::string>& ids);
    
    std::vector<StreamEntry> xclaim(
        const std::string& key,
        const std::string& group,
        const std::string& consumer,
        std::chrono::milliseconds min_idle_time,
        const std::vector<std::string>& ids);
    
    // Info commands
    Stream::StreamInfo xinfo_stream(const std::string& key);
    std::vector<ConsumerGroup> xinfo_groups(const std::string& key);
    std::vector<ConsumerGroup::Consumer> xinfo_consumers(
        const std::string& key,
        const std::string& group);
    
private:
    std::unordered_map<std::string, std::unique_ptr<Stream>> streams_;
    mutable std::shared_mutex mutex_;
};

} // namespace distcache::store