#include "store/persistence.h"
#include <fstream>
#include <filesystem>
#include <thread>
#include <atomic>
#include <cstring>
#include <sstream>

namespace distcache::store {

namespace fs = std::filesystem;

// RDB file format constants
constexpr char RDB_MAGIC[] = "REDIS";
constexpr uint16_t RDB_VERSION = 9;
constexpr uint8_t RDB_OPCODE_EOF = 0xFF;
constexpr uint8_t RDB_OPCODE_SELECTDB = 0xFE;
constexpr uint8_t RDB_OPCODE_EXPIRETIME_MS = 0xFC;
constexpr uint8_t RDB_TYPE_STRING = 0x00;

// AOF format is just RESP commands

class PersistenceManager::Impl {
public:
    PersistenceConfig config_;
    std::atomic<bool> running_{false};
    std::atomic<bool> saving_{false};
    std::thread background_thread_;
    std::unique_ptr<AOFWriter> aof_writer_;
    Stats stats_;
    mutable std::mutex mutex_;
    
    explicit Impl(const PersistenceConfig& config) : config_(config) {
        // Create data directory if it doesn't exist
        fs::create_directories(config_.data_dir);
        
        if (config_.aof_enabled) {
            std::string aof_path = config_.data_dir + "/" + config_.aof_filename;
            aof_writer_ = std::make_unique<AOFWriter>(aof_path, true);
        }
    }
    
    ~Impl() {
        stop();
    }
    
    void stop() {
        running_ = false;
        if (background_thread_.joinable()) {
            background_thread_.join();
        }
    }
};

PersistenceManager::PersistenceManager(const PersistenceConfig& config)
    : impl_(std::make_unique<Impl>(config)) {}

PersistenceManager::~PersistenceManager() = default;

bool PersistenceManager::save_snapshot(KVStore* store) {
    if (!impl_->config_.rdb_enabled) {
        return false;
    }
    
    impl_->saving_ = true;
    auto start_time = std::chrono::steady_clock::now();
    
    std::string rdb_path = impl_->config_.data_dir + "/dump.rdb";
    std::string temp_path = rdb_path + ".tmp";
    
    RDBWriter writer(temp_path);
    
    // Write header
    if (!writer.write_header()) {
        impl_->saving_ = false;
        return false;
    }
    
    // Select database 0
    writer.write_database_selector(0);
    
    // Write all keys
    size_t key_count = 0;
    auto keys = store->keys("*");
    for (const auto& key : keys) {
        auto value = store->get(key);
        if (value) {
            auto ttl_seconds = store->ttl(key);
            std::optional<std::chrono::milliseconds> ttl_ms;
            if (ttl_seconds && ttl_seconds->count() > 0) {
                ttl_ms = std::chrono::milliseconds(ttl_seconds->count() * 1000);
            }
            
            writer.write_key_value(key, *value, ttl_ms);
            key_count++;
        }
    }
    
    // Write EOF and checksum
    writer.write_eof();
    writer.write_checksum();
    
    // Atomic rename
    fs::rename(temp_path, rdb_path);
    
    auto duration = std::chrono::steady_clock::now() - start_time;
    
    // Update stats
    {
        std::lock_guard<std::mutex> lock(impl_->mutex_);
        impl_->stats_.last_save_time = std::chrono::system_clock::now().time_since_epoch().count();
        impl_->stats_.last_save_duration_ms = 
            std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        impl_->stats_.last_save_keys = key_count;
    }
    
    impl_->saving_ = false;
    return true;
}

bool PersistenceManager::load_snapshot(LoadCallback callback) {
    std::string rdb_path = impl_->config_.data_dir + "/dump.rdb";
    
    if (!fs::exists(rdb_path)) {
        return false;
    }
    
    RDBReader reader(rdb_path);
    
    if (!reader.read_header() || !reader.is_valid()) {
        return false;
    }
    
    std::string key, value;
    std::optional<std::chrono::milliseconds> ttl;
    
    while (reader.read_next(key, value, ttl)) {
        callback(key, value, ttl);
    }
    
    return true;
}

bool PersistenceManager::append_command(const std::string& command) {
    if (!impl_->config_.aof_enabled || !impl_->aof_writer_) {
        return false;
    }
    
    bool success = impl_->aof_writer_->write_raw(command);
    
    // Handle sync policy
    if (impl_->config_.aof_sync == PersistenceConfig::AOFSync::ALWAYS) {
        impl_->aof_writer_->sync();
    }
    
    return success;
}

void PersistenceManager::flush_aof() {
    if (impl_->aof_writer_) {
        impl_->aof_writer_->flush();
        if (impl_->config_.aof_sync == PersistenceConfig::AOFSync::EVERYSEC) {
            impl_->aof_writer_->sync();
        }
    }
}

bool PersistenceManager::is_saving() const {
    return impl_->saving_;
}

PersistenceManager::Stats PersistenceManager::get_stats() const {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    return impl_->stats_;
}

// RDBWriter implementation
class RDBWriter::Impl {
public:
    std::ofstream file_;
    uint64_t checksum_ = 0;
    
