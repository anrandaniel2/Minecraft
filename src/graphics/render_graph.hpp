#pragma once
// Tiny explicit render graph: passes declare the resources they read and
// write; scheduling is a deterministic topological sort (ties broken by
// insertion order) and cycles are reported rather than silently accepted.
// The Vulkan layer executes passes in this order; resource lifetimes are
// validated here before any GPU work is submitted.
#include <string>
#include <unordered_map>
#include <vector>

namespace obsidian {

struct RenderPassDesc {
    std::string name;
    std::vector<std::string> reads;
    std::vector<std::string> writes;
    int queue = 0; // 0 = graphics, 1 = transfer-only upload passes
};

class RenderGraph {
public:
    void add_pass(RenderPassDesc pass) { passes_.push_back(std::move(pass)); }
    const std::vector<RenderPassDesc>& passes() const { return passes_; }

    // Returns pass indices in execution order, or an empty vector when the
    // graph is cyclic / references an unproduced resource that is not
    // marked external. `error` receives the reason.
    std::vector<size_t> schedule(const std::vector<std::string>& external_resources,
                                 std::string* error = nullptr) const {
        const size_t n = passes_.size();
        std::unordered_map<std::string, size_t> producer;
        for (size_t i = 0; i < n; ++i)
            for (const auto& w : passes_[i].writes) producer[w] = i;
        auto is_external = [&](const std::string& r) {
            for (const auto& e : external_resources)
                if (e == r) return true;
            return false;
        };
        std::vector<std::vector<size_t>> edges(n);
        std::vector<size_t> indegree(n, 0);
        for (size_t i = 0; i < n; ++i) {
            std::vector<size_t> deps;
            for (const auto& r : passes_[i].reads) {
                auto it = producer.find(r);
                if (it == producer.end()) {
                    if (!is_external(r)) {
                        if (error)
                            *error = "pass '" + passes_[i].name +
                                     "' reads unproduced resource '" + r + "'";
                        return {};
                    }
                    continue;
                }
                if (it->second == i) continue;
                bool dup = false;
                for (size_t d : deps) dup = dup || d == it->second;
                if (!dup) deps.push_back(it->second);
            }
            edges[i] = deps;
            indegree[i] = deps.size();
        }
        std::vector<size_t> order;
        std::vector<char> done(n, 0);
        while (order.size() < n) {
            bool progressed = false;
            for (size_t i = 0; i < n; ++i) {
                if (!done[i] && indegree[i] == 0) {
                    done[i] = 1;
                    order.push_back(i);
                    progressed = true;
                    for (size_t j = 0; j < n; ++j) {
                        for (size_t d : edges[j])
                            if (d == i) --indegree[j];
                    }
                }
            }
            if (!progressed) {
                if (error) *error = "render graph cycle detected";
                return {};
            }
        }
        return order;
    }

private:
    std::vector<RenderPassDesc> passes_;
};

} // namespace obsidian
