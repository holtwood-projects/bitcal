#include "benchmark_harness.hpp"

#include <cstddef>
#include <cstdint>

#include <iomanip>
#include <iostream>
#include <random>

#include <bitcal/bitcal.hpp>

namespace {

template <std::size_t Bits>
void fill_random(bitcal::bit_block<Bits>& block, std::mt19937_64& rng) {
    auto view = block.view();
    auto* words = view.data();

    for (std::size_t i = 0; i < bitcal::bit_block<Bits>::word_count; ++i) {
        words[i] = rng();
    }
}

template <std::size_t Bits>
void run_bit_and_benchmark(const char* label, std::mt19937_64& rng) {
    bitcal::bit_block<Bits> lhs;
    bitcal::bit_block<Bits> rhs;
    fill_random(lhs, rng);
    fill_random(rhs, rng);

    const auto summary = bitcal::bench::measure_ns(
        [&]() {
            // 输入同样消费，防止编译器把 bit_and 提升为循环不变式或常量传播
            bitcal::bench::do_not_optimize(lhs);
            bitcal::bench::do_not_optimize(rhs);
            auto out = bitcal::bit_and(lhs, rhs);
            bitcal::bench::do_not_optimize(out);
        },
        bitcal::bench::default_warmup_iterations, bitcal::bench::default_samples,
        bitcal::bench::default_iterations_per_sample);

    std::cout << label << ": min " << std::fixed << std::setprecision(2) << summary.min_ns << " ns/op (median "
              << summary.median_ns << ", cv " << summary.cv << ")" << std::endl;
}

void run_all_benchmarks() {
    std::mt19937_64 rng(42);

    std::cout << "=== BitCal benchmark baseline ===" << std::endl;
    std::cout << "profile: warmup " << bitcal::bench::default_warmup_iterations << ", "
              << bitcal::bench::default_samples << " samples x " << bitcal::bench::default_iterations_per_sample
              << " iterations" << std::endl;
    run_bit_and_benchmark<128>("bit_and<128>", rng);
    run_bit_and_benchmark<256>("bit_and<256>", rng);
    run_bit_and_benchmark<512>("bit_and<512>", rng);
    std::cout << "default backend: " << bitcal::bench::active_backend_name() << std::endl;
}

}  // namespace

int main() {
    run_all_benchmarks();
    return 0;
}