    explicit Impl(const std::string& filename) 
        : file_(filename, std::ios::binary) {}
    
    void update_checksum(const void* data, size_t len) {
        const uint8_t* bytes = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < len; ++i) {
            checksum_ = checksum_ * 31 + bytes[i];
        }
    }
    
    bool write(const void* data, size_t len) {
        file_.write(static_cast<const char*>(data), len);
        update_checksum(data, len);
        return file_.good();
    }
};

RDBWriter::RDBWriter(const std::string& filename) 
    : impl_(std::make_unique<Impl>(filename)) {}

RDBWriter::~RDBWriter() = default;

bool RDBWriter::write_header() {
    impl_->write(RDB_MAGIC, 5);
    char version[4];
    snprintf(version, sizeof(version), "%03d", RDB_VERSION);
    return impl_->write(version, 4);
}

bool RDBWriter::write_database_selector(uint32_t db_number) {
    uint8_t opcode = RDB_OPCODE_SELECTDB;
    impl_->write(&opcode, 1);
    return impl_->write(&db_number, sizeof(db_number));
}

bool RDBWriter::write_key_value(const std::string& key, const std::string& value,
                               std::optional<std::chrono::milliseconds> ttl) {
    // Write TTL if present
    if (ttl && ttl->count() > 0) {
        uint8_t opcode = RDB_OPCODE_EXPIRETIME_MS;
        impl_->write(&opcode, 1);
        int64_t expire_ms = std::chrono::system_clock::now().time_since_epoch().count() / 1000000 + ttl->count();
        impl_->write(&expire_ms, sizeof(expire_ms));
    }
    
    // Write type
    uint8_t type = RDB_TYPE_STRING;
    impl_->write(&type, 1);
    
    // Write key length and key
    uint32_t key_len = key.size();
    impl_->write(&key_len, sizeof(key_len));
    impl_->write(key.data(), key.size());
    
    // Write value length and value
    uint32_t val_len = value.size();
    impl_->write(&val_len, sizeof(val_len));
    return impl_->write(value.data(), value.size());
}

bool RDBWriter::write_eof() {
    uint8_t eof = RDB_OPCODE_EOF;
    return impl_->write(&eof, 1);
}

bool RDBWriter::write_checksum() {
    return impl_->write(&impl_->checksum_, sizeof(impl_->checksum_));
}

// RDBReader implementation
class RDBReader::Impl {
public:
    std::ifstream file_;
    bool valid_ = true;
    
    explicit Impl(const std::string& filename) 
        : file_(filename, std::ios::binary) {
        valid_ = file_.good();
    }
    
    bool read(void* data, size_t len) {
        file_.read(static_cast<char*>(data), len);
        return file_.good();
    }
};

RDBReader::RDBReader(const std::string& filename)
    : impl_(std::make_unique<Impl>(filename)) {}

RDBReader::~RDBReader() = default;

bool RDBReader::read_header() {
    char magic[6];
    impl_->read(magic, 5);
    magic[5] = '\0';
    
    if (strcmp(magic, RDB_MAGIC) != 0) {
        impl_->valid_ = false;
        return false;
    }
    
    char version[5];
    impl_->read(version, 4);
    version[4] = '\0';
    
    return impl_->valid_;
}

