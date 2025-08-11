#pragma once

#include <string>
#include <vector>
#include <optional>
#include <chrono>
#include <map>
#include <variant>

namespace distcache::store {

// Time-series data point
struct DataPoint {
    int64_t timestamp;  // Unix timestamp in milliseconds
    double value;
    std::map<std::string, std::string> labels;  // Optional labels/tags
};

// Aggregation types
enum class AggregationType {
    AVG,
    SUM,
    MIN,
    MAX,
    COUNT,
    FIRST,
    LAST,
    RANGE,    // max - min
    STDDEV,
    VARIANCE,
    PERCENTILE
};

// Downsampling rule
struct DownsamplingRule {
    std::chrono::milliseconds bucket_duration;
    AggregationType aggregation;
    std::chrono::milliseconds retention;  // How long to keep downsampled data
};

// Time-series configuration
struct TimeSeriesConfig {
    std::chrono::milliseconds retention = std::chrono::hours(24);  // Default 24 hours
    size_t chunk_size = 4096;  // Number of samples per chunk
    bool duplicate_policy_last = true;  // true = keep last, false = keep first
    std::vector<DownsamplingRule> downsampling_rules;
    
    // Compression
    bool compression_enabled = true;
    enum class Encoding {
        UNCOMPRESSED,
        DELTA,      // Delta encoding
        DOUBLE_DELTA,  // Delta-of-delta encoding
        GORILLA     // Facebook's Gorilla compression
    } encoding = Encoding::GORILLA;
};

// Time-series database
class TimeSeries {
public:
    explicit TimeSeries(const TimeSeriesConfig& config = {});
    ~TimeSeries();
    
    // Add samples
    bool add(int64_t timestamp, double value, 
            const std::map<std::string, std::string>& labels = {});
    bool add_many(const std::vector<DataPoint>& points);
    
    // Query operations
    std::vector<DataPoint> range(int64_t from_timestamp, 
                                 int64_t to_timestamp,
                                 const std::optional<AggregationType>& aggregation = std::nullopt,
                                 std::optional<std::chrono::milliseconds> bucket_time = std::nullopt);
    
    std::optional<DataPoint> get(int64_t timestamp);
    std::optional<DataPoint> get_last();
    std::optional<DataPoint> get_first();
    
    // Aggregations
    double aggregate(int64_t from_timestamp,
                    int64_t to_timestamp,
                    AggregationType type);
    
    std::vector<double> percentiles(int64_t from_timestamp,
                                   int64_t to_timestamp,
                                   const std::vector<double>& percentiles);
    
    // Downsampling
    void create_rule(const DownsamplingRule& rule);
    void delete_rule(size_t index);
    std::vector<DownsamplingRule> get_rules() const;
    
    // Info and maintenance
    struct TimeSeriesInfo {
        size_t total_samples;
        size_t memory_usage;
        int64_t first_timestamp;
        int64_t last_timestamp;
        size_t chunk_count;
        size_t rules_count;
        std::chrono::milliseconds retention;
    };
    TimeSeriesInfo info() const;
    
    size_t trim(int64_t before_timestamp);
    void clear();
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

// Time-series manager for multiple series
class TimeSeriesManager {
public:
    TimeSeriesManager();
    ~TimeSeriesManager();
    
    // Create/delete time series
    bool create(const std::string& key, const TimeSeriesConfig& config = {});
    bool alter(const std::string& key, const TimeSeriesConfig& config);
    bool del(const std::string& key);
    
    // Add data
    bool add(const std::string& key, int64_t timestamp, double value,
            const std::map<std::string, std::string>& labels = {});
    
    size_t madd(const std::vector<std::tuple<std::string, int64_t, double>>& samples);
    
    // Increment/decrement
    bool incrby(const std::string& key, double value, 
               std::optional<int64_t> timestamp = std::nullopt);
    bool decrby(const std::string& key, double value,
               std::optional<int64_t> timestamp = std::nullopt);
    
    // Query
    std::vector<DataPoint> range(const std::string& key,
                                 int64_t from, int64_t to);
    
    std::vector<DataPoint> revrange(const std::string& key,
                                   int64_t from, int64_t to);
    
    // Multi-series queries
    std::map<std::string, std::vector<DataPoint>> mrange(
        int64_t from, int64_t to,
        const std::vector<std::string>& filter_labels,
        const std::optional<AggregationType>& aggregation = std::nullopt,
        std::optional<std::chrono::milliseconds> bucket_time = std::nullopt);
    
    // Aggregations
    std::optional<double> get(const std::string& key);
    
    std::map<std::string, double> mget(
        const std::vector<std::string>& keys,
        const std::vector<std::string>& filter_labels = {});
    
    // Info
    TimeSeries::TimeSeriesInfo info(const std::string& key);
    std::vector<std::string> queryindex(const std::vector<std::string>& filter_labels);
    
    // Rules and compaction
    void createrule(const std::string& source_key,
                   const std::string& dest_key,
                   const DownsamplingRule& rule);
    
    void deleterule(const std::string& source_key,
                   const std::string& dest_key);
    
private:
    std::unordered_map<std::string, std::unique_ptr<TimeSeries>> series_;
    std::multimap<std::string, std::string> label_index_;  // label -> key mapping
    mutable std::shared_mutex mutex_;
    
    void update_label_index(const std::string& key, 
                          const std::map<std::string, std::string>& labels);
    std::vector<std::string> find_by_labels(const std::vector<std::string>& filter_labels);
};

// Utility functions for time-series analysis
namespace timeseries {
    
    // Moving averages
    std::vector<double> simple_moving_average(const std::vector<DataPoint>& data, size_t window);
    std::vector<double> exponential_moving_average(const std::vector<DataPoint>& data, double alpha);
    std::vector<double> weighted_moving_average(const std::vector<DataPoint>& data, const std::vector<double>& weights);
    
    // Trend detection
    double linear_regression_slope(const std::vector<DataPoint>& data);
    bool is_trending_up(const std::vector<DataPoint>& data, double threshold = 0.0);
    bool is_trending_down(const std::vector<DataPoint>& data, double threshold = 0.0);
    
    // Anomaly detection
    std::vector<size_t> detect_anomalies_zscore(const std::vector<DataPoint>& data, double threshold = 3.0);
    std::vector<size_t> detect_anomalies_mad(const std::vector<DataPoint>& data, double threshold = 3.5);
    
    // Seasonality
    std::vector<double> decompose_seasonal(const std::vector<DataPoint>& data, size_t period);
    std::vector<double> decompose_trend(const std::vector<DataPoint>& data, size_t window);
    
    // Forecasting
    std::vector<DataPoint> forecast_linear(const std::vector<DataPoint>& data, size_t steps);
    std::vector<DataPoint> forecast_arima(const std::vector<DataPoint>& data, size_t p, size_t d, size_t q, size_t steps);
}

} // namespace distcache::store