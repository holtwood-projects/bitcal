#pragma once

#include "bit_block.hpp"
#include "detail/word_ops.hpp"

#include <cstddef>
#include <cstdint>

#include <array>
#include <bit>
#include <concepts>
#include <iterator>
#include <ranges>
#include <span>
#include <type_traits>

namespace bitcal {

namespace detail {

// 静态宽度 word 存储的 extent：std::array / C 数组 / 静态 std::span / bit_block。
// 主模板无 value 成员，未覆盖的类型经 static_word_range concept 被 SFINAE 排除。
template <typename T>
struct static_word_extent {};
template <std::size_t N>
    requires(N != 0)
struct static_word_extent<std::array<std::uint64_t, N>> : std::integral_constant<std::size_t, N> {};
template <std::size_t N>
    requires(N != 0)
struct static_word_extent<std::uint64_t[N]> : std::integral_constant<std::size_t, N> {};
template <std::size_t N>
    requires(N != std::dynamic_extent && N != 0)
struct static_word_extent<std::span<std::uint64_t, N>> : std::integral_constant<std::size_t, N> {};
template <std::size_t N>
    requires(N != std::dynamic_extent && N != 0)
struct static_word_extent<std::span<const std::uint64_t, N>> : std::integral_constant<std::size_t, N> {};
template <std::size_t Bits>
struct static_word_extent<bit_block<Bits>> : std::integral_constant<std::size_t, Bits / 64> {};

template <typename T>
constexpr std::size_t static_word_extent_v = static_word_extent<std::remove_cvref_t<T>>::value;

}  // namespace detail

// 全库统一的封闭存储协议：bit_block / std::array / C 数组 / 静态 std::span
// 可直接喂给所有算法，宽度从类型推导，宽度错配是编译错误。零长度存储被排除：
// 拥有结果类型 bit_block 要求至少一个 word，不能形成半支持状态。
// 视图层即 std::span 本身，库不发明自定义视图类型。
template <typename T>
concept static_word_range = requires(const T& value) {
    detail::static_word_extent<std::remove_cvref_t<T>>::value;
    { std::data(value) } -> std::convertible_to<const std::uint64_t*>;
    { std::size(value) } -> std::convertible_to<std::size_t>;
};

// concept 约束的是类型而非某个 constexpr 对象，因此宽度必须有类型级入口；
// 否则消费方即使受 static_word_range 约束，也无法在泛型代码中推导 N。
template <static_word_range T>
inline constexpr std::size_t static_word_count_v = detail::static_word_extent<std::remove_cvref_t<T>>::value;

// 可写形态：约束 *_into 的输出侧。span<const uint64_t> 等只读存储被排除。
template <typename T>
concept mutable_static_word_range = static_word_range<T> && requires(T& value) {
    { std::data(value) } -> std::convertible_to<std::uint64_t*>;
};

namespace detail {

// 输出侧的值类别契约：借用视图右值仍指向外部存储，写入可观察；拥有型右值
// 在调用结束后销毁，写入会被静默丢弃。本协议封闭，span 是其中唯一的借用视图。
template <typename T>
concept mutable_static_word_output =
    mutable_static_word_range<T> &&
    (std::is_lvalue_reference_v<T&&> || std::ranges::borrowed_range<std::remove_cvref_t<T>>);

// 原地二元运算的共享骨架：宽度一致性在编译期检查，然后进 SIMD/scalar 统一分派。
template <typename Op, static_word_range Lhs, static_word_range Rhs, mutable_static_word_range Out>
constexpr void binary_into(const Lhs& lhs, const Rhs& rhs, Out& out) noexcept {
    constexpr std::size_t words = static_word_extent_v<Lhs>;
    static_assert(words == static_word_extent_v<Rhs>, "bitcal: word counts must match");
    static_assert(words == static_word_extent_v<Out>, "bitcal: word counts must match");
    binary_words<Op, words>(std::data(lhs), std::data(rhs), std::data(out));
}

// 返回型共享骨架：宽度从两侧 extent 推导，结果写入新建块。
template <typename Op, static_word_range Lhs, static_word_range Rhs>
[[nodiscard]] constexpr auto compose_binary(const Lhs& lhs, const Rhs& rhs) noexcept {
    constexpr std::size_t words = static_word_extent_v<Lhs>;
    static_assert(words == static_word_extent_v<Rhs>, "bitcal: word counts must match");
    bit_block<words * 64> out;
    binary_words<Op, words>(std::data(lhs), std::data(rhs), out.data());
    return out;
}

}  // namespace detail

template <static_word_range Lhs, static_word_range Rhs, typename Out>
    requires detail::mutable_static_word_output<Out> && (static_word_count_v<Lhs> == static_word_count_v<Rhs>) &&
             (static_word_count_v<Lhs> == static_word_count_v<Out>)
constexpr void and_into(const Lhs& lhs, const Rhs& rhs, Out&& out) noexcept {
    detail::binary_into<detail::and_op>(lhs, rhs, out);
}

template <static_word_range Lhs, static_word_range Rhs, typename Out>
    requires detail::mutable_static_word_output<Out> && (static_word_count_v<Lhs> == static_word_count_v<Rhs>) &&
             (static_word_count_v<Lhs> == static_word_count_v<Out>)
constexpr void or_into(const Lhs& lhs, const Rhs& rhs, Out&& out) noexcept {
    detail::binary_into<detail::or_op>(lhs, rhs, out);
}

template <static_word_range Lhs, static_word_range Rhs, typename Out>
    requires detail::mutable_static_word_output<Out> && (static_word_count_v<Lhs> == static_word_count_v<Rhs>) &&
             (static_word_count_v<Lhs> == static_word_count_v<Out>)
constexpr void xor_into(const Lhs& lhs, const Rhs& rhs, Out&& out) noexcept {
    detail::binary_into<detail::xor_op>(lhs, rhs, out);
}

template <static_word_range Lhs, static_word_range Rhs, typename Out>
    requires detail::mutable_static_word_output<Out> && (static_word_count_v<Lhs> == static_word_count_v<Rhs>) &&
             (static_word_count_v<Lhs> == static_word_count_v<Out>)
constexpr void andnot_into(const Lhs& lhs, const Rhs& rhs, Out&& out) noexcept {
    detail::binary_into<detail::andnot_op>(lhs, rhs, out);
}

template <static_word_range Lhs, static_word_range Rhs>
    requires(static_word_count_v<Lhs> == static_word_count_v<Rhs>)
[[nodiscard]] constexpr bit_block<static_word_count_v<Lhs> * 64> bit_and(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary<detail::and_op>(lhs, rhs);
}

template <static_word_range Lhs, static_word_range Rhs>
    requires(static_word_count_v<Lhs> == static_word_count_v<Rhs>)
[[nodiscard]] constexpr bit_block<static_word_count_v<Lhs> * 64> bit_or(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary<detail::or_op>(lhs, rhs);
}

template <static_word_range Lhs, static_word_range Rhs>
    requires(static_word_count_v<Lhs> == static_word_count_v<Rhs>)
[[nodiscard]] constexpr bit_block<static_word_count_v<Lhs> * 64> bit_xor(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary<detail::xor_op>(lhs, rhs);
}

template <static_word_range Lhs, static_word_range Rhs>
    requires(static_word_count_v<Lhs> == static_word_count_v<Rhs>)
[[nodiscard]] constexpr bit_block<static_word_count_v<Lhs> * 64> bit_andnot(const Lhs& lhs, const Rhs& rhs) noexcept {
    return detail::compose_binary<detail::andnot_op>(lhs, rhs);
}

// 查询不保留手写 SIMD 分派；普通循环同时支持 constexpr 与运行时。equals 与
// is_zero 均用无分支归约而非提前退出：定宽全扫描成本固定，规整归约更利于编译器
// 在 AVX2 / scalar 下生成紧凑无分支代码。宽度错配与全库一致，是编译错误。
template <static_word_range Lhs, static_word_range Rhs>
    requires(static_word_count_v<Lhs> == static_word_count_v<Rhs>)
[[nodiscard]] constexpr bool equals(const Lhs& lhs, const Rhs& rhs) noexcept {
    constexpr std::size_t words = static_word_count_v<Lhs>;
    const auto* lhs_data = std::data(lhs);
    const auto* rhs_data = std::data(rhs);
    std::uint64_t diff = 0;
    for (std::size_t i = 0; i < words; ++i) {
        diff |= lhs_data[i] ^ rhs_data[i];
    }
    return diff == 0;
}

template <static_word_range Words>
[[nodiscard]] constexpr bool is_zero(const Words& value) noexcept {
    const auto* data = std::data(value);
    std::uint64_t acc = 0;
    for (std::size_t i = 0; i < static_word_count_v<Words>; ++i) {
        acc |= data[i];
    }
    return acc == 0;
}

template <static_word_range Words>
[[nodiscard]] constexpr std::uint64_t popcount(const Words& value) noexcept {
    const auto* data = std::data(value);
    std::uint64_t total = 0;
    for (std::size_t i = 0; i < static_word_count_v<Words>; ++i) {
        total += static_cast<std::uint64_t>(std::popcount(data[i]));
    }
    return total;
}

// 融合内核对任意 count 天然正确（越界项取 0，含 count >= 宽度），无需特判；
// 结果写入新建块，in/out 永不重叠，满足内核的不重叠前置条件。
template <static_word_range Words>
[[nodiscard]] constexpr bit_block<static_word_count_v<Words> * 64> shift_left(const Words& value,
                                                                              const std::size_t count) noexcept {
    constexpr std::size_t words = static_word_count_v<Words>;
    bit_block<words * 64> out;
    detail::shift_left_fused<words>(out.data(), std::data(value), count);
    return out;
}

template <static_word_range Words>
[[nodiscard]] constexpr bit_block<static_word_count_v<Words> * 64> shift_right(const Words& value,
                                                                               const std::size_t count) noexcept {
    constexpr std::size_t words = static_word_count_v<Words>;
    bit_block<words * 64> out;
    detail::shift_right_fused<words>(out.data(), std::data(value), count);
    return out;
}

}  // namespace bitcal
