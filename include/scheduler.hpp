// CPU scheduling simulator: FCFS, SJF, SRTF, Priority (both kinds) and Round Robin.
// One tick-based engine runs every policy, so the policies differ only in "who runs next".
#pragma once
#include <algorithm>
#include <limits>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace os {

struct Process {
    int id;
    int arrival;
    int burst;
    int priority = 0;  // lower number = more important
};

struct Slice {  // one block of the Gantt chart; pid == -1 means the CPU was idle
    int pid;
    int start;
    int end;
};

struct Metrics {
    int id;
    int completion;
    int turnaround;  // completion - arrival
    int waiting;     // turnaround - burst
    int response;    // first time on CPU - arrival
};

struct Result {
    std::vector<Slice> gantt;
    std::vector<Metrics> per_process;  // same order as the input
    double avg_waiting = 0, avg_turnaround = 0, avg_response = 0;
};

enum class Policy { FCFS, SJF, SRTF, PRIORITY, PRIORITY_PREEMPTIVE, ROUND_ROBIN };

inline const char* name(Policy p) {
    switch (p) {
        case Policy::FCFS: return "FCFS";
        case Policy::SJF: return "SJF (non-preemptive)";
        case Policy::SRTF: return "SRTF (preemptive SJF)";
        case Policy::PRIORITY: return "Priority (non-preemptive)";
        case Policy::PRIORITY_PREEMPTIVE: return "Priority (preemptive)";
        case Policy::ROUND_ROBIN: return "Round Robin";
    }
    return "?";
}

// The engine advances one tick at a time while a process runs, so each burst is capped to keep a
// simulation from running for minutes by accident.
constexpr int kMaxBurst = 1'000'000;

// Throws std::invalid_argument for input that would make the simulation meaningless or never finish.
inline void validate(const std::vector<Process>& procs, Policy policy, int quantum) {
    if (policy == Policy::ROUND_ROBIN && quantum <= 0) throw std::invalid_argument("quantum must be positive");
    std::set<int> ids;
    for (const auto& p : procs) {
        if (p.burst <= 0) throw std::invalid_argument("burst time must be positive (process " + std::to_string(p.id) + ")");
        if (p.burst > kMaxBurst) throw std::invalid_argument("burst time is too large (process " + std::to_string(p.id) + ")");
        if (p.arrival < 0) throw std::invalid_argument("arrival time cannot be negative (process " + std::to_string(p.id) + ")");
        if (p.id < 0) throw std::invalid_argument("process ids cannot be negative");
        if (!ids.insert(p.id).second) throw std::invalid_argument("duplicate process id " + std::to_string(p.id));
    }
}

inline Result simulate(const std::vector<Process>& procs, Policy policy, int quantum = 4) {
    validate(procs, policy, quantum);
    const int n = static_cast<int>(procs.size());
    Result res;
    res.per_process.resize(n);
    std::vector<int> remaining(n), first_run(n, -1), completion(n, 0);
    std::vector<bool> admitted(n, false);
    for (int i = 0; i < n; ++i) remaining[i] = procs[i].burst;

    // Admission order: by arrival time, then by input position.
    std::vector<int> by_arrival(n);
    for (int i = 0; i < n; ++i) by_arrival[i] = i;
    std::stable_sort(by_arrival.begin(), by_arrival.end(),
                     [&](int a, int b) { return procs[a].arrival < procs[b].arrival; });

    std::queue<int> rr_queue;
    auto admit = [&](int t) {
        for (int i : by_arrival)
            if (!admitted[i] && procs[i].arrival <= t) {
                admitted[i] = true;
                if (policy == Policy::ROUND_ROBIN) rr_queue.push(i);
            }
    };

    const bool preemptive = policy == Policy::SRTF || policy == Policy::PRIORITY_PREEMPTIVE;
    auto key = [&](int i) {  // smaller key runs first
        switch (policy) {
            case Policy::FCFS: return procs[i].arrival;
            case Policy::SJF: return procs[i].burst;
            case Policy::SRTF: return remaining[i];
            default: return procs[i].priority;
        }
    };
    auto pick = [&](int t) {
        int best = -1;
        for (int i = 0; i < n; ++i) {
            if (remaining[i] == 0 || procs[i].arrival > t) continue;
            if (best == -1 || key(i) < key(best) ||
                (key(i) == key(best) && procs[i].arrival < procs[best].arrival))
                best = i;
        }
        return best;
    };

    // Appends to the Gantt chart, merging with the previous slice when it is the same process.
    auto record = [&](int pid, int start, int end) {
        if (!res.gantt.empty() && res.gantt.back().pid == pid && res.gantt.back().end == start)
            res.gantt.back().end = end;
        else
            res.gantt.push_back({pid, start, end});
    };

    int t = 0, done = 0, current = -1, slice_left = 0;
    while (done < n) {
        admit(t);
        if (policy == Policy::ROUND_ROBIN) {
            if (current == -1 && !rr_queue.empty()) {
                current = rr_queue.front();
                rr_queue.pop();
                slice_left = quantum;
            }
        } else if (current == -1 || preemptive) {
            current = pick(t);
        }

        if (current == -1) {  // nothing is ready: jump straight to the next arrival instead of idling tick by tick
            int next = std::numeric_limits<int>::max();
            for (int i = 0; i < n; ++i)
                if (!admitted[i]) next = std::min(next, procs[i].arrival);
            if (next == std::numeric_limits<int>::max()) break;  // cannot happen: unfinished work implies a future arrival
            record(-1, t, next);
            t = next;
            continue;
        }

        if (first_run[current] == -1) first_run[current] = t;
        --remaining[current];
        record(procs[current].id, t, t + 1);
        ++t;

        if (remaining[current] == 0) {
            completion[current] = t;
            ++done;
            admit(t);
            current = -1;
        } else if (policy == Policy::ROUND_ROBIN && --slice_left == 0) {
            admit(t);  // arrivals at time t join the queue before the preempted process
            rr_queue.push(current);
            current = -1;
        }
    }

    for (int i = 0; i < n; ++i) {
        Metrics& m = res.per_process[i];
        m.id = procs[i].id;
        m.completion = completion[i];
        m.turnaround = completion[i] - procs[i].arrival;
        m.waiting = m.turnaround - procs[i].burst;
        m.response = first_run[i] - procs[i].arrival;
        res.avg_waiting += m.waiting;
        res.avg_turnaround += m.turnaround;
        res.avg_response += m.response;
    }
    if (n > 0) {
        res.avg_waiting /= n;
        res.avg_turnaround /= n;
        res.avg_response /= n;
    }
    return res;
}

}  // namespace os
