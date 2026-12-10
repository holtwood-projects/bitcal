#pragma once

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

// 平台承诺必须尽早生效：未支持平台若静默落到 scalar，会让“未验证平台”
// 看起来受支持。这里直接拒绝，不为它们保留隐含分支。
#if !defined(__linux__)
#error "bitcal requires Linux"
#endif

#if !BITCAL_ARCH_X86 && !BITCAL_ARCH_ARM64
#error "bitcal requires Linux x86-64 or AArch64"
#endif

// 平台承诺仅 GCC / Clang：其他编译器直接报错，不保留未经验证的静默降级分支。
#if !defined(__GNUC__) && !defined(__clang__)
#error "bitcal requires GCC or Clang on Linux x86-64 or AArch64"
#endif

#include <cstddef>
#include <cstdint>

#define BITCAL_VERSION_MAJOR 4
#define BITCAL_VERSION_MINOR 5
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
