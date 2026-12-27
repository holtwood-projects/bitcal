#include "benchmark_harness.hpp"

#include <cstddef>
#include <cstdint>

#include <array>
#include <bitset>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>

#include <bitcal/bitcal.hpp>

namespace {

// volatile：让 shift count 保持运行时值，避免 inline 后被常量折叠成专用路径。
const volatile std::size_t g_shift_count = 65;

template <std::size_t Bits>
using word_array = std::array<std::uint64_t, Bits / 64>;

void print_header() {
    std::cout << "\n";
    std::cout << "| Operation               | BitCal min (ns) | std::bitset min (ns) | std/BitCal |\n";
    std::cout << "|-------------------------|-----------------|----------------------|------------|\n";
}

void print_row(const std::string& op, const double bitcal_ns, const double std_ns) {
    const auto ratio = bitcal_ns == 0.0 ? 0.0 : (std_ns / bitcal_ns);
    std::cout << "| " << std::left << std::setw(24) << op << "| " << std::right << std::setw(15) << std::fixed
              << std::setprecision(2) << bitcal_ns << " | " << std::setw(20) << std_ns << " | " << std::setw(9)
              << std::setprecision(2) << ratio << "x |\n";
}

template <std::size_t Bits>
word_array<Bits> make_random_words(std::mt19937_64& rng) {
    word_array<Bits> words{};
    for (auto& word : words) {
        word = rng();
    }
    return words;
}

template <std::size_t Bits>
std::bitset<Bits> to_bitset(const word_array<Bits>& words) {
    std::bitset<Bits> out;

    for (std::size_t base = 0; base < Bits; base += 64) {
        const auto word = words[base / 64];
        for (std::size_t bit = 0; bit < 64 && (base + bit) < Bits; ++bit) {
            if ((word >> bit) & 1ULL) {
                out.set(base + bit);
            }
        }
    }

    return out;
}

// 计时闭包骨架：每次迭代对输入打 barrier、求值、对输出打 barrier。
// 两侧输入类型不同但结构同构，各场景行只需给出输入与操作本身。
template <typename Lhs, typename Rhs, typename Fn>
auto make_binary_bench(const Lhs& lhs, const Rhs& rhs, Fn fn) {
    return [&lhs, &rhs, fn] {
        bitcal::bench::do_not_optimize(lhs);
        bitcal::bench::do_not_optimize(rhs);
        const auto out = fn(lhs, rhs);
        bitcal::bench::do_not_optimize(out);
    };
}

template <typename Input, typename Fn>
auto make_unary_bench(const Input& input, Fn fn) {
    return [&input, fn] {
        bitcal::bench::do_not_optimize(input);
        const auto out = fn(input);
        bitcal::bench::do_not_optimize(out);
    };
}

template <std::size_t Bits>
void run_cases() {
    std::mt19937_64 rng(42 + Bits);
    const auto lhs_words = make_random_words<Bits>(rng);
    const auto rhs_words = make_random_words<Bits>(rng);

    const auto lhs_block = bitcal::bit_block<Bits>::from_words(lhs_words);
    const auto rhs_block = bitcal::bit_block<Bits>::from_words(rhs_words);
    const auto lhs_bitset = to_bitset<Bits>(lhs_words);
    const auto rhs_bitset = to_bitset<Bits>(rhs_words);

    // 查询基准必须覆盖两种访问模式：全扫描（全零/末尾命中/相等）与首字提前返回。
    const auto zero_words = word_array<Bits>{};
    auto first_words = word_array<Bits>{};
    first_words[0] = 1ULL;
    auto last_words = word_array<Bits>{};
    last_words[Bits / 64 - 1] = 1ULL;
    auto first_diff_words = lhs_words;
    first_diff_words[0] ^= 1ULL;
    auto last_diff_words = lhs_words;
    last_diff_words[Bits / 64 - 1] ^= 1ULL;

    const auto zero_block = bitcal::bit_block<Bits>::from_words(zero_words);
    const auto first_block = bitcal::bit_block<Bits>::from_words(first_words);
    const auto last_block = bitcal::bit_block<Bits>::from_words(last_words);
    const auto equal_block = bitcal::bit_block<Bits>::from_words(lhs_words);
    const auto first_diff_block = bitcal::bit_block<Bits>::from_words(first_diff_words);
    const auto last_diff_block = bitcal::bit_block<Bits>::from_words(last_diff_words);

    const auto zero_bitset = to_bitset<Bits>(zero_words);
    const auto first_bitset = to_bitset<Bits>(first_words);
    const auto last_bitset = to_bitset<Bits>(last_words);
    const auto equal_bitset = lhs_bitset;
    const auto first_diff_bitset = to_bitset<Bits>(first_diff_words);
    const auto last_diff_bitset = to_bitset<Bits>(last_diff_words);

    std::cout << "\n=== " << Bits << "-bit operations ===\n";
    print_header();

    auto run_row = [&](const char* op, auto bitcal_fn, auto std_fn) {
        const auto [bitcal_ns, std_ns] = bitcal::bench::measure_pair_ns(
            bitcal_fn, std_fn, bitcal::bench::default_warmup_iterations, bitcal::bench::default_samples,
            bitcal::bench::default_iterations_per_sample);
        print_row(std::string(op) + "<" + std::to_string(Bits) + ">", bitcal_ns, std_ns);
    };

    auto run_binary_row = [&](const char* op, auto bitcal_fn, auto std_fn) {
        run_row(op, make_binary_bench(lhs_block, rhs_block, bitcal_fn),
                make_binary_bench(lhs_bitset, rhs_bitset, std_fn));
    };

    const auto equals_row = [&](const char* op, const auto& block_rhs, const auto& bitset_rhs) {
        run_row(
            op,
            make_binary_bench(lhs_block, block_rhs, [](const auto& a, const auto& b) { return bitcal::equals(a, b); }),
            make_binary_bench(lhs_bitset, bitset_rhs, [](const auto& a, const auto& b) { return a == b; }));
    };

    const auto is_zero_row = [&](const char* op, const auto& block_in, const auto& bitset_in) {
        run_row(op, make_unary_bench(block_in, [](const auto& v) { return bitcal::is_zero(v); }),
                make_unary_bench(bitset_in, [](const auto& v) { return v.none(); }));
    };

    run_binary_row(
        "bit_and", [](const auto& a, const auto& b) { return bitcal::bit_and(a, b); },
        [](const auto& a, const auto& b) { return a & b; });
    run_binary_row(
        "bit_or", [](const auto& a, const auto& b) { return bitcal::bit_or(a, b); },
        [](const auto& a, const auto& b) { return a | b; });
    run_binary_row(
        "bit_xor", [](const auto& a, const auto& b) { return bitcal::bit_xor(a, b); },
        [](const auto& a, const auto& b) { return a ^ b; });
    run_binary_row(
        "bit_andnot", [](const auto& a, const auto& b) { return bitcal::bit_andnot(a, b); },
        [](const auto& a, const auto& b) { return a & ~b; });

    bitcal::bit_block<Bits> into_block{};
    std::bitset<Bits> into_bitset{};
    run_row(
        "andnot_into",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            bitcal::bench::do_not_optimize(rhs_block);
            bitcal::andnot_into(lhs_block, rhs_block, into_block);
            bitcal::bench::do_not_optimize(into_block);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            bitcal::bench::do_not_optimize(rhs_bitset);
            into_bitset = lhs_bitset;
            into_bitset &= ~rhs_bitset;
            bitcal::bench::do_not_optimize(into_bitset);
        });

