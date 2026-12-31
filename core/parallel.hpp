#pragma once
#include <algorithm>
#include <atomic>
#include <exception>
#include <thread>
#include <vector>

inline int hardware_threads() { return std::max(1u, std::thread::hardware_concurrency()); }

// f(thread) on each thread. With just one it creates none, so it also works where there are no threads.
template <class F> void on_threads(int threads, F f) {
    std::vector<std::thread> v;
    for (int i = 1; i < threads; i++) v.emplace_back(f, i);
    f(0);
    for (auto& t : v) t.join();
}

// f(from, to) over chunks of [0, n)
template <class F> void parallel_chunks(size_t n, size_t size, F f) {
    std::atomic<size_t> next{0};
    on_threads(int(std::min<size_t>(size_t(hardware_threads()), n / size + 1)), [&](int) {
        for (size_t a; (a = next.fetch_add(size)) < n;) f(a, std::min(n, a + size));
    });
}
