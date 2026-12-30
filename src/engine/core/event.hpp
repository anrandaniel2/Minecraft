#pragma once
// Small synchronous event bus. Events are plain values carrying a type tag;
// subscribers are called in subscription order on the publishing thread.
// Async producers must publish from their own thread (bus itself is locked).
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace obsidian {

struct Event {
    std::string type;
    int64_t a = 0, b = 0, c = 0;      // generic integer payload (ids, coords)
    double x = 0.0, y = 0.0, z = 0.0; // generic vector payload
    std::string text;                  // generic string payload
};

class EventBus {
public:
    using Handler = std::function<void(const Event&)>;
    uint64_t subscribe(const std::string& type, Handler handler) {
        std::lock_guard<std::mutex> lock(mutex_);
        uint64_t id = next_id_++;
        handlers_[type].push_back({id, std::move(handler)});
        return id;
    }
    void subscribe_all(Handler handler) {
        std::lock_guard<std::mutex> lock(mutex_);
        any_handlers_.push_back({next_id_++, std::move(handler)});
    }
    void publish(const Event& event) {
        std::vector<Handler> handlers;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = handlers_.find(event.type);
            if (it != handlers_.end())
                for (auto& [id, h] : it->second) handlers.push_back(h);
            for (auto& [id, h] : any_handlers_) handlers.push_back(h);
        }
        for (auto& h : handlers) h(event);
    }
    size_t subscriber_count(const std::string& type) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = handlers_.find(type);
        return it == handlers_.end() ? 0 : it->second.size();
    }

private:
    std::mutex mutex_;
    std::unordered_map<std::string, std::vector<std::pair<uint64_t, Handler>>> handlers_;
    std::vector<std::pair<uint64_t, Handler>> any_handlers_;
    uint64_t next_id_ = 1;
};

} // namespace obsidian