    run_row("popcount", make_unary_bench(lhs_block, [](const auto& v) { return bitcal::popcount(v); }),
            make_unary_bench(lhs_bitset, [](const auto& v) { return v.count(); }));

    equals_row("equals(equal)", equal_block, equal_bitset);
    equals_row("equals(first-diff)", first_diff_block, first_diff_bitset);
    equals_row("equals(last-diff)", last_diff_block, last_diff_bitset);

    is_zero_row("is_zero(all-zero)", zero_block, zero_bitset);
    is_zero_row("is_zero(first-set)", first_block, first_bitset);
    is_zero_row("is_zero(last-set)", last_block, last_bitset);

    run_row("shift_left",
            make_unary_bench(lhs_block, [](const auto& v) { return bitcal::shift_left(v, g_shift_count); }),
            make_unary_bench(lhs_bitset, [](const auto& v) { return v << g_shift_count; }));
    run_row("shift_right",
            make_unary_bench(lhs_block, [](const auto& v) { return bitcal::shift_right(v, g_shift_count); }),
            make_unary_bench(lhs_bitset, [](const auto& v) { return v >> g_shift_count; }));
}

}  // namespace

int main() {
    std::cout << "=== BitCal vs std::bitset comparison ===\n";
    std::cout << "Backend: " << bitcal::active_backend_name << ", warmup " << bitcal::bench::default_warmup_iterations
              << ", " << bitcal::bench::default_samples << " samples x " << bitcal::bench::default_iterations_per_sample
              << " iterations\n";

    run_cases<128>();
    run_cases<192>();
    run_cases<256>();
    run_cases<320>();
    run_cases<512>();

    std::cout << "\n";
    return 0;
}
