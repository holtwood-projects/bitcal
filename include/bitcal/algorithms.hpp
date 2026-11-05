#pragma once

#include "bit_block.hpp"
#include "detail/word_ops.hpp"

#include <array>
#include <iterator>
#include <span>
#include <type_traits>

namespace bitcal {

namespace detail {

// 静态宽度 word range 的 extent：std::array / C 数组 / 静态 std::span。
// 主模板无 value 成员，未覆盖的类型经 static_word_range concept 被 SFINAE 排除。
template <typename T>
struct static_word_extent {};
template <std::size_t N>
struct static_word_extent<std::array<std::uint64_t, N>> : std::integral_constant<std::size_t, N> {};
template <std::size_t N>
struct static_word_extent<std::uint64_t[N]> : std::integral_constant<std::size_t, N> {};
template <std::size_t N>
    requires(N != std::dynamic_extent)
struct static_word_extent<std::span<std::uint64_t, N>> : std::integral_constant<std::size_t, N> {};
template <std::size_t N>
    requires(N != std::dynamic_extent)
struct static_word_extent<std::span<const std::uint64_t, N>> : std::integral_constant<std::size_t, N> {};

template <typename T>
concept static_word_range = requires { static_word_extent<std::remove_cvref_t<T>>::value; };

template <typename T>
constexpr std::size_t static_word_extent_v = static_word_extent<std::remove_cvref_t<T>>::value;

template <typename T>
constexpr std::span<const std::uint64_t, static_word_extent_v<T>> as_word_span(const T& range) noexcept {
    return std::span<const std::uint64_t, static_word_extent_v<T>>(std::data(range), static_word_extent_v<T>);
}

template <typename Op, std::size_t N>
[[nodiscard]] inline bit_block<N * 64> compose_binary_block(const std::span<const std::uint64_t, N> lhs,
                                                            const std::span<const std::uint64_t, N> rhs) noexcept {
    bit_block<N * 64> out;
    detail::binary_words<Op>(const_bit_view(lhs.data(), N), const_bit_view(rhs.data(), N), out.view());
    return out;
}

// 静态宽度 range 入口：宽度从 extent 推导，两侧宽度不一致是编译错误。
template <typename Op, typename Lhs, typename Rhs>
[[nodiscard]] inline auto compose_binary_range(const Lhs& lhs, const Rhs& rhs) noexcept {
    constexpr std::size_t lhs_words = static_word_extent_v<Lhs>;
    constexpr std::size_t rhs_words = static_word_extent_v<Rhs>;
    static_assert(lhs_words == rhs_words, "bitcal: word counts must match");
    return compose_binary_block<Op>(as_word_span(lhs), as_word_span(rhs));
}

// shift_left / shift_right 的共享骨架：新建块并在其上运行单遍融合内核
// （读 `value`、写块）。两个 shift 仅在被调用的 `shift_*_fused` 上不同，
// 故经 `ShiftOp` 路由而非复制骨架。满宽度及以上直接短路返回零块，不触内核。
template <std::size_t Bits, typename ShiftOp>
[[nodiscard]] constexpr bit_block<Bits> compose_shifted_block(const std::span<const std::uint64_t, Bits / 64> value,
                                                              const std::size_t count, ShiftOp shift_op) noexcept {
    if (count >= Bits) {
        return bit_block<Bits>{};
    }

    bit_block<Bits> out;
    shift_op(out.view().data(), value.data(), count);
    return out;
}

}  // namespace detail

inline void and_into(const const_bit_view lhs, const const_bit_view rhs, bit_view out) noexcept {
    detail::binary_words<detail::and_op>(lhs, rhs, out);
}

inline void or_into(const const_bit_view lhs, const const_bit_view rhs, bit_view out) noexcept {
    detail::binary_words<detail::or_op>(lhs, rhs, out);
}

inline void xor_into(const const_bit_view lhs, const const_bit_view rhs, bit_view out) noexcept {
    detail::binary_words<detail::xor_op>(lhs, rhs, out);
}

inline void andnot_into(const const_bit_view lhs, const const_bit_view rhs, bit_view out) noexcept {
    detail::binary_words<detail::andnot_op>(lhs, rhs, out);
}

template <detail::static_word_range Lhs, detail::static_word_range Rhs>
[[nodiscard]] inline auto bit_and(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary_range<detail::and_op>(lhs, rhs);
}

template <detail::static_word_range Lhs, detail::static_word_range Rhs>
[[nodiscard]] inline auto bit_or(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary_range<detail::or_op>(lhs, rhs);
}

template <detail::static_word_range Lhs, detail::static_word_range Rhs>
[[nodiscard]] inline auto bit_xor(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary_range<detail::xor_op>(lhs, rhs);
}

template <detail::static_word_range Lhs, detail::static_word_range Rhs>
[[nodiscard]] inline auto bit_andnot(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary_range<detail::andnot_op>(lhs, rhs);
}

[[nodiscard]] constexpr bool equals(const const_bit_view lhs, const const_bit_view rhs) noexcept {
    return detail::equals_words(lhs, rhs);
}

[[nodiscard]] constexpr bool is_zero(const const_bit_view value) noexcept {
    return detail::is_zero_words(value);
}

[[nodiscard]] constexpr std::uint64_t popcount(const const_bit_view value) noexcept {
    return detail::popcount_words(value);
}

template <detail::static_word_range Words>
[[nodiscard]] constexpr auto shift_left(const Words& value, const std::size_t count) noexcept {
    constexpr std::size_t wc = detail::static_word_extent_v<Words>;
    return detail::compose_shifted_block<wc * 64>(
        detail::as_word_span(value), count, [](std::uint64_t* out, const std::uint64_t* in, std::size_t c) noexcept {
            detail::shift_left_fused<wc>(out, in, c);
        });
}

template <detail::static_word_range Words>
[[nodiscard]] constexpr auto shift_right(const Words& value, const std::size_t count) noexcept {
    constexpr std::size_t wc = detail::static_word_extent_v<Words>;
    return detail::compose_shifted_block<wc * 64>(
        detail::as_word_span(value), count, [](std::uint64_t* out, const std::uint64_t* in, std::size_t c) noexcept {
            detail::shift_right_fused<wc>(out, in, c);
        });
}

// --- bit_block overloads (Bits deduced from function arguments) -------------
// 静态宽度形态从 range extent 推导宽度；bit_block 重载再省一步 .words()：
//
//     auto c = bit_and(a.words(), b.words());   // 静态宽度形态（std::array / C 数组 / span 同理）
//     auto c = bit_and(a, b);                   // 拥有型形态

template <std::size_t Bits>
[[nodiscard]] inline bit_block<Bits> bit_and(const bit_block<Bits>& lhs, const bit_block<Bits>& rhs) noexcept {
    return bit_and(lhs.words(), rhs.words());
}

template <std::size_t Bits>
[[nodiscard]] inline bit_block<Bits> bit_or(const bit_block<Bits>& lhs, const bit_block<Bits>& rhs) noexcept {
    return bit_or(lhs.words(), rhs.words());
}

template <std::size_t Bits>
[[nodiscard]] inline bit_block<Bits> bit_xor(const bit_block<Bits>& lhs, const bit_block<Bits>& rhs) noexcept {
    return bit_xor(lhs.words(), rhs.words());
}

template <std::size_t Bits>
[[nodiscard]] inline bit_block<Bits> bit_andnot(const bit_block<Bits>& lhs, const bit_block<Bits>& rhs) noexcept {
    return bit_andnot(lhs.words(), rhs.words());
}

template <std::size_t Bits>
[[nodiscard]] constexpr bit_block<Bits> shift_left(const bit_block<Bits>& value, const std::size_t count) noexcept {
    return shift_left(value.words(), count);
}

template <std::size_t Bits>
[[nodiscard]] constexpr bit_block<Bits> shift_right(const bit_block<Bits>& value, const std::size_t count) noexcept {
    return shift_right(value.words(), count);
}

}  // namespace bitcal
