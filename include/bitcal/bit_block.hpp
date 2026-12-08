#pragma once

#include "config.hpp"

#include "bit_view.hpp"

#include <cassert>

#include <array>
#include <span>

namespace bitcal {

template <std::size_t Bits>
class bit_block {
    static_assert(Bits >= 64, "Bits must be at least 64");
    static_assert(Bits % 64 == 0, "Bits must be a multiple of 64");

public:
    static constexpr std::size_t bits = Bits;
    static constexpr std::size_t word_count = Bits / 64;
    static constexpr std::size_t storage_alignment = get_optimal_alignment<Bits>();

    constexpr bit_block() noexcept = default;

    [[nodiscard]] static constexpr bit_block from_words(std::span<const std::uint64_t, word_count> words) noexcept {
        bit_block out;
        // 固定长度逐 word 拷贝同时适用于 constexpr 与运行时，编译器会消除循环开销。
        for (std::size_t i = 0; i < word_count; ++i) {
            out.words_[i] = words[i];
        }
        return out;
    }

    [[nodiscard]] constexpr bit_view view() noexcept { return bit_view(words_.data(), word_count); }
    [[nodiscard]] constexpr const_bit_view view() const noexcept { return const_bit_view(words_.data(), word_count); }

    // 静态 extent 的 span 形态与 from_words/copy_words_to 对称，喂给 span 形态
    // 算法（bit_and(words, words) 从中推导宽度）。
    [[nodiscard]] constexpr std::span<std::uint64_t, word_count> words() noexcept { return words_; }
    [[nodiscard]] constexpr std::span<const std::uint64_t, word_count> words() const noexcept { return words_; }

    // data() 使 bit_block 满足 std::data 协议：静态宽度算法（bit_and 等）
    // 与数组 / span 走同一条泛型路径，不需要为拥有型单写转发重载。
    [[nodiscard]] constexpr std::uint64_t* data() noexcept { return words_.data(); }
    [[nodiscard]] constexpr const std::uint64_t* data() const noexcept { return words_.data(); }

    [[nodiscard]] constexpr std::uint64_t word(const std::size_t index) const noexcept {
        assert(index < word_count);
        return words_[index];
    }

    constexpr void copy_words_to(std::span<std::uint64_t, word_count> out) const noexcept {
        // 逐 word 赋值支持与块自身完全重合的自拷贝，不承诺任意部分重叠。
        for (std::size_t i = 0; i < word_count; ++i) {
            out[i] = words_[i];
        }
    }

private:
    alignas(storage_alignment) std::array<std::uint64_t, word_count> words_{};
};

}  // namespace bitcal
