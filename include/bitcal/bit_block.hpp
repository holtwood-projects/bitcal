#pragma once

#include "config.hpp"

#include "detail/overlap.hpp"

#include <cassert>

#include <array>
#include <span>

namespace bitcal {

template <std::size_t Bits>
class bit_block {
    static_assert(Bits >= 64, "Bits must be at least 64");
    static_assert(Bits % 64 == 0, "Bits must be a multiple of 64");

    // size 本身是 32 的倍数时，32 字节对齐不会引入尾部填充；对齐规则与后端
    // 解耦，避免同一 bit_block 类型因 SIMD 编译选项不同而具有不同对象布局。
    static constexpr std::size_t alignment = (Bits % 256 == 0) ? 32 : alignof(std::uint64_t);

public:
    static constexpr std::size_t word_count = Bits / 64;

    constexpr bit_block() noexcept = default;

    [[nodiscard]] friend constexpr bool operator==(const bit_block&, const bit_block&) noexcept = default;

    [[nodiscard]] static constexpr bit_block from_words(std::span<const std::uint64_t, word_count> words) noexcept {
        bit_block out;
        // 固定长度逐 word 拷贝同时适用于 constexpr 与运行时，编译器会消除循环开销。
        for (std::size_t i = 0; i < word_count; ++i) {
            out.words_[i] = words[i];
        }
        return out;
    }

    // 静态 extent 的 span 形态与 from_words/copy_words_to 对称，用于把块交给
    // 只认 std::span 的外部 API；喂 bitcal 算法不需要它，bit_block 自身即协议类型。
    [[nodiscard]] constexpr std::span<std::uint64_t, word_count> words() noexcept { return words_; }
    [[nodiscard]] constexpr std::span<const std::uint64_t, word_count> words() const noexcept { return words_; }

    // size() 以字为单位，使 bit_block 满足 std::size 协议：std::data / std::size
    // 是连续存储访问的孪生对，数组 / C 数组 / 静态 span 都满足 std::size，
    // bit_block 缺它则消费方写泛型代码时无法统一推导宽度——协议只完成一半。
    [[nodiscard]] constexpr std::size_t size() const noexcept { return word_count; }

    // data() 使 bit_block 满足 std::data 协议：静态宽度算法（bit_and 等）
    // 与数组 / span 走同一条泛型路径，不需要为拥有型单写转发重载。
    [[nodiscard]] constexpr std::uint64_t* data() noexcept { return words_.data(); }
    [[nodiscard]] constexpr const std::uint64_t* data() const noexcept { return words_.data(); }

    [[nodiscard]] constexpr std::uint64_t word(const std::size_t index) const noexcept {
        assert(index < word_count);
        return words_[index];
    }

    constexpr void copy_words_to(std::span<std::uint64_t, word_count> out) const noexcept {
        // 完全重合的自拷贝是空操作；提前返回也避免编译器把它折叠成禁止重叠的 memcpy。
        detail::assert_output_words_overlap_only_if_identical(out.data(), words_.data(), word_count);
        if (out.data() == words_.data()) {
            return;
        }
        for (std::size_t i = 0; i < word_count; ++i) {
            out[i] = words_[i];
        }
    }

private:
    alignas(alignment) std::array<std::uint64_t, word_count> words_{};
};

}  // namespace bitcal
