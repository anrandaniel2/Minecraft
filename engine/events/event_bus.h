// =============================================================================
// OBSIDIAN - Event bus
// -----------------------------------------------------------------------------
// Type-keyed publish/subscribe used to decouple gameplay, networking, UI and
// audio. Each event type has its own subscriber list; dispatch is synchronous
// and ordered. A Connection can be dropped to unsubscribe.
// =============================================================================
#pragma once

#include <unordered_map>
#include <vector>
#include <functional>
#include <mutex>
#include <memory>
#include <typeindex>

namespace obsidian::events {

class EventBus {
public:
    // Opaque connection handle; destroying it unsubscribes.
    class Connection {
    public:
        Connection() = default;
        Connection(EventBus* bus, std::type_index ti, size_t id)
            : bus_(bus), ti_(ti), id_(id) {}
        Connection(const Connection&) = delete;
        Connection& operator=(const Connection&) = delete;
        Connection(Connection&& o) noexcept
            : bus_(o.bus_), ti_(o.ti_), id_(o.id_) { o.bus_ = nullptr; }
        ~Connection() { disconnect(); }
        void disconnect() {
            if (bus_) { bus_->unsubscribe(ti_, id_); bus_ = nullptr; }
        }
    private:
        EventBus* bus_ = nullptr;
        std::type_index ti_;
        size_t id_;
    };

    template <typename EventT>
    std::shared_ptr<Connection> subscribe(std::function<void(const EventT&)> handler) {
        std::lock_guard<std::mutex> lk(mtx_);
        size_t id = next_id_++;
        auto& list = handlers_[typeid(EventT)];
        list.emplace_back(id, [h = std::move(handler)](const void* ev) {
            h(*static_cast<const EventT*>(ev));
        });
        return std::make_shared<Connection>(this, typeid(EventT), id);
    }

    template <typename EventT>
    void publish(const EventT& ev) {
        std::vector<std::function<void(const void*)>> snapshot;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            auto it = handlers_.find(typeid(EventT));
            if (it == handlers_.end()) return;
            snapshot.reserve(it->second.size());
            for (auto& [id, fn] : it->second) snapshot.push_back(fn);
        }
        for (auto& fn : snapshot) fn(&ev);
    }

private:
    void unsubscribe(std::type_index ti, size_t id) {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = handlers_.find(ti);
        if (it == handlers_.end()) return;
        auto& list = it->second;
        for (size_t i = 0; i < list.size(); ++i) {
            if (list[i].first == id) {
                list.erase(list.begin() + i);
                break;
            }
        }
        if (list.empty()) handlers_.erase(it);
    }

    std::mutex mtx_;
    size_t next_id_ = 0;
    std::unordered_map<std::type_index, std::vector<std::pair<size_t, std::function<void(const void*)>>>> handlers_;
};

} // namespace obsidian::events
