#include <cstdint>

#include <array>
#include <iomanip>
#include <iostream>

#include <bitcal/bitcal.hpp>

namespace {

// 高位在左、每 8 位一组，与手写二进制的习惯一致。
void print_word_bits(const std::uint64_t word) {
    for (int bit = 63; bit >= 0; --bit) {
        std::cout << ((word >> bit) & 1ULL);
        if (bit % 8 == 0 && bit > 0) {
            std::cout << ' ';
        }
    }
}

// 从高位字打到低位字：屏幕上从上到下，即全局位号从高到低。
void print_block_bits(const char* const label, const bitcal::bit_block<256>& block) {
    std::cout << "  " << label << '\n';
    for (std::size_t i = bitcal::bit_block<256>::word_count; i > 0; --i) {
        std::cout << "    word[" << i - 1 << "]  ";
        print_word_bits(block.word(i - 1));
        std::cout << '\n';
    }
}

void print_hex_word(const char* const label, const std::uint64_t word) {
    std::cout << "  " << std::left << std::setw(24) << label << "0x" << std::right << std::hex << std::setfill('0')
              << std::setw(16) << word << std::dec << std::setfill(' ') << '\n';
}

template <typename Value>
void print_value(const char* const label, const Value& value) {
    std::cout << "  " << std::left << std::setw(24) << label << std::right << value << '\n';
}

}  // namespace

int main() {
    // 两个 256 位值：各由四个 64 位字构造。
    const std::array<std::uint64_t, 4> lhs_words{0xF0F0F0F0F0F0F0F0ULL, 0x0ULL, 0x0ULL, 0x0ULL};
    const std::array<std::uint64_t, 4> rhs_words{0xFFFFFFFFFFFFFFFFULL, 0x0ULL, 0x0ULL, 0x0ULL};

    const auto lhs = bitcal::bit_block<256>::from_words(lhs_words);
    const auto rhs = bitcal::bit_block<256>::from_words(rhs_words);

    std::cout << "BitCal basic usage (backend: " << bitcal::active_backend_name << ")\n";

    std::cout << "\n== 位运算：out[i] 只取决于 lhs[i] 与 rhs[i] ==\n";
    print_hex_word("lhs.word(0)", lhs.word(0));
    print_hex_word("rhs.word(0)", rhs.word(0));
    print_hex_word("bit_and(lhs, rhs)", bitcal::bit_and(lhs, rhs).word(0));
    print_hex_word("bit_or(lhs, rhs)", bitcal::bit_or(lhs, rhs).word(0));
    const auto andnot_result = bitcal::bit_andnot(lhs, rhs);
    print_hex_word("bit_andnot(lhs, rhs)", andnot_result.word(0));

    // 原地形态：结果写进已有存储，out 可以就是 lhs 自己。
    auto xored = lhs;
    bitcal::xor_into(xored, rhs, xored);
    print_hex_word("xor_into(lhs, rhs, x)", xored.word(0));

    std::cout << "\n== 查询 ==\n";
    print_value("popcount(lhs)", bitcal::popcount(lhs));
    print_value("is_zero(andnot)", bitcal::is_zero(andnot_result) ? "yes" : "no");
    // 数组 / C 数组 / 静态 span 与 bit_block 走同一协议，可直接喂给算法，无需先拷贝进块。
    print_value("popcount(lhs_words)", bitcal::popcount(lhs_words));

    // 左移 65 位 = 每个字上移 1 个字，再在字内左移 1 位；字内左移溢出的最高位进位到下一个字
    // （shifted.word(2) 末尾的 1 就是 lhs.word(0) 的最高位）。
    const auto shifted = bitcal::shift_left(lhs, 65);
    std::cout << "\n== 移位：shift_left(lhs, 65)，上移 1 个字 + 字内左移 1 位，溢出位进位到下一个字 ==\n";
    print_block_bits("lhs", lhs);
    print_block_bits("shifted", shifted);

    return 0;
}
