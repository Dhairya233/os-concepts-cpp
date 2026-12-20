#include <algorithm>
#include <cmath>
#include <exception>
#include <cstdio>
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>

#include "banker.hpp"
#include "paging.hpp"
#include "scheduler.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        ++checks;                                                                \
        if (!(cond)) { ++failures; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)
// The expression must throw std::invalid_argument.
#define CHECK_THROWS(expr)                                                                         \
    do {                                                                                           \
        ++checks;                                                                                  \
        try {                                                                                      \
            (void)(expr);                                                                          \
            ++failures;                                                                            \
            std::printf("FAIL %s:%d  did not throw: %s\n", __FILE__, __LINE__, #expr);             \
        } catch (const std::invalid_argument&) {                                                   \
        }                                                                                          \
    } while (0)
static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

// Whatever the policy, a valid schedule never overlaps and gives each process exactly its burst.
static void check_invariants(const std::vector<os::Process>& procs, const os::Result& r) {
    int prev_end = 0;
    std::vector<int> cpu(procs.size() + 100, 0);
    for (const auto& s : r.gantt) {
        CHECK(s.start >= prev_end);
        CHECK(s.end > s.start);
        prev_end = s.end;
        if (s.pid >= 0) cpu[s.pid] += s.end - s.start;
    }
    for (const auto& p : procs) CHECK(cpu[p.id] == p.burst);
    for (size_t i = 0; i < procs.size(); ++i) {
        CHECK(r.per_process[i].completion >= procs[i].arrival + procs[i].burst);
        CHECK(r.per_process[i].waiting >= 0);
    }
}


// ---------------------------------------------------------------------------------------------
// Bad input must be refused, never hang or corrupt memory
// ---------------------------------------------------------------------------------------------
static void test_invalid_input() {
    using namespace os;
    CHECK_THROWS(simulate({{1, 0, 0, 0}}, Policy::FCFS));      // zero burst used to loop forever
    CHECK_THROWS(simulate({{1, 0, -3, 0}}, Policy::SRTF));     // negative burst used to loop forever
    CHECK_THROWS(simulate({{1, -1, 3, 0}}, Policy::FCFS));     // negative arrival
    CHECK_THROWS(simulate({{1, 0, 3, 0}, {1, 1, 2, 0}}, Policy::SJF));  // duplicate pid
    CHECK_THROWS(simulate({{-4, 0, 3, 0}}, Policy::FCFS));     // negative pid
    CHECK_THROWS(simulate({{1, 0, kMaxBurst + 1, 0}}, Policy::FCFS));
    CHECK_THROWS(simulate({{1, 0, 3, 0}}, Policy::ROUND_ROBIN, 0));
    CHECK_THROWS(simulate({{1, 0, 3, 0}}, Policy::ROUND_ROBIN, -2));
    CHECK(simulate({{1, 0, 3, 0}}, Policy::FCFS, 0).avg_waiting == 0);  // the quantum only matters for Round Robin

    CHECK_THROWS(fifo_faults({1, 2, 3}, 0));  // zero frames used to pop an empty deque (undefined behaviour)
    CHECK_THROWS(lru_faults({1, 2, 3}, -1));
    CHECK_THROWS(optimal_faults({1, 2, 3}, 0));

    BankerState ok;
    ok.available = {3, 3};
    ok.max = {{5, 5}, {3, 3}};
    ok.allocation = {{1, 1}, {1, 1}};
    CHECK(safe_sequence(ok).has_value());
    CHECK_THROWS(request_resources(ok, 0, {-1, 0}));     // a negative request used to *add* resources
    CHECK_THROWS(request_resources(ok, 0, {1}));         // wrong length
    CHECK_THROWS(request_resources(ok, 5, {1, 1}));      // no such process
    CHECK_THROWS(request_resources(ok, -1, {1, 1}));
    BankerState bad = ok;
    bad.allocation[0][0] = 9;                            // holds more than its maximum
    CHECK_THROWS(safe_sequence(bad));
    bad = ok;
    bad.allocation.pop_back();                           // rows do not line up
    CHECK_THROWS(safe_sequence(bad));
    bad = ok;
    bad.max[1] = {3};                                    // ragged row
    CHECK_THROWS(safe_sequence(bad));
    bad = ok;
    bad.available[0] = -1;
    CHECK_THROWS(safe_sequence(bad));
    BankerState empty;
    empty.available = {1, 1};
    CHECK(safe_sequence(empty).has_value() && safe_sequence(empty)->empty());  // no processes is trivially safe
}

static void test_scheduler_edge_cases() {
    using namespace os;
    auto none = simulate({}, Policy::FCFS);
    CHECK(none.gantt.empty() && none.per_process.empty() && near(none.avg_waiting, 0));

    // A huge idle gap is skipped in one step instead of simulated tick by tick.
    auto far = simulate({{1, 1'000'000'000, 2, 0}}, Policy::SRTF);
    CHECK(far.gantt.size() == 2 && far.gantt[0].pid == -1 && far.gantt[0].end == 1'000'000'000);
    CHECK(far.per_process[0].completion == 1'000'000'002 && far.per_process[0].waiting == 0);

    // Idle time in the middle of a run (round robin as well).
    for (auto policy : {Policy::FCFS, Policy::SRTF, Policy::ROUND_ROBIN}) {
        auto r = simulate({{1, 0, 2, 0}, {2, 10, 2, 0}}, policy, 2);
        CHECK(r.gantt.size() == 3 && r.gantt[1].pid == -1 && r.gantt[1].start == 2 && r.gantt[1].end == 10);
    }

    // Ties are broken by arrival, then by input order; a lone process just runs.
    auto tie = simulate({{7, 0, 3, 1}, {8, 0, 3, 1}}, Policy::SJF);
    CHECK(tie.gantt[0].pid == 7 && tie.gantt[1].pid == 8);
    auto solo = simulate({{9, 0, 5, 0}}, Policy::ROUND_ROBIN, 2);
    CHECK(solo.gantt.size() == 1 && solo.gantt[0].end == 5);  // consecutive slices of one process are merged

    // Round robin with q = 1 interleaves strictly.
    auto rr1 = simulate({{1, 0, 2, 0}, {2, 0, 2, 0}}, Policy::ROUND_ROBIN, 1);
    CHECK(rr1.gantt.size() == 4 && rr1.gantt[0].pid == 1 && rr1.gantt[1].pid == 2 && rr1.gantt[2].pid == 1);
    // A process arriving exactly when a quantum expires queues ahead of the one that was preempted.
    auto arrive = simulate({{1, 0, 6, 0}, {2, 2, 2, 0}}, Policy::ROUND_ROBIN, 2);
    CHECK(arrive.gantt[1].pid == 2);
    // Non-contiguous ids work (the engine never assumes ids are 0..n-1).
    auto odd = simulate({{40, 0, 2, 0}, {7, 1, 2, 0}}, Policy::FCFS);
    CHECK(odd.per_process[0].id == 40 && odd.per_process[1].id == 7 && odd.gantt[1].pid == 7);
}

// ---------------------------------------------------------------------------------------------
// Randomised properties (fixed seed, so a failure is reproducible)
// ---------------------------------------------------------------------------------------------
static std::vector<os::Process> random_workload(std::mt19937& rng) {
    std::uniform_int_distribution<int> count(1, 7), arrival(0, 20), burst(1, 12), prio(0, 4);
    std::vector<os::Process> procs;
    const int n = count(rng);
    for (int i = 0; i < n; ++i) procs.push_back({i + 1, arrival(rng), burst(rng), prio(rng)});
    return procs;
}

static void test_scheduler_properties() {
    using namespace os;
    std::mt19937 rng(20260210);
    const Policy all[] = {Policy::FCFS, Policy::SJF, Policy::SRTF, Policy::PRIORITY, Policy::PRIORITY_PREEMPTIVE, Policy::ROUND_ROBIN};
    for (int round = 0; round < 1500; ++round) {
        auto procs = random_workload(rng);
        const int quantum = 1 + static_cast<int>(rng() % 5);
        int total_burst = 0;
        for (const auto& p : procs) total_burst += p.burst;
        const auto srtf = simulate(procs, Policy::SRTF);
        for (auto policy : all) {
            const auto r = simulate(procs, policy, quantum);
            check_invariants(procs, r);
            // the chart is one unbroken timeline from 0 to the last completion
            int busy = 0, cursor = 0, last_completion = 0;
            for (const auto& m : r.per_process) last_completion = std::max(last_completion, m.completion);
            for (const auto& s : r.gantt) {
                CHECK(s.start == cursor);
                cursor = s.end;
                if (s.pid >= 0) busy += s.end - s.start;
            }
            CHECK(cursor == last_completion);
            CHECK(busy == total_burst);
            // the metrics agree with their definitions
            for (size_t i = 0; i < procs.size(); ++i) {
                const auto& m = r.per_process[i];
                CHECK(m.turnaround == m.completion - procs[i].arrival);
                CHECK(m.waiting == m.turnaround - procs[i].burst);
                CHECK(m.response >= 0 && m.response <= m.waiting);
            }
            // SRTF minimises average waiting time, so nothing can beat it
            CHECK(srtf.avg_waiting <= r.avg_waiting + 1e-9);
            // non-preemptive policies run each process in a single piece
            if (policy == Policy::FCFS || policy == Policy::SJF || policy == Policy::PRIORITY) {
                std::set<int> seen;
                for (const auto& s : r.gantt)
                    if (s.pid >= 0) CHECK(seen.insert(s.pid).second);
            }
        }
        // FCFS finishes processes in arrival order
        const auto fcfs = simulate(procs, Policy::FCFS);
        for (size_t i = 0; i < procs.size(); ++i)
            for (size_t j = 0; j < procs.size(); ++j)
                if (procs[i].arrival < procs[j].arrival) CHECK(fcfs.per_process[i].completion < fcfs.per_process[j].completion);
    }
}

static void test_paging_properties() {
    using namespace os;
    std::mt19937 rng(7);
    for (int round = 0; round < 1500; ++round) {
        const int pages = 1 + static_cast<int>(rng() % 8), length = 1 + static_cast<int>(rng() % 40);
        std::vector<int> refs(length);
        for (int& r : refs) r = static_cast<int>(rng() % pages);
        const int distinct = static_cast<int>(std::set<int>(refs.begin(), refs.end()).size());
        int prev_lru = 1 << 30, prev_opt = 1 << 30;
        for (int f = 1; f <= pages + 1; ++f) {
            const int fifo = fifo_faults(refs, f), lru = lru_faults(refs, f), opt = optimal_faults(refs, f);
            for (int faults : {fifo, lru, opt}) CHECK(faults >= distinct && faults <= length);  // each page faults at least once
            CHECK(opt <= lru && opt <= fifo);   // Optimal is the yardstick
            CHECK(lru <= prev_lru);             // LRU and Optimal are "stack algorithms": more frames never hurts
            CHECK(opt <= prev_opt);
            prev_lru = lru;
            prev_opt = opt;
            if (f >= distinct) CHECK(fifo == distinct && lru == distinct && opt == distinct);  // everything fits: only cold faults
        }
        CHECK(fifo_faults(refs, 1) == lru_faults(refs, 1) && lru_faults(refs, 1) == optimal_faults(refs, 1));  // one frame: all equal
    }
    CHECK(fifo_faults({}, 3) == 0 && lru_faults({}, 3) == 0 && optimal_faults({}, 3) == 0);
}

// Brute force: is there ANY order in which every process can finish?
static bool any_safe_order(const os::BankerState& s) {
    std::vector<int> order(s.processes());
    std::iota(order.begin(), order.end(), 0);
    do {
        os::Vec work = s.available;
        bool ok = true;
        for (int p : order) {
            for (int r = 0; r < s.resources(); ++r)
                if (s.need(p, r) > work[r]) { ok = false; break; }
            if (!ok) break;
            for (int r = 0; r < s.resources(); ++r) work[r] += s.allocation[p][r];
        }
        if (ok) return true;
    } while (std::next_permutation(order.begin(), order.end()));
    return false;
}

static void test_banker_properties() {
    using namespace os;
    std::mt19937 rng(99);
    int safe_states = 0, unsafe_states = 0, granted = 0, denied = 0;
    for (int round = 0; round < 3000; ++round) {
        const int n = 1 + static_cast<int>(rng() % 5), m = 1 + static_cast<int>(rng() % 3);
        BankerState s;
        s.available.resize(m);
        for (int& a : s.available) a = static_cast<int>(rng() % 5);
        for (int p = 0; p < n; ++p) {
            Vec mx(m), al(m);
            for (int r = 0; r < m; ++r) {
                mx[r] = static_cast<int>(rng() % 7);
                al[r] = static_cast<int>(rng() % (mx[r] + 1));
            }
            s.max.push_back(mx);
            s.allocation.push_back(al);
        }
        const auto seq = safe_sequence(s);
        CHECK(seq.has_value() == any_safe_order(s));  // the greedy algorithm agrees with exhaustive search
        if (seq) {
            ++safe_states;
            CHECK(static_cast<int>(seq->size()) == n);
            CHECK(std::set<int>(seq->begin(), seq->end()).size() == static_cast<size_t>(n));  // a permutation
            Vec work = s.available;  // replaying the sequence must really work
            for (int p : *seq) {
                for (int r = 0; r < m; ++r) {
                    CHECK(s.need(p, r) <= work[r]);
                    work[r] += s.allocation[p][r];
                }
            }
        } else {
            ++unsafe_states;
        }
        // a random request: granted only if valid and the result is safe; a refusal changes nothing
        const int p = static_cast<int>(rng() % n);
        Vec req(m);
        for (int r = 0; r < m; ++r) req[r] = static_cast<int>(rng() % 4);
        const BankerState before = s;
        const bool ok = request_resources(s, p, req);
        if (ok) {
            ++granted;
            CHECK(safe_sequence(s).has_value());
            for (int r = 0; r < m; ++r) {
                CHECK(s.available[r] == before.available[r] - req[r]);
                CHECK(s.allocation[p][r] == before.allocation[p][r] + req[r]);
                CHECK(req[r] <= before.need(p, r) && req[r] <= before.available[r]);
            }
        } else {
            ++denied;
            CHECK(s.available == before.available && s.allocation == before.allocation && s.max == before.max);
        }
    }
    CHECK(safe_states > 100 && unsafe_states > 100 && granted > 100 && denied > 100);  // the random states exercised both outcomes
}

static int run_all() {
    using namespace os;
    // --- Scheduling ---
    std::vector<Process> a = {{1, 0, 5, 0}, {2, 1, 3, 0}, {3, 2, 8, 0}, {4, 3, 6, 0}};
    auto fcfs = simulate(a, Policy::FCFS);
    CHECK(fcfs.per_process[0].completion == 5 && fcfs.per_process[3].completion == 22);
    CHECK(near(fcfs.avg_waiting, 5.75));
    auto sjf = simulate(a, Policy::SJF);
    CHECK(near(sjf.avg_waiting, 5.25));  // P1 0, P2 4, P4 5, P3 12

    std::vector<Process> b = {{1, 0, 8, 0}, {2, 1, 4, 0}, {3, 2, 9, 0}, {4, 3, 5, 0}};  // textbook SRTF case
    auto srtf = simulate(b, Policy::SRTF);
    CHECK(near(srtf.avg_waiting, 6.5));

    std::vector<Process> c = {{1, 0, 24, 0}, {2, 0, 3, 0}, {3, 0, 3, 0}};  // textbook Round Robin, q = 4
    auto rr = simulate(c, Policy::ROUND_ROBIN, 4);
    CHECK(rr.per_process[0].waiting == 6 && rr.per_process[1].waiting == 4 && rr.per_process[2].waiting == 7);

    std::vector<Process> d = {{1, 0, 4, 3}, {2, 1, 3, 1}, {3, 2, 2, 2}};
    auto prio = simulate(d, Policy::PRIORITY);
    CHECK(prio.gantt[0].pid == 1 && prio.gantt[1].pid == 2);  // P1 finishes first, then best priority
    auto prio_p = simulate(d, Policy::PRIORITY_PREEMPTIVE);
    CHECK(prio_p.gantt[1].pid == 2);  // P2 preempts P1 at t = 1

    std::vector<Process> gap = {{1, 5, 2, 0}};  // CPU idles until the process arrives
    auto idle = simulate(gap, Policy::FCFS);
    CHECK(idle.gantt.front().pid == -1 && idle.gantt.front().end == 5);

    for (auto p : {Policy::FCFS, Policy::SJF, Policy::SRTF, Policy::PRIORITY, Policy::PRIORITY_PREEMPTIVE, Policy::ROUND_ROBIN}) {
        for (const auto* set : {&a, &b, &c, &d, &gap}) check_invariants(*set, simulate(*set, p, 3));
    }
    // SRTF is provably optimal for average waiting time.
    for (auto p : {Policy::FCFS, Policy::SJF, Policy::ROUND_ROBIN})
        CHECK(srtf.avg_waiting <= simulate(b, p, 4).avg_waiting + 1e-9);

    // --- Paging ---
    std::vector<int> belady = {1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5};
    CHECK(fifo_faults(belady, 3) == 9);
    CHECK(fifo_faults(belady, 4) == 10);  // Belady's anomaly: more frames, more faults
    CHECK(lru_faults(belady, 3) == 10 && lru_faults(belady, 4) == 8);
    CHECK(optimal_faults(belady, 3) == 7);
    std::vector<int> text = {7, 0, 1, 2, 0, 3, 0, 4, 2, 3, 0, 3, 2, 1, 2, 0, 1, 7, 0, 1};
    CHECK(fifo_faults(text, 3) == 15 && lru_faults(text, 3) == 12 && optimal_faults(text, 3) == 9);
    for (int f = 1; f <= 6; ++f) CHECK(optimal_faults(text, f) <= lru_faults(text, f));

    // --- Banker's algorithm ---
    BankerState s;
    s.available = {3, 3, 2};
    s.max = {{7, 5, 3}, {3, 2, 2}, {9, 0, 2}, {2, 2, 2}, {4, 3, 3}};
    s.allocation = {{0, 1, 0}, {2, 0, 0}, {3, 0, 2}, {2, 1, 1}, {0, 0, 2}};
    auto seq = safe_sequence(s);
    CHECK(seq.has_value() && *seq == (std::vector<int>{1, 3, 4, 0, 2}));
    CHECK(request_resources(s, 1, {1, 0, 2}));    // safe, granted
    CHECK(!request_resources(s, 4, {3, 3, 0}));   // more than available
    CHECK(!request_resources(s, 0, {0, 2, 0}));   // available, but leaves the system unsafe

    test_invalid_input();
    test_scheduler_edge_cases();
    test_scheduler_properties();
    test_paging_properties();
    test_banker_properties();

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}

int main() {
    try {
        return run_all();
    } catch (const std::exception& e) {  // a failing test must report itself, not crash with an uncaught exception
        std::fprintf(stderr, "unexpected exception: %s\n", e.what());
        return 2;
    }
}
