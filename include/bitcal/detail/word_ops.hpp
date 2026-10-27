#pragma once

#include "../bit_view.hpp"
#include "../config.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>

#include <bit>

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
// bit_block，in/out 永不重叠），`assert(out != in)` 仅作 Debug 前置检查。
template <std::size_t N>
constexpr void shift_left_fused(std::uint64_t* out, const std::uint64_t* in, const std::size_t count) noexcept {
    static_assert(N > 0, "Array size must be positive");
    assert(out != in);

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
    assert(out != in);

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

// 二元位运算的统一分派：AVX2 每次 4 字，NEON 每次 2 字，其余与尾部走 scalar。
// 架构分支在编译期完成，不引入运行时后端选择。
template <typename Op>
BITCAL_FORCEINLINE void binary_words(const const_bit_view lhs, const const_bit_view rhs, bit_view out) noexcept {
    assert(lhs.word_count() == rhs.word_count());
    assert(lhs.word_count() == out.word_count());

    const auto* lhs_data = lhs.data();
    const auto* rhs_data = rhs.data();
    auto* out_data = out.data();
    const std::size_t word_count = out.word_count();

    std::size_t i = 0;
#if BITCAL_HAS_AVX2
    for (; i + 4 <= word_count; i += 4) {
        const auto lhs_vec = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(lhs_data + i));
        const auto rhs_vec = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(rhs_data + i));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(out_data + i), Op::vector(lhs_vec, rhs_vec));
    }
#elif BITCAL_HAS_NEON
    for (; i + 2 <= word_count; i += 2) {
        const auto lhs_vec = vld1q_u64(lhs_data + i);
        const auto rhs_vec = vld1q_u64(rhs_data + i);
        vst1q_u64(out_data + i, Op::vector(lhs_vec, rhs_vec));
    }
#endif

    for (; i < word_count; ++i) {
        out_data[i] = Op::word(lhs_data[i], rhs_data[i]);
    }
}

// 查询算法保持 scalar：在 <=512 位块上没有稳定 SIMD 收益，普通循环同时支持
// constexpr 与运行时，不需要 `if consteval` 分叉。
[[nodiscard]] constexpr bool is_zero_words(const const_bit_view value) noexcept {
    for (std::size_t i = 0; i < value.word_count(); ++i) {
        if (value.word(i) != 0) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] constexpr std::uint64_t popcount_words(const const_bit_view value) noexcept {
    std::uint64_t total = 0;
    for (std::size_t i = 0; i < value.word_count(); ++i) {
        total += static_cast<std::uint64_t>(std::popcount(value.word(i)));
    }
    return total;
}

[[nodiscard]] constexpr bool equals_words(const const_bit_view lhs, const const_bit_view rhs) noexcept {
    if (lhs.word_count() != rhs.word_count()) {
        return false;
    }

    for (std::size_t i = 0; i < lhs.word_count(); ++i) {
        if (lhs.word(i) != rhs.word(i)) {
            return false;
        }
    }
    return true;
}

}  // namespace bitcal::detail
