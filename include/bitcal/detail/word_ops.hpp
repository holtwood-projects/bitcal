#pragma once

#include "../config.hpp"
#include "overlap.hpp"

#include <cstddef>
#include <cstdint>

#if BITCAL_HAS_AVX2 || BITCAL_HAS_NEON
#include <type_traits>
#endif

namespace bitcal::detail {

// 四个二元操作各自只描述一次语义。word() 服务 scalar 与尾部；
// vector() 仅在对应架构后端存在，避免把 AVX2 intrinsics 暴露到 ARM。
struct and_op {
    [[nodiscard]] static constexpr std::uint64_t word(const std::uint64_t lhs, const std::uint64_t rhs) noexcept {
        return lhs & rhs;
    }

#if BITCAL_HAS_AVX2
    [[nodiscard]] static __m256i vector(const __m256i lhs, const __m256i rhs) noexcept {
        return _mm256_and_si256(lhs, rhs);
    }
#elif BITCAL_HAS_NEON
    [[nodiscard]] static uint64x2_t vector(const uint64x2_t lhs, const uint64x2_t rhs) noexcept {
        return vandq_u64(lhs, rhs);
    }
#endif
};

struct or_op {
    [[nodiscard]] static constexpr std::uint64_t word(const std::uint64_t lhs, const std::uint64_t rhs) noexcept {
        return lhs | rhs;
    }

#if BITCAL_HAS_AVX2
    [[nodiscard]] static __m256i vector(const __m256i lhs, const __m256i rhs) noexcept {
        return _mm256_or_si256(lhs, rhs);
    }
#elif BITCAL_HAS_NEON
    [[nodiscard]] static uint64x2_t vector(const uint64x2_t lhs, const uint64x2_t rhs) noexcept {
        return vorrq_u64(lhs, rhs);
    }
#endif
};

struct xor_op {
    [[nodiscard]] static constexpr std::uint64_t word(const std::uint64_t lhs, const std::uint64_t rhs) noexcept {
        return lhs ^ rhs;
    }

#if BITCAL_HAS_AVX2
    [[nodiscard]] static __m256i vector(const __m256i lhs, const __m256i rhs) noexcept {
        return _mm256_xor_si256(lhs, rhs);
    }
#elif BITCAL_HAS_NEON
    [[nodiscard]] static uint64x2_t vector(const uint64x2_t lhs, const uint64x2_t rhs) noexcept {
        return veorq_u64(lhs, rhs);
    }
#endif
};

struct andnot_op {
    [[nodiscard]] static constexpr std::uint64_t word(const std::uint64_t lhs, const std::uint64_t rhs) noexcept {
        return lhs & ~rhs;
    }

#if BITCAL_HAS_AVX2
    // AVX2 的 andnot 以 (rhs, lhs) 参数序计算 lhs & ~rhs。
    [[nodiscard]] static __m256i vector(const __m256i lhs, const __m256i rhs) noexcept {
        return _mm256_andnot_si256(rhs, lhs);
    }
#elif BITCAL_HAS_NEON
    [[nodiscard]] static uint64x2_t vector(const uint64x2_t lhs, const uint64x2_t rhs) noexcept {
        return vbicq_u64(lhs, rhs);
    }
#endif
};

// shift 单遍融合内核：读 `in`、写 `out`，一次扫描完成词移（word_shift）+ 位移（bit_shift）。
// 每个输出字只依赖两个独立输入字，无串行 carry 依赖链；count==0 与 count>=N*64 均由公式
// 天然正确（越界项取 0），无需特判。`out` / `in` 不得重叠（公开 API 的 `out` 总是新建
// bit_block，in/out 永不重叠），Debug 下检查所有重叠（含部分重叠）。
template <std::size_t N>
constexpr void shift_left_fused(std::uint64_t* out, const std::uint64_t* in, const std::size_t count) noexcept {
    static_assert(N > 0, "Array size must be positive");
    assert_output_words_do_not_overlap(out, in, N);

    const std::size_t word_shift = count / 64;
    const std::size_t bit_shift = count % 64;
    for (std::size_t i = 0; i < N; ++i) {
        // 主源词：in[i-word_shift] 左移 bit_shift；i < word_shift 时为 0（低位补零）。
        const std::uint64_t shifted = (i >= word_shift) ? in[i - word_shift] << bit_shift : 0;
        // 进位词：in[i-word_shift-1] 的高 bit_shift 位落到 out[i] 低位；bit_shift==0 短路避免 >>64 UB。
        const std::uint64_t carry = (bit_shift != 0 && i > word_shift) ? in[i - word_shift - 1] >> (64 - bit_shift) : 0;
        out[i] = shifted | carry;
    }
}

template <std::size_t N>
constexpr void shift_right_fused(std::uint64_t* out, const std::uint64_t* in, const std::size_t count) noexcept {
    static_assert(N > 0, "Array size must be positive");
    assert_output_words_do_not_overlap(out, in, N);

    const std::size_t word_shift = count / 64;
    const std::size_t bit_shift = count % 64;
    for (std::size_t i = 0; i < N; ++i) {
        // 主源词：in[i+word_shift] 右移 bit_shift；i+word_shift >= N 时为 0（高位补零）。
        const std::uint64_t shifted = (i + word_shift < N) ? in[i + word_shift] >> bit_shift : 0;
        // 进位词：in[i+word_shift+1] 的低 bit_shift 位落到 out[i] 高位；bit_shift==0 短路避免 <<64 UB。
        const std::uint64_t carry =
            (bit_shift != 0 && i + word_shift + 1 < N) ? in[i + word_shift + 1] << (64 - bit_shift) : 0;
        out[i] = shifted | carry;
    }
}

// 二元位运算的统一分派：宽度 N 编译期固定，AVX2 每次 4 字，NEON 每次 2 字，
// 其余与尾部走 scalar。循环上界编译期可知，小宽度直接完全展开；架构分支在
// 编译期完成，不引入运行时后端选择。out 可与 lhs / rhs 完全重合，禁止部分重叠。
template <typename Op, std::size_t N>
constexpr void binary_words(const std::uint64_t* lhs, const std::uint64_t* rhs, std::uint64_t* out) noexcept {
    assert_output_words_overlap_only_if_identical(out, lhs, N);
    assert_output_words_overlap_only_if_identical(out, rhs, N);

    std::size_t i = 0;
#if BITCAL_HAS_AVX2 || BITCAL_HAS_NEON
    if (!std::is_constant_evaluated()) {
#if BITCAL_HAS_AVX2
        for (; i + 4 <= N; i += 4) {
            const auto lhs_vec = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(lhs + i));
            const auto rhs_vec = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(rhs + i));
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(out + i), Op::vector(lhs_vec, rhs_vec));
        }
#elif BITCAL_HAS_NEON
        for (; i + 2 <= N; i += 2) {
            const auto lhs_vec = vld1q_u64(lhs + i);
            const auto rhs_vec = vld1q_u64(rhs + i);
            vst1q_u64(out + i, Op::vector(lhs_vec, rhs_vec));
        }
#endif
    }
#endif

    for (; i < N; ++i) {
        out[i] = Op::word(lhs[i], rhs[i]);
    }
}

}  // namespace bitcal::detail
