#pragma once

#include <string>
#include <memory>
#include <functional>
#include <chrono>
#include <vector>
#include "store/kv_store.h"

namespace distcache::store {

enum class PersistenceType {
    NONE,
    RDB,    // Redis Database format (snapshots)
    AOF,    // Append Only File (write log)
    BOTH    // Both RDB and AOF
};

struct PersistenceConfig {
    PersistenceType type = PersistenceType::NONE;
    std::string data_dir = "./data";
    
    // RDB settings
    bool rdb_enabled = true;
    std::chrono::seconds rdb_save_interval = std::chrono::seconds(300);  // 5 minutes
    size_t rdb_save_changes = 1000;  // Save if N changes occurred
    bool rdb_compression = true;
    
    // AOF settings
    bool aof_enabled = false;
    std::string aof_filename = "appendonly.aof";
    enum class AOFSync {
        ALWAYS,    // fsync after every write (slowest, safest)
        EVERYSEC,  // fsync every second (good compromise)
        NO         // let OS handle fsync (fastest, least safe)
    } aof_sync = AOFSync::EVERYSEC;
    bool aof_rewrite_on_startup = true;
    size_t aof_rewrite_min_size = 64 * 1024 * 1024;  // 64MB
    double aof_rewrite_percentage = 100;  // Rewrite if AOF is 100% bigger than last rewrite
};

class PersistenceManager {
public:
    using LoadCallback = std::function<void(const std::string& key, const std::string& value, 
                                           std::optional<std::chrono::milliseconds> ttl)>;
    
    explicit PersistenceManager(const PersistenceConfig& config);
    ~PersistenceManager();
    
    // RDB operations
    bool save_snapshot(KVStore* store);
    bool load_snapshot(LoadCallback callback);
    bool schedule_background_save(KVStore* store);
    
    // AOF operations
    bool append_command(const std::string& command);
    bool rewrite_aof(KVStore* store);
    bool load_aof(LoadCallback callback);
    void flush_aof();
    
    // General operations
    bool start();
    void stop();
    bool is_saving() const;
    
    // Statistics
    struct Stats {
        size_t last_save_time = 0;
        size_t last_save_duration_ms = 0;
        size_t last_save_keys = 0;
        size_t aof_current_size = 0;
        size_t aof_base_size = 0;
        size_t aof_pending_writes = 0;
        bool background_save_in_progress = false;
    };
    Stats get_stats() const;
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

// RDB format helper
class RDBWriter {
public:
    explicit RDBWriter(const std::string& filename);
    ~RDBWriter();
    
    bool write_header();
    bool write_database_selector(uint32_t db_number);
    bool write_key_value(const std::string& key, const std::string& value, 
                        std::optional<std::chrono::milliseconds> ttl = std::nullopt);
    bool write_eof();
    bool write_checksum();
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

class RDBReader {
public:
    explicit RDBReader(const std::string& filename);
    ~RDBReader();
    
    bool read_header();
    bool read_next(std::string& key, std::string& value, 
                  std::optional<std::chrono::milliseconds>& ttl);
    bool is_valid() const;
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

// AOF format helper
class AOFWriter {
public:
    explicit AOFWriter(const std::string& filename, bool append = true);
    ~AOFWriter();
    
    bool write_command(const std::vector<std::string>& args);
    bool write_raw(const std::string& data);
    void flush();
    void sync();
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

class AOFReader {
public:
    explicit AOFReader(const std::string& filename);
    ~AOFReader();
    
    bool read_next_command(std::vector<std::string>& args);
    bool is_valid() const;
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace distcache::store