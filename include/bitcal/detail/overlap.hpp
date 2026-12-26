#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>

#include <functional>
#include <type_traits>

namespace bitcal::detail {

// 无关对象的指针内建关系比较只有 unspecified result；overlap 判断需要
// std::less 提供的严格全序。运行期 Debug 检查不能在常量求值中执行。
[[nodiscard]] inline bool word_ranges_overlap(const std::uint64_t* lhs, const std::uint64_t* rhs,
                                              const std::size_t words) noexcept {
    const auto* lhs_end = lhs + words;
    const auto* rhs_end = rhs + words;
    const std::less<const std::uint64_t*> less{};
    return less(lhs, rhs_end) && less(rhs, lhs_end);
}

constexpr void assert_output_words_overlap_only_if_identical([[maybe_unused]] std::uint64_t* out,
                                                             [[maybe_unused]] const std::uint64_t* in,
                                                             [[maybe_unused]] const std::size_t words) noexcept {
    if (!std::is_constant_evaluated()) {
        assert(out == in || !word_ranges_overlap(out, in, words));
    }
}

constexpr void assert_output_words_do_not_overlap([[maybe_unused]] std::uint64_t* out,
                                                  [[maybe_unused]] const std::uint64_t* in,
                                                  [[maybe_unused]] const std::size_t words) noexcept {
    if (!std::is_constant_evaluated()) {
        assert(!word_ranges_overlap(out, in, words));
    }
}

}  // namespace bitcal::detail
