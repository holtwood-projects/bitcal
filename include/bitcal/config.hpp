#pragma once

#include <cstddef>
#include <cstdint>

// 当前只支持 Linux 上的两个 64 位架构：x86-64 与 AArch64。
#if defined(__x86_64__)
#define BITCAL_ARCH_X86 1
#else
#define BITCAL_ARCH_X86 0
#endif

#if defined(__aarch64__)
#define BITCAL_ARCH_ARM64 1
#else
#define BITCAL_ARCH_ARM64 0
#endif

// 平台承诺仅 GCC / Clang：其他编译器直接报错，不保留未经验证的静默降级分支。
#if defined(__GNUC__) || defined(__clang__)
#define BITCAL_FORCEINLINE __attribute__((always_inline)) inline
#else
#error "bitcal requires GCC or Clang on Linux x86-64 or AArch64"
#endif

#define BITCAL_VERSION_MAJOR 4
#define BITCAL_VERSION_MINOR 2
#define BITCAL_VERSION_PATCH 0
#define BITCAL_VERSION ((BITCAL_VERSION_MAJOR << 16) | (BITCAL_VERSION_MINOR << 8) | BITCAL_VERSION_PATCH)

// 后端在编译期固定，不做运行时探测：
// - x86-64 需要编译器定义 __AVX2__；
// - AArch64 需要 __ARM_NEON（正常 AArch64 目标默认具备）。
#if BITCAL_ARCH_X86 && defined(__AVX2__)
#define BITCAL_HAS_AVX2 1
#else
#define BITCAL_HAS_AVX2 0
#endif

#if BITCAL_ARCH_ARM64 && defined(__ARM_NEON)
#define BITCAL_HAS_NEON 1
#else
#define BITCAL_HAS_NEON 0
#endif

#if BITCAL_HAS_AVX2
#include <immintrin.h>
#elif BITCAL_HAS_NEON
#include <arm_neon.h>
#endif

namespace bitcal {

// bit_block 的存储对齐。AVX2 构建下，仅当 Bits >= 256 且为 256 的倍数时用
// 32 字节对齐；此时 size 本身就是 32 的倍数，对齐不会引入尾部填充。其它宽度
// 用 uint64 自然对齐，保证 sizeof(bit_block<Bits>) 始终等于 word_count * 8。
// NEON 内核使用 vld1q/vst1q，不要求 16 字节对齐，因此 NEON 构建也保持自然对齐。
template <std::size_t Bits>
constexpr std::size_t get_optimal_alignment() noexcept {
    if constexpr (Bits >= 256 && Bits % 256 == 0 && BITCAL_HAS_AVX2)
        return 32;
    else
        return alignof(std::uint64_t);
}

// 编译期后端名。不存在运行时后端选择：当前后端在编译期由
// BITCAL_HAS_AVX2 / BITCAL_HAS_NEON 固定。
#if BITCAL_HAS_AVX2
inline constexpr const char* active_backend_name = "avx2";
#elif BITCAL_HAS_NEON
inline constexpr const char* active_backend_name = "neon";
#else
inline constexpr const char* active_backend_name = "scalar";
#endif

}  // namespace bitcal
