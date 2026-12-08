#include "benchmark_harness.hpp"

#include <cstddef>
#include <cstdint>

#include <array>
#include <bitset>
#include <fstream>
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

void print_row(const std::string& op, const bitcal::bench::sample_summary& bitcal_summary,
               const bitcal::bench::sample_summary& std_summary) {
    const auto ratio = bitcal_summary.min_ns == 0.0 ? 0.0 : (std_summary.min_ns / bitcal_summary.min_ns);
    std::cout << "| " << std::left << std::setw(24) << op << "| " << std::right << std::setw(17) << std::fixed
              << std::setprecision(2) << bitcal_summary.min_ns << " | " << std::setw(22) << std_summary.min_ns << " | "
              << std::setw(9) << std::setprecision(2) << ratio << "x |\n";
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
bitcal::bit_block<Bits> to_block(const word_array<Bits>& words) {
    return bitcal::bit_block<Bits>::from_words(words);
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

template <std::size_t Bits>
void append_retained_cases(bitcal::bench::benchmark_report& report) {
    std::mt19937_64 rng(42 + Bits);
    const auto lhs_words = make_random_words<Bits>(rng);
    const auto rhs_words = make_random_words<Bits>(rng);

    const auto lhs_block = to_block<Bits>(lhs_words);
    const auto rhs_block = to_block<Bits>(rhs_words);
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

    const auto zero_block = to_block<Bits>(zero_words);
    const auto first_block = to_block<Bits>(first_words);
    const auto last_block = to_block<Bits>(last_words);
    const auto equal_block = to_block<Bits>(lhs_words);
    const auto first_diff_block = to_block<Bits>(first_diff_words);
    const auto last_diff_block = to_block<Bits>(last_diff_words);

    const auto zero_bitset = to_bitset<Bits>(zero_words);
    const auto first_bitset = to_bitset<Bits>(first_words);
    const auto last_bitset = to_bitset<Bits>(last_words);
    const auto equal_bitset = lhs_bitset;
    const auto first_diff_bitset = to_bitset<Bits>(first_diff_words);
    const auto last_diff_bitset = to_bitset<Bits>(last_diff_words);

    auto append_row = [&](const char* op, auto bitcal_fn, auto std_fn) {
        bitcal::bench::comparison_row row{};
        row.operation = op;
        row.bits = Bits;
        const auto measurements = bitcal::bench::measure_pair_ns(
            bitcal_fn, std_fn, bitcal::bench::default_warmup_iterations, bitcal::bench::default_samples,
            bitcal::bench::default_iterations_per_sample);
        row.bitcal = measurements.first;
        row.std_bitset = measurements.second;
        report.scenarios.push_back(row);
    };

    append_row(
        "bit_and",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            bitcal::bench::do_not_optimize(rhs_block);
            const auto out = bitcal::bit_and(lhs_block, rhs_block);
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            bitcal::bench::do_not_optimize(rhs_bitset);
            const auto out = lhs_bitset & rhs_bitset;
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "bit_or",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            bitcal::bench::do_not_optimize(rhs_block);
            const auto out = bitcal::bit_or(lhs_block, rhs_block);
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            bitcal::bench::do_not_optimize(rhs_bitset);
            const auto out = lhs_bitset | rhs_bitset;
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "bit_xor",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            bitcal::bench::do_not_optimize(rhs_block);
            const auto out = bitcal::bit_xor(lhs_block, rhs_block);
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            bitcal::bench::do_not_optimize(rhs_bitset);
            const auto out = lhs_bitset ^ rhs_bitset;
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "bit_andnot",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            bitcal::bench::do_not_optimize(rhs_block);
            const auto out = bitcal::bit_andnot(lhs_block, rhs_block);
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            bitcal::bench::do_not_optimize(rhs_bitset);
            const auto out = lhs_bitset & ~rhs_bitset;
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "popcount",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            const auto out = bitcal::popcount(lhs_block.view());
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            const auto out = lhs_bitset.count();
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "equals(equal)",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            bitcal::bench::do_not_optimize(equal_block);
            const auto out = bitcal::equals(lhs_block.view(), equal_block.view());
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            bitcal::bench::do_not_optimize(equal_bitset);
            const auto out = (lhs_bitset == equal_bitset);
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "equals(first-diff)",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            bitcal::bench::do_not_optimize(first_diff_block);
            const auto out = bitcal::equals(lhs_block.view(), first_diff_block.view());
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            bitcal::bench::do_not_optimize(first_diff_bitset);
            const auto out = (lhs_bitset == first_diff_bitset);
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "equals(last-diff)",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            bitcal::bench::do_not_optimize(last_diff_block);
            const auto out = bitcal::equals(lhs_block.view(), last_diff_block.view());
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            bitcal::bench::do_not_optimize(last_diff_bitset);
            const auto out = (lhs_bitset == last_diff_bitset);
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "is_zero(all-zero)",
        [&] {
            bitcal::bench::do_not_optimize(zero_block);
            const auto out = bitcal::is_zero(zero_block.view());
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(zero_bitset);
            const auto out = zero_bitset.none();
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "is_zero(first-set)",
        [&] {
            bitcal::bench::do_not_optimize(first_block);
            const auto out = bitcal::is_zero(first_block.view());
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(first_bitset);
            const auto out = first_bitset.none();
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "is_zero(last-set)",
        [&] {
            bitcal::bench::do_not_optimize(last_block);
            const auto out = bitcal::is_zero(last_block.view());
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(last_bitset);
            const auto out = last_bitset.none();
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "shift_left",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            const auto out = bitcal::shift_left(lhs_block, g_shift_count);
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            const auto out = lhs_bitset << g_shift_count;
            bitcal::bench::do_not_optimize(out);
        });

    append_row(
        "shift_right",
        [&] {
            bitcal::bench::do_not_optimize(lhs_block);
            const auto out = bitcal::shift_right(lhs_block, g_shift_count);
            bitcal::bench::do_not_optimize(out);
        },
        [&] {
            bitcal::bench::do_not_optimize(lhs_bitset);
            const auto out = lhs_bitset >> g_shift_count;
            bitcal::bench::do_not_optimize(out);
        });
}

void print_report(const bitcal::bench::benchmark_report& report) {
    std::cout << "=== BitCal vs std::bitset comparison ===\n";
    std::cout << "Profile: " << report.metadata.profile << "\n";
    std::cout << "Warmup: " << report.metadata.warmup_iterations << ", samples: " << report.metadata.samples
              << ", iterations/sample: " << report.metadata.iterations_per_sample << "\n";
    std::cout << "Backend: " << report.environment.backend << "\n";

    std::size_t current_bits = 0;
    for (const auto& scenario : report.scenarios) {
        if (scenario.bits != current_bits) {
            current_bits = scenario.bits;
            std::cout << "\n=== " << current_bits << "-bit retained operations ===\n";
            print_header();
        }

        print_row(scenario.operation + "<" + std::to_string(scenario.bits) + ">", scenario.bitcal, scenario.std_bitset);
    }

    std::cout << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::string json_out_path;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--json-out") {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for --json-out\n";
                return 2;
            }
            json_out_path = argv[++i];
            continue;
        }

        std::cerr << "Unknown argument: " << arg << "\n";
        return 2;
    }

    bitcal::bench::benchmark_report report{};
    report.metadata.profile = std::string("retained-") + bitcal::bench::active_backend_name();
    report.metadata.warmup_iterations = bitcal::bench::default_warmup_iterations;
    report.metadata.samples = bitcal::bench::default_samples;
    report.metadata.iterations_per_sample = bitcal::bench::default_iterations_per_sample;
    report.environment.backend = bitcal::bench::active_backend_name();
    report.environment.cpu = bitcal::bench::detect_cpu_model();

    append_retained_cases<128>(report);
    append_retained_cases<192>(report);
    append_retained_cases<256>(report);
    append_retained_cases<320>(report);
    append_retained_cases<512>(report);

    print_report(report);

    if (!json_out_path.empty()) {
        std::ofstream out(json_out_path);
        if (!out) {
            std::cerr << "Failed to open JSON output path: " << json_out_path << "\n";
            return 1;
        }
        bitcal::bench::write_json_report(out, report);
    }

    return 0;
}
