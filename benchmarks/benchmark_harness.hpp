#pragma once

#include <cstddef>

#include <algorithm>
#include <chrono>
#include <limits>
#include <utility>

namespace bitcal::bench {

// 成对测量交替先后；warmup 与样本数均为偶数，保证两侧先测次数相同。
inline constexpr std::size_t default_warmup_iterations = 100;
inline constexpr std::size_t default_samples = 26;
// 亚纳秒操作在 5000 次迭代下的单样本窗口只有数微秒，计时量化噪声占比过高。
inline constexpr std::size_t default_iterations_per_sample = 50000;

template <typename T>
inline void do_not_optimize(const T& value) {
    asm volatile("" : : "r,m"(value) : "memory");
}

template <typename Func>
double measure_block_ns(Func&& func, const std::size_t iterations_per_sample) {
    // steady_clock：libstdc++ 的 high_resolution_clock 是 system_clock 别名（非单调），计时须单调。
    using clock = std::chrono::steady_clock;

    const auto start = clock::now();
    for (std::size_t iteration = 0; iteration < iterations_per_sample; ++iteration) {
        func();
    }
    const auto end = clock::now();
    return std::chrono::duration<double, std::nano>(end - start).count() / static_cast<double>(iterations_per_sample);
}

// 成对测量在同一轮样本内交替先后，避免长时间先测一方、后测另一方，
// 把机器负载漂移或频率变化系统性归因给其中一方。返回两侧逐次操作耗时的
// 样本最小值：min-of-N 是抗负载尖峰最稳的统计量，亚纳秒行的噪声限制见 NOTES.md。
template <typename FirstFunc, typename SecondFunc>
std::pair<double, double> measure_pair_ns(FirstFunc&& first, SecondFunc&& second, const std::size_t warmup,
                                          const std::size_t samples, const std::size_t iterations_per_sample) {
    for (std::size_t i = 0; i < warmup; ++i) {
        if (i % 2 == 0) {
            first();
            second();
        } else {
            second();
            first();
        }
    }

    double first_min = std::numeric_limits<double>::max();
    double second_min = std::numeric_limits<double>::max();

    for (std::size_t sample = 0; sample < samples; ++sample) {
        if (sample % 2 == 0) {
            first_min = std::min(first_min, measure_block_ns(first, iterations_per_sample));
            second_min = std::min(second_min, measure_block_ns(second, iterations_per_sample));
        } else {
            second_min = std::min(second_min, measure_block_ns(second, iterations_per_sample));
            first_min = std::min(first_min, measure_block_ns(first, iterations_per_sample));
        }
    }

    return {first_min, second_min};
}

}  // namespace bitcal::bench
