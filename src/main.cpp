// Demo program. Usage: os_demo [all | gantt | schedule | paging | banker]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

#include "banker.hpp"
#include "paging.hpp"
#include "scheduler.hpp"

// Draws the Gantt chart as text:  |P1      |P2 |...   with the start times underneath.
static void print_gantt(const std::vector<os::Slice>& gantt) {
    std::string bar, times;
    for (const auto& s : gantt) {
        const std::string label = s.pid < 0 ? "--" : "P" + std::to_string(s.pid);
        const std::size_t width = std::max<std::size_t>(static_cast<std::size_t>(s.end - s.start) * 3, label.size() + 1);
        times.resize(bar.size(), ' ');
        times += std::to_string(s.start);
        std::string cell = "|" + label;
        cell.resize(width, ' ');
        bar += cell;
    }
    bar += "|";
    times.resize(bar.size() - 1, ' ');
    times += std::to_string(gantt.back().end);
    std::printf("  %s\n  %s\n", bar.c_str(), times.c_str());
}

static void show(const std::vector<os::Process>& procs, os::Policy policy, int quantum) {
    const auto r = os::simulate(procs, policy, quantum);
    std::printf("\n== %s%s ==\n", os::name(policy),
                policy == os::Policy::ROUND_ROBIN ? (" q=" + std::to_string(quantum)).c_str() : "");
    print_gantt(r.gantt);
    std::printf("  PID  completion  turnaround  waiting  response\n");
    for (const auto& m : r.per_process)
        std::printf("  P%-3d %10d %11d %8d %9d\n", m.id, m.completion, m.turnaround, m.waiting, m.response);
    std::printf("  average waiting %.2f | turnaround %.2f | response %.2f\n", r.avg_waiting, r.avg_turnaround, r.avg_response);
}

static const std::vector<os::Process> kProcs = {{1, 0, 8, 2}, {2, 1, 4, 1}, {3, 2, 9, 3}, {4, 3, 5, 2}};
static const os::Policy kPolicies[] = {os::Policy::FCFS, os::Policy::SJF, os::Policy::SRTF,
                                       os::Policy::PRIORITY, os::Policy::PRIORITY_PREEMPTIVE, os::Policy::ROUND_ROBIN};

static void heading() {
    std::printf("CPU scheduling: four processes (PID arrival burst priority): P1 0 8 2 | P2 1 4 1 | P3 2 9 3 | P4 3 5 2\n");
}

// Only the Gantt chart of each policy, then the comparison table.
static void run_gantt() {
    heading();
    for (auto p : kPolicies) {
        std::printf("\n%s%s\n", os::name(p), p == os::Policy::ROUND_ROBIN ? " q=3" : "");
        print_gantt(os::simulate(kProcs, p, 3).gantt);
    }
    std::printf("\nAverages (lower is better)\n  %-26s %8s %11s %9s\n", "policy", "waiting", "turnaround", "response");
    for (auto p : kPolicies) {
        const auto r = os::simulate(kProcs, p, 3);
        std::printf("  %-26s %8.2f %11.2f %9.2f\n", os::name(p), r.avg_waiting, r.avg_turnaround, r.avg_response);
    }
}

// The full per-process tables.
static void run_schedule() {
    heading();
    for (auto p : kPolicies) show(kProcs, p, 3);
}

static void run_paging() {
    const std::vector<int> refs = {1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5};
    std::printf("Page faults for the reference string 1 2 3 4 1 2 5 1 2 3 4 5\n");
    std::printf("  frames  FIFO  LRU  OPT\n");
    for (int f = 1; f <= 5; ++f)
        std::printf("  %6d %5d %4d %4d\n", f, os::fifo_faults(refs, f), os::lru_faults(refs, f), os::optimal_faults(refs, f));
    std::printf("Belady's anomaly: FIFO has %d faults with 3 frames but %d with 4. LRU never does that.\n",
                os::fifo_faults(refs, 3), os::fifo_faults(refs, 4));
}

static void run_banker() {
    os::BankerState s;
    s.available = {3, 3, 2};
    s.max = {{7, 5, 3}, {3, 2, 2}, {9, 0, 2}, {2, 2, 2}, {4, 3, 3}};
    s.allocation = {{0, 1, 0}, {2, 0, 0}, {3, 0, 2}, {2, 1, 1}, {0, 0, 2}};
    std::printf("Banker's algorithm: 5 processes, 3 resource types, available 3 3 2\n  Safe sequence:");
    if (const auto seq = os::safe_sequence(s))
        for (int p : *seq) std::printf(" P%d", p);
    std::printf("\n");
    std::printf("  P1 requests (1 0 2): %s\n", os::request_resources(s, 1, {1, 0, 2}) ? "GRANTED, the state stays safe" : "denied");
    std::printf("  P4 requests (3 3 0): %s\n", os::request_resources(s, 4, {3, 3, 0}) ? "granted" : "DENIED, more than is available");
    std::printf("  P0 requests (0 2 0): %s\n", os::request_resources(s, 0, {0, 2, 0}) ? "granted" : "DENIED, it would leave the system unsafe");
}

static int run(int argc, char** argv) {
    const char* what = argc > 1 ? argv[1] : "all";
    if (!std::strcmp(what, "gantt")) {
        run_gantt();
    } else if (!std::strcmp(what, "schedule")) {
        run_schedule();
    } else if (!std::strcmp(what, "paging")) {
        run_paging();
    } else if (!std::strcmp(what, "banker")) {
        run_banker();
    } else if (!std::strcmp(what, "all")) {
        run_schedule();
        std::printf("\n");
        run_paging();
        std::printf("\n");
        run_banker();
    } else {
        std::fprintf(stderr, "usage: %s [all | gantt | schedule | paging | banker]\n", argv[0]);
        return 2;
    }
    return 0;
}

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {  // bad input must end with a message, not an uncaught exception
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
