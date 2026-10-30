// Page replacement: FIFO, LRU and Optimal. Each returns the number of page faults.
#pragma once
#include <algorithm>
#include <deque>
#include <stdexcept>
#include <vector>

namespace os {

// Every function needs at least one frame; with zero frames there is nowhere to put a page.
inline void require_frames(int frames) {
    if (frames < 1) throw std::invalid_argument("frames must be at least 1");
}

inline int fifo_faults(const std::vector<int>& refs, int frames) {
    require_frames(frames);
    std::deque<int> memory;
    int faults = 0;
    for (int page : refs) {
        if (std::find(memory.begin(), memory.end(), page) != memory.end()) continue;
        ++faults;
        if (static_cast<int>(memory.size()) == frames) memory.pop_front();
        memory.push_back(page);
    }
    return faults;
}

inline int lru_faults(const std::vector<int>& refs, int frames) {
    require_frames(frames);
    std::vector<int> memory;  // front = least recently used, back = most recently used
    int faults = 0;
    for (int page : refs) {
        auto it = std::find(memory.begin(), memory.end(), page);
        if (it != memory.end()) {
            memory.erase(it);  // hit: move to the back
        } else {
            ++faults;
            if (static_cast<int>(memory.size()) == frames) memory.erase(memory.begin());
        }
        memory.push_back(page);
    }
    return faults;
}

// Evict the page whose next use is furthest in the future (or never). Needs the whole future,
// so it is only a yardstick for the other algorithms, not something a real OS can run.
inline int optimal_faults(const std::vector<int>& refs, int frames) {
    require_frames(frames);
    std::vector<int> memory;
    int faults = 0;
    for (size_t i = 0; i < refs.size(); ++i) {
        int page = refs[i];
        if (std::find(memory.begin(), memory.end(), page) != memory.end()) continue;
        ++faults;
        if (static_cast<int>(memory.size()) < frames) {
            memory.push_back(page);
            continue;
        }
        size_t victim = 0, furthest = 0;
        for (size_t m = 0; m < memory.size(); ++m) {
            size_t next = refs.size();  // "never used again"
            for (size_t j = i + 1; j < refs.size(); ++j)
                if (refs[j] == memory[m]) { next = j; break; }
            if (next > furthest || m == 0) { furthest = next; victim = m; }
        }
        memory[victim] = page;
    }
    return faults;
}

}  // namespace os
