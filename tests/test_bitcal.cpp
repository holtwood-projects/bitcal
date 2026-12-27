#include "support/deterministic_cases.hpp"
#include "support/random_cases.hpp"
#include "support/reference_model.hpp"
#include "support/test_macros.hpp"

#include <cstddef>
#include <cstdint>

#include <array>
#include <concepts>
#include <iostream>
#include <iterator>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include <bitcal/bitcal.hpp>

static_assert(std::is_default_constructible_v<bitcal::bit_block<256>>);

// 对齐只在不会引入填充时启用，因此 sizeof 始终等于 payload。
static_assert(sizeof(bitcal::bit_block<256>) == 32);
static_assert(sizeof(bitcal::bit_block<320>) == 40);
static_assert(sizeof(bitcal::bit_block<384>) == 48);
static_assert(sizeof(bitcal::bit_block<448>) == 56);
static_assert(sizeof(bitcal::bit_block<512>) == 64);
static_assert(sizeof(bitcal::bit_block<1024>) == 128);

// 默认构造为全零；平凡可复制且为标准布局，块可直接 memcpy、落盘或放进连续容器。
static_assert(bitcal::is_zero(bitcal::bit_block<256>{}));
static_assert(bitcal::popcount(bitcal::bit_block<256>{}) == 0);
static_assert(std::is_trivially_copyable_v<bitcal::bit_block<256>>);
static_assert(std::is_standard_layout_v<bitcal::bit_block<256>>);
static_assert(std::equality_comparable<bitcal::bit_block<256>>);
static_assert(std::regular<bitcal::bit_block<256>>);
static_assert(bitcal::bit_block<256>{} == bitcal::bit_block<256>{});
static_assert(!(bitcal::bit_block<256>{} != bitcal::bit_block<256>{}));
constexpr std::array<std::uint64_t, 4> nonzero_words{1, 0, 0, 0};
static_assert(bitcal::bit_block<256>::from_words(nonzero_words) != bitcal::bit_block<256>{});

// 公开契约验证：核心类型经 umbrella 头文件可访问
static_assert(std::is_same_v<decltype(std::declval<bitcal::bit_block<256>>().data()), std::uint64_t*>);
static_assert(std::is_same_v<decltype(std::declval<const bitcal::bit_block<256>>().data()), const std::uint64_t*>);

// 公开契约验证：版本宏已定义
static_assert(BITCAL_VERSION_MAJOR == 4);
static_assert(BITCAL_VERSION_MINOR == 5);
static_assert(BITCAL_VERSION_PATCH == 0);
static_assert(BITCAL_VERSION == ((4 << 16) | (5 << 8) | 0));

constexpr bool test_block_word_roundtrip_is_constexpr() {
    constexpr std::array<std::uint64_t, 4> input_words{0x1ULL, 0x2ULL, 0x3ULL, 0x4ULL};
    auto block = bitcal::bit_block<256>::from_words(input_words);
    block.copy_words_to(block.words());

    std::array<std::uint64_t, 4> output_words{};
    block.copy_words_to(output_words);

    return output_words[0] == input_words[0] && output_words[1] == input_words[1] &&
           output_words[2] == input_words[2] && output_words[3] == input_words[3];
}

static_assert(test_block_word_roundtrip_is_constexpr());

// constexpr 查询验证：popcount、is_zero、equals 必须可在常量表达式中使用。
// 查询算法使用普通逐 word 循环，constexpr 与运行时共享同一路径。
constexpr bool test_public_queries_remain_constexpr() {
    constexpr std::array<std::uint64_t, 4> lhs_words{0x1ULL, 0x0ULL, 0xFULL, 0x8000000000000000ULL};
    constexpr std::array<std::uint64_t, 4> same_words{0x1ULL, 0x0ULL, 0xFULL, 0x8000000000000000ULL};
    constexpr std::array<std::uint64_t, 4> other_words{0x1ULL, 0x0ULL, 0xEULL, 0x8000000000000000ULL};
    constexpr std::array<std::uint64_t, 4> zero_words{};

    return bitcal::popcount(lhs_words) == 6 && bitcal::is_zero(zero_words) && !bitcal::is_zero(lhs_words) &&
           bitcal::equals(lhs_words, same_words) && !bitcal::equals(lhs_words, other_words);
}

static_assert(test_public_queries_remain_constexpr());

// 二元位运算在常量求值中走 scalar 路径；运行时才进入 SIMD 分派。
constexpr bool test_binary_operations_remain_constexpr() {
    constexpr std::array<std::uint64_t, 4> lhs_words{0xF0ULL, 0x0FULL, 1ULL, 0x8000000000000000ULL};
    constexpr std::array<std::uint64_t, 4> rhs_words{0xFFULL, 0xF0ULL, 1ULL, 0x8000000000000000ULL};

    const auto and_result = bitcal::bit_and(lhs_words, rhs_words);
    const auto or_result = bitcal::bit_or(lhs_words, rhs_words);
    const auto xor_result = bitcal::bit_xor(lhs_words, rhs_words);
    const auto andnot_result = bitcal::bit_andnot(lhs_words, rhs_words);

    std::array<std::uint64_t, 4> and_out{};
    bitcal::and_into(lhs_words, rhs_words, and_out);
    bitcal::bit_block<256> or_out{};
    bitcal::or_into(lhs_words, rhs_words, or_out.words());
    std::uint64_t xor_backing[4]{};
    bitcal::xor_into(lhs_words, rhs_words, std::span<std::uint64_t, 4>(xor_backing, 4));
    std::array<std::uint64_t, 4> andnot_out{};
    bitcal::andnot_into(lhs_words, rhs_words, andnot_out);

    return and_result == bitcal::bit_block<256>::from_words(and_out) && or_result == or_out &&
           xor_result == bitcal::bit_block<256>::from_words(xor_backing) &&
           andnot_result == bitcal::bit_block<256>::from_words(andnot_out) && and_result.word(0) == 0xF0ULL &&
           and_result.word(1) == 0 && and_result.word(2) == 1ULL && and_result.word(3) == 0x8000000000000000ULL &&
           or_result.word(0) == 0xFFULL && or_result.word(1) == 0xFFULL && or_result.word(2) == 1ULL &&
           or_result.word(3) == 0x8000000000000000ULL && xor_result.word(0) == 0x0FULL &&
           xor_result.word(1) == 0xFFULL && xor_result.word(2) == 0 && xor_result.word(3) == 0 &&
           andnot_result.word(0) == 0 && andnot_result.word(1) == 0x0FULL && andnot_result.word(2) == 0 &&
           andnot_result.word(3) == 0;
}

static_assert(test_binary_operations_remain_constexpr());

