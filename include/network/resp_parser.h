#pragma once

#include <string>
#include <vector>
#include <variant>
#include <optional>
#include <cstdint>

namespace distcache::network {

// RESP data types
struct RespSimpleString {
    std::string value;
};

struct RespError {
    std::string message;
};

struct RespInteger {
    int64_t value;
};

struct RespBulkString {
    std::optional<std::string> value;  // nullopt represents null bulk string
};

struct RespArray;

using RespValue = std::variant<
    RespSimpleString,
    RespError,
    RespInteger,
    RespBulkString,
    RespArray
>;

struct RespArray {
    std::optional<std::vector<RespValue>> values;  // nullopt represents null array
};

class RespParser {
public:
    // Parse a complete RESP message from buffer
    // Returns the parsed value and number of bytes consumed
    // Returns nullopt if message is incomplete
    static std::optional<std::pair<RespValue, size_t>> parse(
        const char* buffer, size_t length);
    
    // Serialize a RESP value to string
    static std::string serialize(const RespValue& value);
    
    // Helper functions for common responses
    static std::string ok_response();
    static std::string error_response(const std::string& message);
    static std::string null_bulk_string();
    static std::string null_array();
    static std::string integer_response(int64_t value);
    static std::string bulk_string_response(const std::string& value);
    static std::string simple_string_response(const std::string& value);
    static std::string array_response(const std::vector<std::string>& values);
    
private:
    static std::optional<std::pair<RespValue, size_t>> parse_simple_string(
        const char* buffer, size_t length);
    static std::optional<std::pair<RespValue, size_t>> parse_error(
        const char* buffer, size_t length);
    static std::optional<std::pair<RespValue, size_t>> parse_integer(
        const char* buffer, size_t length);
    static std::optional<std::pair<RespValue, size_t>> parse_bulk_string(
        const char* buffer, size_t length);
    static std::optional<std::pair<RespValue, size_t>> parse_array(
        const char* buffer, size_t length);
};

// Command parser - extracts command and arguments from RESP array
class CommandParser {
public:
    struct Command {
        std::string name;
        std::vector<std::string> args;
    };
    
    static std::optional<Command> parse_command(const RespValue& value);
};

} // namespace distcache::network