#pragma once

#include "bit_block.hpp"
#include "detail/word_ops.hpp"

#include <array>
#include <iterator>
#include <span>
#include <type_traits>

namespace bitcal {

namespace detail {

// 静态宽度 word range 的 extent：std::array / C 数组 / 静态 std::span / bit_block。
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
template <std::size_t Bits>
struct static_word_extent<bit_block<Bits>> : std::integral_constant<std::size_t, Bits / 64> {};

template <typename T>
concept static_word_range = requires { static_word_extent<std::remove_cvref_t<T>>::value; };

template <typename T>
constexpr std::size_t static_word_extent_v = static_word_extent<std::remove_cvref_t<T>>::value;

// 宽度从两侧 extent 推导，不一致是编译错误。std::data 统一覆盖数组 / span /
// bit_block（bit_block 经 data() 成员参与同一协议），结果写入新建块。
template <typename Op, typename Lhs, typename Rhs>
[[nodiscard]] inline auto compose_binary(const Lhs& lhs, const Rhs& rhs) noexcept {
    constexpr std::size_t lhs_words = static_word_extent_v<Lhs>;
    constexpr std::size_t rhs_words = static_word_extent_v<Rhs>;
    static_assert(lhs_words == rhs_words, "bitcal: word counts must match");
    bit_block<lhs_words * 64> out;
    binary_words<Op>(const_bit_view(std::data(lhs), lhs_words), const_bit_view(std::data(rhs), rhs_words), out.view());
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
    return detail::compose_binary<detail::and_op>(lhs, rhs);
}

template <detail::static_word_range Lhs, detail::static_word_range Rhs>
[[nodiscard]] inline auto bit_or(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary<detail::or_op>(lhs, rhs);
}

template <detail::static_word_range Lhs, detail::static_word_range Rhs>
[[nodiscard]] inline auto bit_xor(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary<detail::xor_op>(lhs, rhs);
}

template <detail::static_word_range Lhs, detail::static_word_range Rhs>
[[nodiscard]] inline auto bit_andnot(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary<detail::andnot_op>(lhs, rhs);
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

// 融合内核对任意 count 天然正确（越界项取 0，含 count >= 宽度），无需特判；
// 结果写入新建块，in/out 永不重叠，满足内核的不重叠前置条件。
template <detail::static_word_range Words>
[[nodiscard]] constexpr auto shift_left(const Words& value, const std::size_t count) noexcept {
    constexpr std::size_t words = detail::static_word_extent_v<Words>;
    bit_block<words * 64> out;
    detail::shift_left_fused<words>(out.data(), std::data(value), count);
    return out;
}

template <detail::static_word_range Words>
[[nodiscard]] constexpr auto shift_right(const Words& value, const std::size_t count) noexcept {
    constexpr std::size_t words = detail::static_word_extent_v<Words>;
    bit_block<words * 64> out;
    detail::shift_right_fused<words>(out.data(), std::data(value), count);
    return out;
}

}  // namespace bitcal