// constexpr 移位验证：shift_left / shift_right 必须可在常量表达式中使用。
// 融合单遍内核是纯 scalar 循环，查询与移位都使用普通循环，constexpr 与
// 运行时共享同一路径。期望值是硬编码的字常量（word 0 为最低有效字）；
// 覆盖词移+位移混合（65）、bit_shift == 0 的纯词移（64）、count >= Bits 的自然清零（256）。
constexpr bool test_shifts_remain_constexpr() {
    constexpr std::array<std::uint64_t, 4> words{0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL, 0xDEADBEEFCAFEBABEULL,
                                                 0x0F0F0F0F0F0F0F0FULL};
    const auto block = bitcal::bit_block<256>::from_words(words);

    const auto shl65 = bitcal::shift_left(block, 65);
    const auto shr65 = bitcal::shift_right(block, 65);
    const auto shl64 = bitcal::shift_left(block, 64);
    const auto shr64 = bitcal::shift_right(block, 64);
    const auto shl256 = bitcal::shift_left(block, 256);

    return shl65.word(0) == 0 && shl65.word(1) == 0x02468ACF13579BDEULL && shl65.word(2) == 0xFDB97530ECA86420ULL &&
           shl65.word(3) == 0xBD5B7DDF95FD757DULL && shr65.word(0) == 0x7F6E5D4C3B2A1908ULL &&
           shr65.word(1) == 0xEF56DF77E57F5D5FULL && shr65.word(2) == 0x0787878787878787ULL && shr65.word(3) == 0 &&
           shl64.word(0) == 0 && shl64.word(1) == 0x0123456789ABCDEFULL && shl64.word(2) == 0xFEDCBA9876543210ULL &&
           shl64.word(3) == 0xDEADBEEFCAFEBABEULL && shr64.word(0) == 0xFEDCBA9876543210ULL &&
           shr64.word(1) == 0xDEADBEEFCAFEBABEULL && shr64.word(2) == 0x0F0F0F0F0F0F0F0FULL && shr64.word(3) == 0 &&
           shl256.word(0) == 0 && shl256.word(1) == 0 && shl256.word(2) == 0 && shl256.word(3) == 0;
}

static_assert(test_shifts_remain_constexpr());

static bitcal::test::suite_counters g_counters;

BITCAL_TEST_CASE(test_active_backend_name_matches_compiled_features) {
#if BITCAL_HAS_AVX2
    constexpr auto expected = "avx2";
#elif BITCAL_HAS_NEON
    constexpr auto expected = "neon";
#else
    constexpr auto expected = "scalar";
#endif
    BITCAL_ASSERT_EQ(std::string_view(bitcal::active_backend_name), std::string_view(expected));
    return true;
}

BITCAL_TEST_CASE(test_block_word_span_interop) {
    const std::uint64_t input_words[] = {0x1ULL, 0x2ULL, 0x3ULL, 0x4ULL};
    auto block = bitcal::bit_block<256>::from_words(input_words);

    BITCAL_ASSERT_EQ(block.word(0), std::uint64_t{0x1ULL});
    BITCAL_ASSERT_EQ(block.word(3), std::uint64_t{0x4ULL});

    std::uint64_t output_words[4] = {};
    block.copy_words_to(output_words);

    BITCAL_ASSERT_EQ(output_words[0], std::uint64_t{0x1ULL});
    BITCAL_ASSERT_EQ(output_words[3], std::uint64_t{0x4ULL});
    return true;
}

BITCAL_TEST_CASE(test_block_copy_words_to_supports_self_copy) {
    const std::array<std::uint64_t, 4> input_words{0x10ULL, 0x20ULL, 0x30ULL, 0x40ULL};
    auto block = bitcal::bit_block<256>::from_words(input_words);
    block.copy_words_to(block.words());

    BITCAL_ASSERT_EQ(block.word(0), std::uint64_t{0x10ULL});
    BITCAL_ASSERT_EQ(block.word(1), std::uint64_t{0x20ULL});
    BITCAL_ASSERT_EQ(block.word(2), std::uint64_t{0x30ULL});
    BITCAL_ASSERT_EQ(block.word(3), std::uint64_t{0x40ULL});
    return true;
}

