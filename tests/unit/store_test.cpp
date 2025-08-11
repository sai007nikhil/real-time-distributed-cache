#include <gtest/gtest.h>
#include "store/kv_store.h"
#include <thread>
#include <chrono>

using namespace distcache::store;
using namespace std::chrono_literals;

class KVStoreTest : public ::testing::Test {
protected:
    std::unique_ptr<KVStore> store;
    
    void SetUp() override {
        store = create_memory_store();
    }
};

TEST_F(KVStoreTest, BasicSetGet) {
    EXPECT_TRUE(store->set("key1", "value1"));
    auto value = store->get("key1");
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), "value1");
}

TEST_F(KVStoreTest, GetNonExistent) {
    auto value = store->get("nonexistent");
    EXPECT_FALSE(value.has_value());
}

TEST_F(KVStoreTest, Delete) {
    store->set("key1", "value1");
    EXPECT_TRUE(store->exists("key1"));
    EXPECT_TRUE(store->del("key1"));
    EXPECT_FALSE(store->exists("key1"));
    EXPECT_FALSE(store->del("key1"));  // Delete non-existent
}

TEST_F(KVStoreTest, SetModeNX) {
    SetOptions nx_opts;
    nx_opts.mode = SetMode::NX;
    
    EXPECT_TRUE(store->set("key1", "value1", nx_opts));
    EXPECT_FALSE(store->set("key1", "value2", nx_opts));  // Should fail
    
    auto value = store->get("key1");
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), "value1");  // Value unchanged
}

TEST_F(KVStoreTest, SetModeXX) {
    SetOptions xx_opts;
    xx_opts.mode = SetMode::XX;
    
    EXPECT_FALSE(store->set("key1", "value1", xx_opts));  // Key doesn't exist
    
    store->set("key1", "initial");
    EXPECT_TRUE(store->set("key1", "updated", xx_opts));  // Should succeed
    
    auto value = store->get("key1");
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(value.value(), "updated");
}

TEST_F(KVStoreTest, TTLExpiration) {
    SetOptions opts;
    opts.ttl = 100ms;
    
    store->set("key1", "value1", opts);
    EXPECT_TRUE(store->exists("key1"));
    
    std::this_thread::sleep_for(150ms);
    
    EXPECT_FALSE(store->exists("key1"));
    auto value = store->get("key1");
    EXPECT_FALSE(value.has_value());
}

TEST_F(KVStoreTest, ExpireCommand) {
    store->set("key1", "value1");
    EXPECT_TRUE(store->expire("key1", 1s));
    
    auto ttl = store->ttl("key1");
    ASSERT_TRUE(ttl.has_value());
    EXPECT_GE(ttl.value().count(), 0);
    EXPECT_LE(ttl.value().count(), 1);
}

TEST_F(KVStoreTest, PersistCommand) {
    SetOptions opts;
    opts.ttl = 10s;
    
    store->set("key1", "value1", opts);
    
    auto ttl = store->ttl("key1");
    ASSERT_TRUE(ttl.has_value());
    EXPECT_GT(ttl.value().count(), 0);
    
    EXPECT_TRUE(store->persist("key1"));
    
    ttl = store->ttl("key1");
    ASSERT_TRUE(ttl.has_value());
    EXPECT_EQ(ttl.value().count(), -1);  // No TTL
}

TEST_F(KVStoreTest, MultiGet) {
    store->set("key1", "value1");
    store->set("key2", "value2");
    store->set("key3", "value3");
    
    auto values = store->mget({"key1", "nonexistent", "key3", "key2"});
    
    ASSERT_EQ(values.size(), 4);
    ASSERT_TRUE(values[0].has_value());
    EXPECT_EQ(values[0].value(), "value1");
    EXPECT_FALSE(values[1].has_value());
    ASSERT_TRUE(values[2].has_value());
    EXPECT_EQ(values[2].value(), "value3");
    ASSERT_TRUE(values[3].has_value());
    EXPECT_EQ(values[3].value(), "value2");
}

TEST_F(KVStoreTest, MultiSet) {
    std::vector<std::pair<std::string, std::string>> kvs = {
        {"key1", "value1"},
        {"key2", "value2"},
        {"key3", "value3"}
    };
    
    EXPECT_TRUE(store->mset(kvs));
    
    EXPECT_EQ(store->get("key1").value(), "value1");
    EXPECT_EQ(store->get("key2").value(), "value2");
    EXPECT_EQ(store->get("key3").value(), "value3");
}

TEST_F(KVStoreTest, KeysPattern) {
    store->set("user:1", "Alice");
    store->set("user:2", "Bob");
    store->set("user:3", "Charlie");
    store->set("post:1", "Hello");
    store->set("post:2", "World");
    
    auto all_keys = store->keys("*");
    EXPECT_EQ(all_keys.size(), 5);
    
    auto user_keys = store->keys("user:*");
    EXPECT_EQ(user_keys.size(), 3);
    
    auto post_keys = store->keys("post:*");
    EXPECT_EQ(post_keys.size(), 2);
}

TEST_F(KVStoreTest, Metadata) {
    store->set("key1", "value1");
    
    auto metadata = store->get_metadata("key1");
    ASSERT_TRUE(metadata.has_value());
    EXPECT_EQ(metadata->value_size, 6);
    EXPECT_EQ(metadata->access_count, 0);
    EXPECT_FALSE(metadata->has_ttl);
    
    store->get("key1");  // Access the key
    
    metadata = store->get_metadata("key1");
    ASSERT_TRUE(metadata.has_value());
    EXPECT_EQ(metadata->access_count, 1);
}

TEST_F(KVStoreTest, SizeAndClear) {
    EXPECT_EQ(store->size(), 0);
    
    store->set("key1", "value1");
    store->set("key2", "value2");
    EXPECT_EQ(store->size(), 2);
    
    store->clear();
    EXPECT_EQ(store->size(), 0);
}

TEST_F(KVStoreTest, MemoryUsage) {
    auto initial_usage = store->memory_usage();
    
    store->set("key1", "value1");
    store->set("key2", "value2");
    
    auto after_usage = store->memory_usage();
    EXPECT_GT(after_usage, initial_usage);
}