bool RDBReader::read_next(std::string& key, std::string& value,
                         std::optional<std::chrono::milliseconds>& ttl) {
    if (!impl_->valid_) {
        return false;
    }
    
    uint8_t opcode;
    if (!impl_->read(&opcode, 1)) {
        return false;
    }
    
    // Handle opcodes
    if (opcode == RDB_OPCODE_EOF) {
        return false;
    }
    
    if (opcode == RDB_OPCODE_SELECTDB) {
        uint32_t db_num;
        impl_->read(&db_num, sizeof(db_num));
        return read_next(key, value, ttl);  // Skip and read next
    }
    
    if (opcode == RDB_OPCODE_EXPIRETIME_MS) {
        int64_t expire_ms;
        impl_->read(&expire_ms, sizeof(expire_ms));
        int64_t now_ms = std::chrono::system_clock::now().time_since_epoch().count() / 1000000;
        if (expire_ms > now_ms) {
            ttl = std::chrono::milliseconds(expire_ms - now_ms);
        }
        // Read the actual type byte
        impl_->read(&opcode, 1);
    }
    
    // Read key
    uint32_t key_len;
    impl_->read(&key_len, sizeof(key_len));
    key.resize(key_len);
    impl_->read(key.data(), key_len);
    
    // Read value
    uint32_t val_len;
    impl_->read(&val_len, sizeof(val_len));
    value.resize(val_len);
    impl_->read(value.data(), val_len);
    
    return impl_->valid_;
}

bool RDBReader::is_valid() const {
    return impl_->valid_;
}

// AOFWriter implementation
class AOFWriter::Impl {
public:
    std::ofstream file_;
    std::mutex mutex_;
    
    explicit Impl(const std::string& filename, bool append) {
        auto mode = std::ios::out | (append ? std::ios::app : std::ios::trunc);
        file_.open(filename, mode);
    }
};

AOFWriter::AOFWriter(const std::string& filename, bool append)
    : impl_(std::make_unique<Impl>(filename, append)) {}

AOFWriter::~AOFWriter() = default;

bool AOFWriter::write_command(const std::vector<std::string>& args) {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    
    // Write in RESP array format
    impl_->file_ << "*" << args.size() << "\r\n";
    for (const auto& arg : args) {
        impl_->file_ << "$" << arg.size() << "\r\n";
        impl_->file_ << arg << "\r\n";
    }
    
    return impl_->file_.good();
}

bool AOFWriter::write_raw(const std::string& data) {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    impl_->file_ << data;
    return impl_->file_.good();
}

void AOFWriter::flush() {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    impl_->file_.flush();
}

void AOFWriter::sync() {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    impl_->file_.flush();
    // Note: actual fsync would require platform-specific code
}

// AOFReader implementation
class AOFReader::Impl {
public:
    std::ifstream file_;
    bool valid_ = true;
    
    explicit Impl(const std::string& filename) 
        : file_(filename) {
        valid_ = file_.good();
    }
};

AOFReader::AOFReader(const std::string& filename)
    : impl_(std::make_unique<Impl>(filename)) {}

AOFReader::~AOFReader() = default;

bool AOFReader::read_next_command(std::vector<std::string>& args) {
    if (!impl_->valid_) {
        return false;
    }
    
    std::string line;
    if (!std::getline(impl_->file_, line)) {
        return false;
    }
    
    // Parse RESP array format
    if (line.empty() || line[0] != '*') {
        return false;
    }
    
    int count = std::stoi(line.substr(1));
    args.clear();
    args.reserve(count);
    
    for (int i = 0; i < count; ++i) {
        // Read bulk string length
        if (!std::getline(impl_->file_, line) || line[0] != '$') {
            return false;
        }
        
        int len = std::stoi(line.substr(1));
        
        // Read the actual string
        std::string arg;
        arg.resize(len);
        impl_->file_.read(arg.data(), len);
        
        // Skip CRLF
        std::getline(impl_->file_, line);
        
        args.push_back(arg);
    }
    
    return true;
}

bool AOFReader::is_valid() const {
    return impl_->valid_;
}

} // namespace distcache::store