BITCAL_TEST_CASE(test_bit_and_matches_deterministic_matrix_128) {
    for (const auto& tc : bitcal::test::kBitAndCases128) {
        const auto lhs = bitcal::bit_block<128>::from_words(tc.lhs);
        const auto rhs = bitcal::bit_block<128>::from_words(tc.rhs);
        const auto out = bitcal::bit_and(lhs, rhs);

        for (std::size_t i = 0; i < bitcal::bit_block<128>::word_count; ++i) {
            BITCAL_ASSERT_EQ(out.word(i), tc.expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_bit_or_matches_deterministic_matrix_128) {
    for (const auto& tc : bitcal::test::kBitOrCases128) {
        const auto lhs = bitcal::bit_block<128>::from_words(tc.lhs);
        const auto rhs = bitcal::bit_block<128>::from_words(tc.rhs);
        const auto out = bitcal::bit_or(lhs, rhs);

        for (std::size_t i = 0; i < bitcal::bit_block<128>::word_count; ++i) {
            BITCAL_ASSERT_EQ(out.word(i), tc.expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_bit_xor_matches_deterministic_matrix_128) {
    for (const auto& tc : bitcal::test::kBitXorCases128) {
        const auto lhs = bitcal::bit_block<128>::from_words(tc.lhs);
        const auto rhs = bitcal::bit_block<128>::from_words(tc.rhs);
        const auto out = bitcal::bit_xor(lhs, rhs);

        for (std::size_t i = 0; i < bitcal::bit_block<128>::word_count; ++i) {
            BITCAL_ASSERT_EQ(out.word(i), tc.expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_bit_andnot_matches_deterministic_matrix_128) {
    for (const auto& tc : bitcal::test::kBitAndnotCases128) {
        const auto lhs = bitcal::bit_block<128>::from_words(tc.lhs);
        const auto rhs = bitcal::bit_block<128>::from_words(tc.rhs);
        const auto out = bitcal::bit_andnot(lhs, rhs);

        for (std::size_t i = 0; i < bitcal::bit_block<128>::word_count; ++i) {
            BITCAL_ASSERT_EQ(out.word(i), tc.expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_popcount_matches_deterministic_matrix_256) {
    for (const auto& tc : bitcal::test::kPopcountCases256) {
        const auto block = bitcal::bit_block<256>::from_words(tc.words);
        BITCAL_ASSERT_EQ(bitcal::popcount(block), tc.expected);
    }

    return true;
}

BITCAL_TEST_CASE(test_bit_and_matches_deterministic_matrix_512) {
    for (const auto& tc : bitcal::test::kBitAndCases512) {
        const auto lhs = bitcal::bit_block<512>::from_words(tc.lhs);
        const auto rhs = bitcal::bit_block<512>::from_words(tc.rhs);
        const auto out = bitcal::bit_and(lhs, rhs);

        for (std::size_t i = 0; i < bitcal::bit_block<512>::word_count; ++i) {
            BITCAL_ASSERT_EQ(out.word(i), tc.expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_is_zero_detects_sparse_and_dense_patterns_192) {
    const std::array<std::uint64_t, 3> zero_words{0ULL, 0ULL, 0ULL};
    const std::array<std::uint64_t, 3> sparse_words{0ULL, 1ULL << 17, 0ULL};
    const auto zero = bitcal::bit_block<192>::from_words(zero_words);
    const auto sparse = bitcal::bit_block<192>::from_words(sparse_words);

    BITCAL_ASSERT_TRUE(bitcal::is_zero(zero));
    BITCAL_ASSERT_TRUE(!bitcal::is_zero(sparse));
    return true;
}

BITCAL_TEST_CASE(test_equals_reports_equal_and_not_equal_192) {
    const std::array<std::uint64_t, 3> lhs_words{1ULL, 2ULL, 3ULL};
    const std::array<std::uint64_t, 3> same_words{1ULL, 2ULL, 3ULL};
    const std::array<std::uint64_t, 3> other_words{1ULL, 2ULL, 4ULL};

    BITCAL_ASSERT_TRUE(bitcal::equals(lhs_words, same_words));
    BITCAL_ASSERT_TRUE(!bitcal::equals(lhs_words, other_words));
    return true;
}

BITCAL_TEST_CASE(test_block_uses_expected_alignment_per_width) {
    BITCAL_ASSERT_EQ(alignof(bitcal::bit_block<128>), alignof(std::uint64_t));
    BITCAL_ASSERT_EQ(alignof(bitcal::bit_block<320>), alignof(std::uint64_t));
    BITCAL_ASSERT_EQ(alignof(bitcal::bit_block<384>), alignof(std::uint64_t));
    BITCAL_ASSERT_EQ(alignof(bitcal::bit_block<448>), alignof(std::uint64_t));
    BITCAL_ASSERT_EQ(alignof(bitcal::bit_block<256>), std::size_t{32});
    BITCAL_ASSERT_EQ(alignof(bitcal::bit_block<512>), std::size_t{32});
    BITCAL_ASSERT_EQ(alignof(bitcal::bit_block<1024>), std::size_t{32});
    return true;
}

BITCAL_TEST_CASE(test_shift_left_moves_bits_across_words_128) {
    const std::array<std::uint64_t, 2> input_words{1ULL, 0ULL};
    const auto block = bitcal::bit_block<128>::from_words(input_words);

    const auto out = bitcal::shift_left(block, 65);

    BITCAL_ASSERT_EQ(out.word(0), std::uint64_t{0});
    BITCAL_ASSERT_EQ(out.word(1), std::uint64_t{2});
    return true;
}

BITCAL_TEST_CASE(test_shift_left_clears_when_count_reaches_width_128) {
    const std::array<std::uint64_t, 2> input_words{0xFFFFFFFFFFFFFFFFULL, 0x1ULL};
    const auto block = bitcal::bit_block<128>::from_words(input_words);

    const auto out = bitcal::shift_left(block, 128);

    BITCAL_ASSERT_EQ(out.word(0), std::uint64_t{0});
    BITCAL_ASSERT_EQ(out.word(1), std::uint64_t{0});
    return true;
}

BITCAL_TEST_CASE(test_shift_right_moves_bits_across_words_128) {
    const std::array<std::uint64_t, 2> input_words{0ULL, 2ULL};
    const auto block = bitcal::bit_block<128>::from_words(input_words);

    const auto out = bitcal::shift_right(block, 65);

    BITCAL_ASSERT_EQ(out.word(0), std::uint64_t{1});
    BITCAL_ASSERT_EQ(out.word(1), std::uint64_t{0});
    return true;
}

BITCAL_TEST_CASE(test_shift_preserves_single_bit_at_width_minus_one_128) {
    const std::array<std::uint64_t, 2> input_words{1ULL, 0ULL};
    const auto block = bitcal::bit_block<128>::from_words(input_words);

    const auto out_l = bitcal::shift_left(block, 127);
    BITCAL_ASSERT_EQ(out_l.word(0), std::uint64_t{0});
    BITCAL_ASSERT_EQ(out_l.word(1), std::uint64_t{0x8000000000000000ULL});

    const std::array<std::uint64_t, 2> top_words{0ULL, 0x8000000000000000ULL};
    const auto top_block = bitcal::bit_block<128>::from_words(top_words);
    const auto out_r = bitcal::shift_right(top_block, 127);
    BITCAL_ASSERT_EQ(out_r.word(0), std::uint64_t{1});
    BITCAL_ASSERT_EQ(out_r.word(1), std::uint64_t{0});
    return true;
}

BITCAL_TEST_CASE(test_shift_clears_when_count_exceeds_width_128) {
    const std::array<std::uint64_t, 2> input_words{0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL};
    const auto block = bitcal::bit_block<128>::from_words(input_words);

    const auto out_l = bitcal::shift_left(block, 129);
    const auto out_r = bitcal::shift_right(block, 129);

    for (std::size_t i = 0; i < bitcal::bit_block<128>::word_count; ++i) {
        BITCAL_ASSERT_EQ(out_l.word(i), std::uint64_t{0});
        BITCAL_ASSERT_EQ(out_r.word(i), std::uint64_t{0});
    }
    return true;
}

BITCAL_TEST_CASE(test_shift_handles_size_max_count_256) {
    // SIZE_MAX 不得导致索引或移位溢出；融合公式对越界项取 0，结果自然清零
    const std::array<std::uint64_t, 4> input_words{0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL,
                                                   0xFFFFFFFFFFFFFFFFULL};
    const auto block = bitcal::bit_block<256>::from_words(input_words);

    const auto out_l = bitcal::shift_left(block, SIZE_MAX);
    const auto out_r = bitcal::shift_right(block, SIZE_MAX);

    for (std::size_t i = 0; i < bitcal::bit_block<256>::word_count; ++i) {
        BITCAL_ASSERT_EQ(out_l.word(i), std::uint64_t{0});
        BITCAL_ASSERT_EQ(out_r.word(i), std::uint64_t{0});
    }
    return true;
}

BITCAL_TEST_CASE(test_shift_zero_is_noop_256) {
    const std::array<std::uint64_t, 4> input_words{0xDEADBEEFULL, 0xCAFEBABEULL, 0x0123456789ABCDEFULL,
                                                   0xFEDCBA9876543210ULL};
    const auto block = bitcal::bit_block<256>::from_words(input_words);

    const auto out_l = bitcal::shift_left(block, 0);
    const auto out_r = bitcal::shift_right(block, 0);

    for (std::size_t i = 0; i < bitcal::bit_block<256>::word_count; ++i) {
        BITCAL_ASSERT_EQ(out_l.word(i), input_words[i]);
        BITCAL_ASSERT_EQ(out_r.word(i), input_words[i]);
    }
    return true;
}

BITCAL_TEST_CASE(test_shift_bit_shift_extremes_128) {
    // 词内 bit_shift 的两种极端：count==1（最小）与 count==63（最大，carry 走 >>1 / <<1）。
    // 非对称字 {全 1, 0xA...A} 让 carry 项与主源词的贡献可区分。
    const std::array<std::uint64_t, 2> input_words{0xFFFFFFFFFFFFFFFFULL, 0xAAAAAAAAAAAAAAAAULL};
    const auto block = bitcal::bit_block<128>::from_words(input_words);

    const auto l1 = bitcal::shift_left(block, 1);
    BITCAL_ASSERT_EQ(l1.word(0), 0xFFFFFFFFFFFFFFFEULL);
    BITCAL_ASSERT_EQ(l1.word(1), 0x5555555555555555ULL);

    const auto r1 = bitcal::shift_right(block, 1);
    BITCAL_ASSERT_EQ(r1.word(0), 0x7FFFFFFFFFFFFFFFULL);
    BITCAL_ASSERT_EQ(r1.word(1), 0x5555555555555555ULL);

    const auto l63 = bitcal::shift_left(block, 63);
    BITCAL_ASSERT_EQ(l63.word(0), 0x8000000000000000ULL);
    BITCAL_ASSERT_EQ(l63.word(1), 0x7FFFFFFFFFFFFFFFULL);

    const auto r63 = bitcal::shift_right(block, 63);
    BITCAL_ASSERT_EQ(r63.word(0), 0x5555555555555555ULL);
    BITCAL_ASSERT_EQ(r63.word(1), std::uint64_t{1});
    return true;
}

BITCAL_TEST_CASE(test_shift_word_boundary_no_bit_shift_128) {
    // count == 64：纯词移、bit_shift == 0，锁定位移进位项的短路路径（避免 >>64 / <<64 UB）。
    const std::array<std::uint64_t, 2> input_words{0xFFFFFFFFFFFFFFFFULL, 0xAAAAAAAAAAAAAAAAULL};
    const auto block = bitcal::bit_block<128>::from_words(input_words);

    const auto out_l = bitcal::shift_left(block, 64);
    BITCAL_ASSERT_EQ(out_l.word(0), std::uint64_t{0});
    BITCAL_ASSERT_EQ(out_l.word(1), 0xFFFFFFFFFFFFFFFFULL);

    const auto out_r = bitcal::shift_right(block, 64);
    BITCAL_ASSERT_EQ(out_r.word(0), 0xAAAAAAAAAAAAAAAAULL);
    BITCAL_ASSERT_EQ(out_r.word(1), std::uint64_t{0});
    return true;
}

BITCAL_TEST_CASE(test_random_bit_and_matches_reference_model_256) {
    for (const auto& tc : bitcal::test::make_random_binary_cases<256>(0xB17CA1ULL, 64)) {
        const auto actual = bitcal::bit_and(tc.lhs, tc.rhs);
        const auto expected = bitcal::test::reference_bit_and<256>(tc.lhs_words, tc.rhs_words);

        for (std::size_t i = 0; i < bitcal::bit_block<256>::word_count; ++i) {
            BITCAL_ASSERT_EQ(actual.word(i), expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_random_queries_match_reference_model_512) {
    for (const auto& tc : bitcal::test::make_random_unary_cases<512>(0xC0FFEEULL, 64)) {
        BITCAL_ASSERT_EQ(bitcal::popcount(tc.block), bitcal::test::reference_popcount(tc.words));
        BITCAL_ASSERT_EQ(bitcal::is_zero(tc.block), bitcal::test::reference_is_zero(tc.words));
    }

    return true;
}

template <std::size_t Bits>
bool check_query_patterns() {
    using words = std::array<std::uint64_t, Bits / 64>;

    const words zero_words{};
    words first_words{};
    first_words.front() = 1ULL;
    words last_words{};
    last_words.back() = 1ULL << 63;

    const auto zero = bitcal::bit_block<Bits>::from_words(zero_words);
    const auto first = bitcal::bit_block<Bits>::from_words(first_words);
    const auto last = bitcal::bit_block<Bits>::from_words(last_words);
    const auto first_copy = bitcal::bit_block<Bits>::from_words(first_words);

    BITCAL_ASSERT_TRUE(bitcal::is_zero(zero));
    BITCAL_ASSERT_TRUE(!bitcal::is_zero(first));
    BITCAL_ASSERT_TRUE(!bitcal::is_zero(last));
    BITCAL_ASSERT_EQ(bitcal::popcount(zero), std::uint64_t{0});
    BITCAL_ASSERT_EQ(bitcal::popcount(first), std::uint64_t{1});
    BITCAL_ASSERT_EQ(bitcal::popcount(last), std::uint64_t{1});

    BITCAL_ASSERT_TRUE(bitcal::equals(first, first_copy));
    BITCAL_ASSERT_TRUE(!bitcal::equals(first, last));

    auto first_diff_words = first_words;
    first_diff_words.front() ^= 1ULL;
    auto last_diff_words = first_words;
    last_diff_words.back() ^= 1ULL;
    const auto first_diff = bitcal::bit_block<Bits>::from_words(first_diff_words);
    const auto last_diff = bitcal::bit_block<Bits>::from_words(last_diff_words);

    BITCAL_ASSERT_TRUE(!bitcal::equals(first, first_diff));
    BITCAL_ASSERT_TRUE(!bitcal::equals(first, last_diff));
    return true;
}

BITCAL_TEST_CASE(test_queries_cover_tail_widths) {
    const bool tail_320 = check_query_patterns<320>();
    const bool tail_384 = check_query_patterns<384>();
    return tail_320 && tail_384;
}

BITCAL_TEST_CASE(test_queries_cover_vector_widths) {
    const bool full_256 = check_query_patterns<256>();
    const bool full_512 = check_query_patterns<512>();
    return full_256 && full_512;
}

BITCAL_TEST_CASE(test_equals_full_scan_256_and_512) {
    // 256 位（4 word）：word(0..2) 相同、word(3) 不同，覆盖完整扫描的部分相等边界。
    {
        const std::array<std::uint64_t, 4> a{0xAAULL, 0xBBULL, 0xCCULL, 0xDDULL};
        const std::array<std::uint64_t, 4> b{0xAAULL, 0xBBULL, 0xCCULL, 0xEEULL};
        const auto ba = bitcal::bit_block<256>::from_words(a);
        const auto ba_copy = bitcal::bit_block<256>::from_words(a);
        const auto bb = bitcal::bit_block<256>::from_words(b);

        BITCAL_ASSERT_TRUE(bitcal::equals(ba, ba_copy));
        BITCAL_ASSERT_TRUE(!bitcal::equals(ba, bb));
    }

    // 512 位（8 word）：前 4 word 全相同、后半仅 word(7) 不同，覆盖跨半块比较。
    {
        const std::array<std::uint64_t, 8> c{1ULL, 2ULL, 3ULL, 4ULL, 5ULL, 6ULL, 7ULL, 8ULL};
        const std::array<std::uint64_t, 8> d{1ULL, 2ULL, 3ULL, 4ULL, 5ULL, 6ULL, 7ULL, 9ULL};
        const auto bc = bitcal::bit_block<512>::from_words(c);
        const auto bc_copy = bitcal::bit_block<512>::from_words(c);
        const auto bd = bitcal::bit_block<512>::from_words(d);

        BITCAL_ASSERT_TRUE(bitcal::equals(bc, bc_copy));
        BITCAL_ASSERT_TRUE(!bitcal::equals(bc, bd));
    }

    return true;
}

BITCAL_TEST_CASE(test_random_equals_matches_reference_model_256) {
    for (const auto& tc : bitcal::test::make_random_binary_cases<256>(0xE0A1ULL, 64)) {
        // 自比恒真：覆盖全等路径
        BITCAL_ASSERT_TRUE(bitcal::equals(tc.lhs, tc.lhs));
        // 随机 lhs/rhs 几乎必不等：覆盖不等路径，与参考模型一致
        BITCAL_ASSERT_EQ(bitcal::equals(tc.lhs, tc.rhs),
                         bitcal::test::reference_equals<256>(tc.lhs_words, tc.rhs_words));
    }

    return true;
}

BITCAL_TEST_CASE(test_random_bit_or_matches_reference_model_256) {
    for (const auto& tc : bitcal::test::make_random_binary_cases<256>(0x0B17ULL, 64)) {
        const auto actual = bitcal::bit_or(tc.lhs, tc.rhs);
        const auto expected = bitcal::test::reference_bit_or<256>(tc.lhs_words, tc.rhs_words);

        for (std::size_t i = 0; i < bitcal::bit_block<256>::word_count; ++i) {
            BITCAL_ASSERT_EQ(actual.word(i), expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_random_bit_xor_matches_reference_model_256) {
    for (const auto& tc : bitcal::test::make_random_binary_cases<256>(0x5EEDULL, 64)) {
        const auto actual = bitcal::bit_xor(tc.lhs, tc.rhs);
        const auto expected = bitcal::test::reference_bit_xor<256>(tc.lhs_words, tc.rhs_words);

        for (std::size_t i = 0; i < bitcal::bit_block<256>::word_count; ++i) {
            BITCAL_ASSERT_EQ(actual.word(i), expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_random_bit_andnot_matches_reference_model_256) {
    for (const auto& tc : bitcal::test::make_random_binary_cases<256>(0xA11EULL, 64)) {
        const auto actual = bitcal::bit_andnot(tc.lhs, tc.rhs);
        const auto expected = bitcal::test::reference_bit_andnot<256>(tc.lhs_words, tc.rhs_words);

        for (std::size_t i = 0; i < bitcal::bit_block<256>::word_count; ++i) {
            BITCAL_ASSERT_EQ(actual.word(i), expected[i]);
        }
    }

    return true;
}

template <std::size_t Bits>
bool check_random_binary_ops() {
    for (const auto& tc : bitcal::test::make_random_binary_cases<Bits>(0xB17CA1ULL + Bits, 64)) {
        const auto and_actual = bitcal::bit_and(tc.lhs, tc.rhs);
        const auto or_actual = bitcal::bit_or(tc.lhs, tc.rhs);
        const auto xor_actual = bitcal::bit_xor(tc.lhs, tc.rhs);
        const auto andnot_actual = bitcal::bit_andnot(tc.lhs, tc.rhs);
        const auto and_expected = bitcal::test::reference_bit_and<Bits>(tc.lhs_words, tc.rhs_words);
        const auto or_expected = bitcal::test::reference_bit_or<Bits>(tc.lhs_words, tc.rhs_words);
        const auto xor_expected = bitcal::test::reference_bit_xor<Bits>(tc.lhs_words, tc.rhs_words);
        const auto andnot_expected = bitcal::test::reference_bit_andnot<Bits>(tc.lhs_words, tc.rhs_words);

        for (std::size_t i = 0; i < bitcal::bit_block<Bits>::word_count; ++i) {
            BITCAL_ASSERT_EQ(and_actual.word(i), and_expected[i]);
            BITCAL_ASSERT_EQ(or_actual.word(i), or_expected[i]);
            BITCAL_ASSERT_EQ(xor_actual.word(i), xor_expected[i]);
            BITCAL_ASSERT_EQ(andnot_actual.word(i), andnot_expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_random_binary_ops_match_reference_model_tail_widths) {
    const bool tail_320 = check_random_binary_ops<320>();
    const bool tail_384 = check_random_binary_ops<384>();
    return tail_320 && tail_384;
}

template <std::size_t Bits>
bool check_into_supports_alias() {
    using words = std::array<std::uint64_t, Bits / 64>;

    words lhs_words{};
    words rhs_words{};
    for (std::size_t i = 0; i < lhs_words.size(); ++i) {
        lhs_words[i] = 0x0123456789ABCDEFULL * (i + 1);
        rhs_words[i] = 0xFEDCBA9876543210ULL ^ (i * 0x9E3779B97F4A7C15ULL);
    }

    const auto lhs = bitcal::bit_block<Bits>::from_words(lhs_words);
    const auto rhs = bitcal::bit_block<Bits>::from_words(rhs_words);
    const auto expected_and = bitcal::bit_and(lhs, rhs);
    const auto expected_andnot = bitcal::bit_andnot(lhs, rhs);

    auto and_lhs_out = lhs;
    bitcal::and_into(and_lhs_out, rhs, and_lhs_out);
    BITCAL_ASSERT_TRUE(bitcal::equals(and_lhs_out, expected_and));

    auto and_rhs_out = rhs;
    bitcal::and_into(lhs, and_rhs_out, and_rhs_out);
    BITCAL_ASSERT_TRUE(bitcal::equals(and_rhs_out, expected_and));

    auto andnot_lhs_out = lhs;
    bitcal::andnot_into(andnot_lhs_out, rhs, andnot_lhs_out);
    BITCAL_ASSERT_TRUE(bitcal::equals(andnot_lhs_out, expected_andnot));

    auto andnot_rhs_out = rhs;
    bitcal::andnot_into(lhs, andnot_rhs_out, andnot_rhs_out);
    BITCAL_ASSERT_TRUE(bitcal::equals(andnot_rhs_out, expected_andnot));
    return true;
}

BITCAL_TEST_CASE(test_into_supports_alias_for_tail_widths) {
    const bool tail_320 = check_into_supports_alias<320>();
    const bool tail_384 = check_into_supports_alias<384>();
    return tail_320 && tail_384;
}

BITCAL_TEST_CASE(test_bit_block_64_basic_ops) {
    const std::array<std::uint64_t, 1> a_words{0xDEADBEEFCAFEBABEULL};
    const std::array<std::uint64_t, 1> b_words{0xFF00FF00FF00FF00ULL};

    const auto a = bitcal::bit_block<64>::from_words(a_words);
    const auto b = bitcal::bit_block<64>::from_words(b_words);

    const auto and_result = bitcal::bit_and(a, b);
    BITCAL_ASSERT_EQ(and_result.word(0), 0xDEADBEEFCAFEBABEULL & 0xFF00FF00FF00FF00ULL);

    const auto or_result = bitcal::bit_or(a, b);
    BITCAL_ASSERT_EQ(or_result.word(0), 0xDEADBEEFCAFEBABEULL | 0xFF00FF00FF00FF00ULL);

    BITCAL_ASSERT_EQ(bitcal::popcount(a), std::uint64_t{46});
    BITCAL_ASSERT_TRUE(!bitcal::is_zero(a));

    const auto shifted = bitcal::shift_left(a, 4);
    BITCAL_ASSERT_EQ(shifted.word(0), 0xDEADBEEFCAFEBABEULL << 4);

    return true;
}

BITCAL_TEST_CASE(test_into_alias_results_match_returning_form) {
    // 原地别名：out == lhs。验证别名后的结果与非别名返回形态一致，
    // 使别名正确性有回归覆盖。
    bitcal::bit_block<256> lhs;
    bitcal::bit_block<256> rhs;
    lhs.data()[0] = 0xFF00FF00FF00FF00ULL;
    rhs.data()[0] = 0x0F0F0F0F0F0F0F0FULL;

    const auto and_result = bitcal::bit_and(lhs, rhs);
    const auto or_result = bitcal::bit_or(lhs, rhs);
    const auto xor_result = bitcal::bit_xor(lhs, rhs);
    const auto andnot_result = bitcal::bit_andnot(lhs, rhs);

    bitcal::bit_block<256> and_alias = lhs;
    bitcal::and_into(and_alias, rhs, and_alias);
    BITCAL_ASSERT_EQ(and_alias.word(0), and_result.word(0));

    bitcal::bit_block<256> or_alias = lhs;
    bitcal::or_into(or_alias, rhs, or_alias);
    BITCAL_ASSERT_EQ(or_alias.word(0), or_result.word(0));

    bitcal::bit_block<256> xor_alias = lhs;
    bitcal::xor_into(xor_alias, rhs, xor_alias);
    BITCAL_ASSERT_EQ(xor_alias.word(0), xor_result.word(0));

    bitcal::bit_block<256> andnot_alias = lhs;
    bitcal::andnot_into(andnot_alias, rhs, andnot_alias);
    BITCAL_ASSERT_EQ(andnot_alias.word(0), andnot_result.word(0));

    return true;
}

// 编译期 API 契约：返回类型与文档一致（span 形态宽度从 extent 推导，无需显式模板参数）
static_assert(bitcal::static_word_range<std::array<std::uint64_t, 4>>);
static_assert(bitcal::static_word_range<bitcal::bit_block<256>>);
static_assert(bitcal::static_word_range<std::uint64_t[4]>);
static_assert(bitcal::static_word_range<std::span<std::uint64_t, 4>>);
static_assert(bitcal::static_word_range<std::span<const std::uint64_t, 4>>);
static_assert(!bitcal::static_word_range<std::span<std::uint64_t>>);
static_assert(!bitcal::static_word_range<std::span<const std::uint64_t>>);
static_assert(!bitcal::static_word_range<std::array<std::uint64_t, 0>>);
static_assert(!bitcal::static_word_range<std::span<std::uint64_t, 0>>);
static_assert(!bitcal::static_word_range<std::span<const std::uint64_t, 0>>);
static_assert(bitcal::mutable_static_word_range<std::array<std::uint64_t, 4>>);
static_assert(bitcal::mutable_static_word_range<bitcal::bit_block<256>>);
static_assert(bitcal::mutable_static_word_range<std::span<std::uint64_t, 4>>);
static_assert(!bitcal::mutable_static_word_range<std::span<const std::uint64_t, 4>>);
// const 限定保持浅语义：const 对象仍满足只读协议，但不满足可写协议。
static_assert(bitcal::static_word_range<const bitcal::bit_block<256>>);
static_assert(bitcal::static_word_range<const std::array<std::uint64_t, 4>>);
static_assert(!bitcal::mutable_static_word_range<const bitcal::bit_block<256>>);
static_assert(!bitcal::mutable_static_word_range<const std::array<std::uint64_t, 4>>);
// bit_block 满足 std::size 协议（字为单位），与数组 / C 数组 / 静态 span 统一。
static_assert(std::size(bitcal::bit_block<256>{}) == 4);
static_assert(std::size(std::array<std::uint64_t, 4>{}) == std::size(bitcal::bit_block<256>{}));
// 类型级宽度入口：消费方只按 static_word_range 约束模板类型时，也能在编译期推导 N。
static_assert(bitcal::static_word_count_v<bitcal::bit_block<256>> == 4);
static_assert(bitcal::static_word_count_v<std::array<std::uint64_t, 4>> == 4);
static_assert(bitcal::static_word_count_v<std::uint64_t[4]> == 4);
static_assert(bitcal::static_word_count_v<std::span<std::uint64_t, 4>> == 4);
static_assert(bitcal::static_word_count_v<std::span<const std::uint64_t, 4>> == 4);
static_assert(bitcal::static_word_count_v<const bitcal::bit_block<256>> == 4);
// requires 只有在模板实体的声明中实例化时，非法表达式才按约束失败归约为 false；
// 直接对具体类型写 requires 会把负向契约测试本身变成硬错误。
using test_span128 = std::span<const std::uint64_t, 2>;
using test_span256 = std::span<const std::uint64_t, 4>;
using test_mut_span128 = std::span<std::uint64_t, 2>;
using test_mut_span256 = std::span<std::uint64_t, 4>;

template <typename Lhs, typename Rhs>
concept can_bit_and_with = requires(const Lhs& lhs, const Rhs& rhs) { bitcal::bit_and(lhs, rhs); };
template <typename Lhs, typename Rhs>
concept can_bit_or_with = requires(const Lhs& lhs, const Rhs& rhs) { bitcal::bit_or(lhs, rhs); };
template <typename Lhs, typename Rhs>
concept can_bit_xor_with = requires(const Lhs& lhs, const Rhs& rhs) { bitcal::bit_xor(lhs, rhs); };
template <typename Lhs, typename Rhs>
concept can_bit_andnot_with = requires(const Lhs& lhs, const Rhs& rhs) { bitcal::bit_andnot(lhs, rhs); };
template <typename Lhs, typename Rhs>
concept can_equals_with = requires(const Lhs& lhs, const Rhs& rhs) { bitcal::equals(lhs, rhs); };
template <typename Lhs, typename Rhs, typename Out>
concept can_and_into_with =
    requires(const Lhs& lhs, const Rhs& rhs, Out&& out) { bitcal::and_into(lhs, rhs, std::forward<Out>(out)); };
template <typename Lhs, typename Rhs, typename Out>
concept can_or_into_with =
    requires(const Lhs& lhs, const Rhs& rhs, Out&& out) { bitcal::or_into(lhs, rhs, std::forward<Out>(out)); };
template <typename Lhs, typename Rhs, typename Out>
concept can_xor_into_with =
    requires(const Lhs& lhs, const Rhs& rhs, Out&& out) { bitcal::xor_into(lhs, rhs, std::forward<Out>(out)); };
template <typename Lhs, typename Rhs, typename Out>
concept can_andnot_into_with =
    requires(const Lhs& lhs, const Rhs& rhs, Out&& out) { bitcal::andnot_into(lhs, rhs, std::forward<Out>(out)); };

static_assert(can_bit_and_with<test_span256, test_span256>);
static_assert(can_bit_or_with<test_span256, test_span256>);
static_assert(can_bit_xor_with<test_span256, test_span256>);
static_assert(can_bit_andnot_with<test_span256, test_span256>);
static_assert(can_equals_with<test_span256, test_span256>);
static_assert(!can_bit_and_with<test_span128, test_span256>);
static_assert(!can_bit_or_with<test_span128, test_span256>);
static_assert(!can_bit_xor_with<test_span128, test_span256>);
static_assert(!can_bit_andnot_with<test_span128, test_span256>);
static_assert(!can_equals_with<test_span128, test_span256>);

static_assert(can_and_into_with<test_span256, test_span256, test_mut_span256>);
static_assert(can_or_into_with<test_span256, test_span256, test_mut_span256>);
static_assert(can_xor_into_with<test_span256, test_span256, test_mut_span256>);
static_assert(can_andnot_into_with<test_span256, test_span256, test_mut_span256>);
static_assert(can_and_into_with<test_span256, test_span256, test_mut_span256&>);
static_assert(can_and_into_with<test_span256, test_span256, const test_mut_span256&>);
static_assert(can_and_into_with<test_span256, test_span256, const test_mut_span256>);
static_assert(can_and_into_with<test_span256, test_span256, bitcal::bit_block<256>&>);
static_assert(can_and_into_with<test_span256, test_span256, std::array<std::uint64_t, 4>&>);
static_assert(can_and_into_with<test_span256, test_span256, std::uint64_t (&)[4]>);
static_assert(!can_and_into_with<test_span256, test_span256, const bitcal::bit_block<256>&>);
static_assert(!can_and_into_with<test_span256, test_span256, const std::array<std::uint64_t, 4>&>);
static_assert(!can_and_into_with<test_span256, test_span256, const std::uint64_t (&)[4]>);
static_assert(!can_and_into_with<test_span256, test_span256, bitcal::bit_block<256>>);
static_assert(!can_and_into_with<test_span256, test_span256, std::array<std::uint64_t, 4>>);
static_assert(!can_and_into_with<test_span256, test_span256, std::span<const std::uint64_t, 4>>);
static_assert(!can_and_into_with<test_span128, test_span256, test_mut_span256>);
static_assert(!can_and_into_with<test_span256, test_span256, test_mut_span128>);
static_assert(!can_or_into_with<test_span128, test_span256, test_mut_span256>);
static_assert(!can_or_into_with<test_span256, test_span256, test_mut_span128>);
static_assert(!can_xor_into_with<test_span128, test_span256, test_mut_span256>);
static_assert(!can_xor_into_with<test_span256, test_span256, test_mut_span128>);
static_assert(!can_andnot_into_with<test_span128, test_span256, test_mut_span256>);
static_assert(!can_andnot_into_with<test_span256, test_span256, test_mut_span128>);

static_assert(std::is_same_v<decltype(bitcal::bit_and(std::declval<std::span<const std::uint64_t, 4>>(),
                                                      std::declval<std::span<const std::uint64_t, 4>>())),
                             bitcal::bit_block<256>>);
static_assert(std::is_same_v<decltype(bitcal::bit_or(std::declval<std::span<const std::uint64_t, 4>>(),
                                                     std::declval<std::span<const std::uint64_t, 4>>())),
                             bitcal::bit_block<256>>);
static_assert(std::is_same_v<decltype(bitcal::bit_xor(std::declval<std::span<const std::uint64_t, 4>>(),
                                                      std::declval<std::span<const std::uint64_t, 4>>())),
                             bitcal::bit_block<256>>);
static_assert(std::is_same_v<decltype(bitcal::bit_andnot(std::declval<std::span<const std::uint64_t, 4>>(),
                                                         std::declval<std::span<const std::uint64_t, 4>>())),
                             bitcal::bit_block<256>>);
static_assert(std::is_same_v<decltype(bitcal::shift_left(std::declval<std::span<const std::uint64_t, 4>>(), 0)),
                             bitcal::bit_block<256>>);
static_assert(std::is_same_v<decltype(bitcal::shift_right(std::declval<std::span<const std::uint64_t, 4>>(), 0)),
                             bitcal::bit_block<256>>);
static_assert(std::is_same_v<decltype(bitcal::is_zero(std::declval<std::span<const std::uint64_t, 4>>())), bool>);
static_assert(
    std::is_same_v<decltype(bitcal::popcount(std::declval<std::span<const std::uint64_t, 4>>())), std::uint64_t>);
static_assert(std::is_same_v<decltype(bitcal::equals(std::declval<std::span<const std::uint64_t, 4>>(),
                                                     std::declval<std::span<const std::uint64_t, 4>>())),
                             bool>);

// bit_block 经同一静态宽度协议参与：Bits 从函数模板实参推导
static_assert(std::is_same_v<decltype(bitcal::bit_and(std::declval<bitcal::bit_block<256>>(),
                                                      std::declval<bitcal::bit_block<256>>())),
                             bitcal::bit_block<256>>);
static_assert(std::is_same_v<decltype(bitcal::bit_or(std::declval<bitcal::bit_block<128>>(),
                                                     std::declval<bitcal::bit_block<128>>())),
                             bitcal::bit_block<128>>);
static_assert(std::is_same_v<decltype(bitcal::bit_xor(std::declval<bitcal::bit_block<512>>(),
                                                      std::declval<bitcal::bit_block<512>>())),
                             bitcal::bit_block<512>>);
static_assert(std::is_same_v<decltype(bitcal::bit_andnot(std::declval<bitcal::bit_block<192>>(),
                                                         std::declval<bitcal::bit_block<192>>())),
                             bitcal::bit_block<192>>);
static_assert(
    std::is_same_v<decltype(bitcal::shift_left(std::declval<bitcal::bit_block<256>>(), 0)), bitcal::bit_block<256>>);
static_assert(
    std::is_same_v<decltype(bitcal::shift_right(std::declval<bitcal::bit_block<256>>(), 0)), bitcal::bit_block<256>>);

BITCAL_TEST_CASE(test_static_word_range_accepts_c_arrays_and_spans) {
    const std::uint64_t lhs_words[4]{0xFF00ULL, 0x0F0FULL, 0xAAAAULL, 0x5555ULL};
    const std::array<std::uint64_t, 4> rhs_words{0x0F0FULL, 0x00FFULL, 0x5555ULL, 0xAAAAULL};
    const std::span<const std::uint64_t, 4> lhs_span(lhs_words);
    const std::span<const std::uint64_t, 4> rhs_span(rhs_words);

    const auto array_result = bitcal::bit_and(lhs_words, rhs_words);
    const auto span_result = bitcal::bit_or(lhs_span, rhs_span);

    for (std::size_t i = 0; i < 4; ++i) {
        BITCAL_ASSERT_EQ(array_result.word(i), lhs_words[i] & rhs_words[i]);
        BITCAL_ASSERT_EQ(span_result.word(i), lhs_words[i] | rhs_words[i]);
    }
    return true;
}

// bit_block 与 array 形态值等价：两者经同一静态宽度协议求值，
// array 直接传入同时覆盖隐式 array -> span 转换。
BITCAL_TEST_CASE(test_block_matches_array_form) {
    const std::array<std::uint64_t, 4> a_words{0xF0F0F0F0F0F0F0F0ULL, 0x0F0F0F0F0F0F0F0FULL, 0, 0};
    const std::array<std::uint64_t, 4> b_words{0xFFFFFFFFFFFFFFFFULL, 0xAAAAAAAAAAAAAAAAULL, 0, 0};

    const auto a = bitcal::bit_block<256>::from_words(a_words);
    const auto b = bitcal::bit_block<256>::from_words(b_words);

    const auto via_span_and = bitcal::bit_and(a_words, b_words);
    const auto via_block_and = bitcal::bit_and(a, b);
    const auto via_span_or = bitcal::bit_or(a_words, b_words);
    const auto via_block_or = bitcal::bit_or(a, b);
    const auto via_span_xor = bitcal::bit_xor(a_words, b_words);
    const auto via_block_xor = bitcal::bit_xor(a, b);
    const auto via_span_andnot = bitcal::bit_andnot(a_words, b_words);
    const auto via_block_andnot = bitcal::bit_andnot(a, b);

    const auto via_span_shl = bitcal::shift_left(a_words, 65);
    const auto via_block_shl = bitcal::shift_left(a, 65);
    const auto via_span_shr = bitcal::shift_right(a_words, 65);
    const auto via_block_shr = bitcal::shift_right(a, 65);

    // 混合形态：同一协议下拥有型与数组可直接混用，无需转换。
    const auto mixed_and = bitcal::bit_and(a, b_words);

    return bitcal::equals(via_span_and, via_block_and) && bitcal::equals(via_span_or, via_block_or) &&
           bitcal::equals(via_span_xor, via_block_xor) && bitcal::equals(via_span_andnot, via_block_andnot) &&
           bitcal::equals(via_span_shl, via_block_shl) && bitcal::equals(via_span_shr, via_block_shr) &&
           bitcal::equals(mixed_and, via_span_and);
}

// *_into 与返回型算法走同一条存储协议：同一次调用里四种存储形态可任意混用，
// out 也可以是裸数组 / span / array 这类不属于 bit_block 的外部存储。
BITCAL_TEST_CASE(test_into_accepts_mixed_storage_types) {
    const std::array<std::uint64_t, 4> lhs_words{0xF0F0F0F0F0F0F0F0ULL, 0x0FULL, 0x00FF00FF00FF00FFULL, 1ULL << 63};
    const std::uint64_t rhs_words[4]{0xFFFFFFFFFFFFFFFFULL, 0x0FULL, 0xFF00FF00FF00FF00ULL, 0x8000000000000001ULL};
    const auto lhs = bitcal::bit_block<256>::from_words(lhs_words);
    const auto rhs = bitcal::bit_block<256>::from_words(rhs_words);

    std::uint64_t and_out[4] = {};
    std::uint64_t or_backing[4] = {};
    std::span<std::uint64_t, 4> or_out(or_backing);
    std::array<std::uint64_t, 4> xor_out{};
    bitcal::bit_block<256> andnot_out{};

    bitcal::and_into(lhs_words, rhs, and_out);
    bitcal::or_into(lhs, rhs_words, or_out);
    bitcal::xor_into(lhs_words, rhs_words, xor_out);
    bitcal::andnot_into(lhs, rhs, andnot_out);

    for (std::size_t i = 0; i < 4; ++i) {
        BITCAL_ASSERT_EQ(and_out[i], lhs_words[i] & rhs_words[i]);
        BITCAL_ASSERT_EQ(or_backing[i], lhs_words[i] | rhs_words[i]);
        BITCAL_ASSERT_EQ(xor_out[i], lhs_words[i] ^ rhs_words[i]);
        BITCAL_ASSERT_EQ(andnot_out.word(i), lhs_words[i] & ~rhs_words[i]);
    }
    return true;
}

BITCAL_TEST_CASE(test_into_accepts_temporary_borrowed_span_output) {
    const std::array<std::uint64_t, 4> lhs_words{0xF0ULL, 0x0FULL, 1ULL, 0x8000000000000000ULL};
    const std::array<std::uint64_t, 4> rhs_words{0xFFULL, 0xF0ULL, 1ULL, 0x8000000000000000ULL};
    std::uint64_t backing[4]{};

    bitcal::xor_into(lhs_words, rhs_words, std::span<std::uint64_t, 4>(backing, 4));

    BITCAL_ASSERT_EQ(backing[0], std::uint64_t{0x0FULL});
    BITCAL_ASSERT_EQ(backing[1], std::uint64_t{0xFFULL});
    BITCAL_ASSERT_EQ(backing[2], std::uint64_t{0});
    BITCAL_ASSERT_EQ(backing[3], std::uint64_t{0});
    return true;
}

// 同一底层数组上首尾相邻（[0..4) 与 [4..8)）属于不相交半开区间，
// 在 Debug 构建下验证重叠检测的边界条件不会把相邻切片误判为部分重叠。
BITCAL_TEST_CASE(test_adjacent_non_overlapping_spans_succeed) {
    std::array<std::uint64_t, 8> storage{0xF0ULL, 0x0FULL, 0xAAULL, 0x55ULL, 0xFFULL, 0xF0ULL, 0x0FULL, 0xFFULL};
    const std::span<const std::uint64_t, 4> lo_in(storage.data(), 4);
    const std::span<const std::uint64_t, 4> hi_in(storage.data() + 4, 4);

    bitcal::and_into(lo_in, hi_in, std::span<std::uint64_t, 4>(storage.data() + 4, 4));
    BITCAL_ASSERT_EQ(storage[4], std::uint64_t{0xF0ULL});
    BITCAL_ASSERT_EQ(storage[5], std::uint64_t{0x00ULL});
    BITCAL_ASSERT_EQ(storage[6], std::uint64_t{0x0AULL});
    BITCAL_ASSERT_EQ(storage[7], std::uint64_t{0x55ULL});

    bitcal::xor_into(lo_in, hi_in, std::span<std::uint64_t, 4>(storage.data(), 4));
    BITCAL_ASSERT_EQ(storage[0], std::uint64_t{0x00ULL});
    BITCAL_ASSERT_EQ(storage[1], std::uint64_t{0x0FULL});
    BITCAL_ASSERT_EQ(storage[2], std::uint64_t{0xA0ULL});
    BITCAL_ASSERT_EQ(storage[3], std::uint64_t{0x00ULL});

    const auto hi_block = bitcal::bit_block<256>::from_words(hi_in);
    hi_block.copy_words_to(std::span<std::uint64_t, 4>(storage.data(), 4));
    for (std::size_t i = 0; i < 4; ++i) {
        BITCAL_ASSERT_EQ(storage[i], storage[i + 4]);
    }
    return true;
}

BITCAL_TEST_CASE(test_random_shift_left_matches_reference_model_256) {
    for (const auto& tc : bitcal::test::make_random_shift_cases<256>(0x51F7ULL, 64)) {
        const auto actual = bitcal::shift_left(tc.block, tc.count);
        const auto expected = bitcal::test::reference_shift_left<256>(tc.words, tc.count);

        for (std::size_t i = 0; i < bitcal::bit_block<256>::word_count; ++i) {
            BITCAL_ASSERT_EQ(actual.word(i), expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_random_shift_right_matches_reference_model_256) {
    for (const auto& tc : bitcal::test::make_random_shift_cases<256>(0x5B17ULL, 64)) {
        const auto actual = bitcal::shift_right(tc.block, tc.count);
        const auto expected = bitcal::test::reference_shift_right<256>(tc.words, tc.count);

        for (std::size_t i = 0; i < bitcal::bit_block<256>::word_count; ++i) {
            BITCAL_ASSERT_EQ(actual.word(i), expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_random_shift_left_matches_reference_model_512) {
    // 512 位 = 8 词块，覆盖 word_shift 达 7 的多词链（256 位随机对照最大只到 word_shift <= 3）。
    for (const auto& tc : bitcal::test::make_random_shift_cases<512>(0x5121ULL, 64)) {
        const auto actual = bitcal::shift_left(tc.block, tc.count);
        const auto expected = bitcal::test::reference_shift_left<512>(tc.words, tc.count);

        for (std::size_t i = 0; i < bitcal::bit_block<512>::word_count; ++i) {
            BITCAL_ASSERT_EQ(actual.word(i), expected[i]);
        }
    }

    return true;
}

BITCAL_TEST_CASE(test_random_shift_right_matches_reference_model_512) {
    for (const auto& tc : bitcal::test::make_random_shift_cases<512>(0x5122ULL, 64)) {
        const auto actual = bitcal::shift_right(tc.block, tc.count);
        const auto expected = bitcal::test::reference_shift_right<512>(tc.words, tc.count);

        for (std::size_t i = 0; i < bitcal::bit_block<512>::word_count; ++i) {
            BITCAL_ASSERT_EQ(actual.word(i), expected[i]);
        }
    }

    return true;
}

int main() {
    std::cout << "=== BitCal test suite ===" << std::endl;

    // 用例经 BITCAL_TEST_CASE 自注册，main() 无需（也无法）漏注册任何测试
    const auto registered = bitcal::test::run_all_registered(g_counters);
    if (registered == 0) {
        std::cerr << "No tests registered" << std::endl;
        return 1;
    }

    std::cout << std::endl;
    std::cout << "Passed: " << g_counters.pass << std::endl;
    std::cout << "Failed: " << g_counters.fail << std::endl;

    return g_counters.fail == 0 ? 0 : 1;
}
