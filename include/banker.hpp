// Banker's algorithm: deadlock avoidance by only granting requests that keep the system in a safe state.
#pragma once
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <vector>

namespace os {

using Vec = std::vector<int>;
using Matrix = std::vector<Vec>;

struct BankerState {
    Vec available;
    Matrix max, allocation;  // one row per process, one column per resource type

    int processes() const { return static_cast<int>(max.size()); }
    int resources() const { return static_cast<int>(available.size()); }
    int need(int p, int r) const { return max[p][r] - allocation[p][r]; }
};

// Throws std::invalid_argument if the tables do not describe a consistent system.
inline void validate(const BankerState& s) {
    const std::size_t m = s.available.size();
    if (s.max.size() != s.allocation.size()) throw std::invalid_argument("max and allocation need one row per process");
    for (int v : s.available)
        if (v < 0) throw std::invalid_argument("available resources cannot be negative");
    for (std::size_t p = 0; p < s.max.size(); ++p) {
        if (s.max[p].size() != m || s.allocation[p].size() != m)
            throw std::invalid_argument("every row needs one column per resource type");
        for (std::size_t r = 0; r < m; ++r) {
            if (s.allocation[p][r] < 0 || s.max[p][r] < 0) throw std::invalid_argument("amounts cannot be negative");
            if (s.allocation[p][r] > s.max[p][r]) throw std::invalid_argument("a process holds more than its declared maximum");
        }
    }
}

// Returns a safe order of process indices, or nothing if the state is unsafe.
inline std::optional<std::vector<int>> safe_sequence(const BankerState& s) {
    validate(s);
    const int n = s.processes(), m = s.resources();
    Vec work = s.available;
    std::vector<bool> finished(n, false);
    std::vector<int> order;
    while (static_cast<int>(order.size()) < n) {
        bool progressed = false;
        for (int p = 0; p < n; ++p) {
            if (finished[p]) continue;
            bool can_finish = true;
            for (int r = 0; r < m; ++r)
                if (s.need(p, r) > work[r]) { can_finish = false; break; }
            if (!can_finish) continue;
            for (int r = 0; r < m; ++r) work[r] += s.allocation[p][r];  // it finishes and gives everything back
            finished[p] = true;
            order.push_back(p);
            progressed = true;
        }
        if (!progressed) return std::nullopt;
    }
    return order;
}

// Grants the request only if it is valid and the resulting state is still safe.
// A malformed call (unknown process, wrong length, negative amount) throws std::invalid_argument:
// a negative "request" would otherwise silently hand resources back and corrupt the state.
inline bool request_resources(BankerState& s, int p, const Vec& req) {
    validate(s);
    const int m = s.resources();
    if (p < 0 || p >= s.processes()) throw std::invalid_argument("no such process");
    if (static_cast<int>(req.size()) != m) throw std::invalid_argument("a request needs one amount per resource type");
    for (int amount : req)
        if (amount < 0) throw std::invalid_argument("a request cannot be negative");
    for (int r = 0; r < m; ++r) {
        if (req[r] > s.need(p, r)) return false;  // asking for more than it declared
        if (req[r] > s.available[r]) return false;  // not available now: must wait
    }
    BankerState trial = s;
    for (int r = 0; r < m; ++r) {
        trial.available[r] -= req[r];
        trial.allocation[p][r] += req[r];
    }
    if (!safe_sequence(trial)) return false;
    s = trial;
    return true;
}

}  // namespace os
