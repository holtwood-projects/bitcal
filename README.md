# BitCal

<p align="center">
  <strong>纯头文件 C++20 位运算练习库，x86-64 AVX2 / AArch64 NEON</strong>
</p>

<p align="center">
  <a href="https://github.com/holtwood-projects/bitcal/actions/workflows/ci.yml"><img src="https://github.com/holtwood-projects/bitcal/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue.svg" alt="许可证"></a>
  <a href="https://en.cppreference.com/w/cpp/20"><img src="https://img.shields.io/badge/C%2B%2B-20-blue.svg" alt="C++20"></a>
  <a href="#状态"><img src="https://img.shields.io/badge/status-experimental-orange.svg" alt="状态"></a>
</p>

---

## 概述

**BitCal** 是一个个人业余练习库，探索 SIMD 位运算在定宽字块上的最小实现。设计优先级：**小巧、可读、可快速迭代**，不追通用性。

整个库只有 `include/bitcal/` 下的 5 个头文件，公开模型分三层：

| 层 | 名字 | 职责 |
|------|------|------|
| 拥有类型 | `bit_block<Bits>` | 固定宽度位存储，自己持有一组 64 位字 |
| 存储协议 | `static_word_range` concept | 让 `bit_block` / `std::array` / C 数组 / 静态 `std::span` 被同一批算法接受 |
| 自由算法 | `bit_and()`、`and_into()`、`popcount()`、`shift_left()` 等 | 宽度从存储类型推导，宽度错配是编译错误 |

`<bitcal/bitcal.hpp>` 是唯一公开入口。

## 状态

实验性。业余练习仓库，不保证 API 跨版本稳定，破坏性变更在 CHANGELOG 显式记录。

- 语言基线：C++20
- 平台：Linux x86-64 / AArch64（GCC 11+；Clang 18/21 已验证）；非 Linux 或其他架构在 `config.hpp` 直接编译报错
- 后端：`scalar` / `avx2` / `neon`，编译期由 `BITCAL_HAS_AVX2` / `BITCAL_HAS_NEON` 固定，无运行时选择
- 分发模型：源码集成、单一构建目标；不提供预编译二进制

## 快速开始

```cpp
#include <bitcal/bitcal.hpp>
#include <array>
#include <cstdint>
#include <iostream>

int main() {
    const std::array<std::uint64_t, 4> lhs_words{0xF0F0F0F0F0F0F0F0ULL, 0, 0, 0};
    const std::array<std::uint64_t, 4> rhs_words{0xFFFFFFFFFFFFFFFFULL, 0, 0, 0};

    const auto lhs = bitcal::bit_block<256>::from_words(lhs_words);
    const auto rhs = bitcal::bit_block<256>::from_words(rhs_words);

    // 宽度从存储类型推导，不需要显式模板实参
    const auto and_result = bitcal::bit_and(lhs, rhs);
    const auto andnot_result = bitcal::bit_andnot(lhs, rhs);

    std::cout << "bit_and(lhs, rhs).word(0) = 0x" << std::hex << and_result.word(0) << '\n';
    std::cout << "popcount(lhs) = " << std::dec << bitcal::popcount(lhs) << '\n';
    std::cout << "is_zero(andnot)? " << (bitcal::is_zero(andnot_result) ? "yes" : "no") << '\n';
}
```

输出：

```text
bit_and(lhs, rhs).word(0) = 0xf0f0f0f0f0f0f0f0
popcount(lhs) = 32
is_zero(andnot)? yes
```

`examples/basic_usage.cpp` 是同一组数据的完整版：补齐 `or` / `xor` 与原地形态，并用按字分行的二进制位视图演示跨字移位。

## 存储布局

`bit_block<Bits>` 是 `Bits / 64` 个连续的 `std::uint64_t` 字。以 256 位为例：

```text
           highest word                                 lowest word
          +--------------+--------------+--------------+--------------+
          |   words[3]   |   words[2]   |   words[1]   |   words[0]   |
          | bits 255..192| bits 191..128| bits 127..64 |  bits 63..0  |
          +--------------+--------------+--------------+--------------+
              8 bytes        8 bytes        8 bytes        8 bytes
```

- **字序**：`words[0]` 是最低位字，位于内存最低地址；`words[i]` 承载全局位 `i * 64` 到 `i * 64 + 63`。
- **位序**：字内第 `j` 位是 `(words[i] >> j) & 1`，即全局位 `i * 64 + j`。这是逻辑位序，与机器字节序无关。
- **移位**：`shift_left(value, count)` 把全局位 `k` 移到 `k + count`，`shift_right(value, count)` 把全局位 `k` 移到 `k - count`；移出宽度的位丢弃，空位补零。
- **对齐**：`sizeof` 始终等于 `字数 * 8`。`Bits % 256 == 0` 时在所有后端下保证 32 字节对齐——此时 size 本身是 32 的倍数，对齐不引入填充；320 / 384 / 448 等宽度使用 `uint64_t` 自然对齐。对齐规则不随后端或 SIMD 编译选项变化；AVX2 / NEON 内核都用 unaligned load/store，对齐是存储优化而非正确性前提。

## API 参考

### 核心类型

| 类型 / 概念 | 说明 |
|------|------|
| `bit_block<Bits>` | 拥有固定宽度位存储。`Bits >= 64` 且为 64 的倍数（如 64、128、192、256、320、384、512） |
| `static_word_range` | 静态宽度存储协议 concept：所有算法的输入约束，`bit_block` / `std::array<std::uint64_t, N>` / `std::uint64_t[N]` / 静态 `std::span<std::uint64_t, N>` 与 `std::span<const std::uint64_t, N>` 均满足 |
| `static_word_count_v<T>` | 静态宽度存储协议的编译期字数入口；泛型代码按类型 `T` 推导 `N`，位数为 `N * 64` |
| `mutable_static_word_range` | 可写形态 concept：`*_into` 输出侧约束，排除 `std::span<const uint64_t>` 等只读存储 |

常用成员：

| 成员 | 说明 |
|------|------|
| `bit_block<Bits> block;` | 默认构造为全零；`bit_block` 平凡可复制（trivially copyable）且为标准布局 |
| `bit_block<Bits>::word_count` | 编译期字数（位数为 `word_count * 64`） |
| `bit_block<Bits>::from_words(words)` | 从静态宽度 word 数组 / span 复制构造 |
| `block.words()` | 获取静态 extent 的 word span |
| `block.data()` | 访问底层字指针（满足 `std::data` 协议，`bit_block` 由此参与静态宽度算法） |
| `block.size()` | 字数（满足 `std::size` 协议；与数组 / C 数组 / 静态 span 统一以字为单位，泛型代码可统一推导宽度） |
| `block.word(i)` | 读取第 `i` 个 64 位字 |
| `block.copy_words_to(out)` | 复制到静态宽度 word 输出 |

> **宽度约束说明**：`Bits % 64 == 0` 是硬约束，刻意只服务 64 倍数宽度场景（SHA 指纹、AES 块、SIMD 字块等）。不覆盖任意位宽需求（如 Curve25519 的 255 位、Bloom filter 的 `k*m` 变宽、位图索引的尾字非对齐）。原因：64 位字粒度是 SIMD 字打包与零跨字位偏移分支的前提，破坏它会动摇当前性能模型。

### 算法

| 类别 | 函数 |
|------|------|
| 位运算 | `bit_and()`, `bit_or()`, `bit_xor()`, `bit_andnot()` |
| 原地位运算 | `and_into()`, `or_into()`, `xor_into()`, `andnot_into()` |
| 查询（constexpr） | `equals()`, `is_zero()`, `popcount()` |
| 移位（constexpr） | `shift_left()`, `shift_right()` |

`bit_*` 与 `*_into` 共用同一内核（SIMD 构建下含 intrinsics），只能在运行时调用；查询与移位是纯标量循环，可在编译期求值。`bit_andnot()` / `andnot_into()` 的语义固定为 `lhs & ~rhs`。

> **统一协议**：所有算法（含原地 `*_into` 与查询 `equals` / `is_zero` / `popcount`）接受四类非零静态宽度 word 存储——`bit_block` / `std::array` / C 数组 / 静态 `std::span` 走同一条 `static_word_range` 协议，宽度从存储类型推导，可自由混用（如 `bit_and(block, words)`），宽度错配一律是编译错误。该协议是有意封闭的受支持类型集合，不是用户类型扩展点。对外部存储的非拥有访问直接用静态 `std::span<std::uint64_t, N>`，库不另设视图类型。

> **契约说明**：所有算法的宽度在编译期从存储类型推导，宽度错配一律是编译错误——包括 `*_into()` 的三方宽度与 `equals()` 的两侧宽度，不存在运行时才暴露的宽度错误。零长度数组 / span 不属于该协议。
>
> **别名契约**：`*_into()` 内核逐字独立（`out[i]` 只依赖 `lhs[i]` / `rhs[i]`），`out` 可与 `lhs` 或 `rhs` 别名（含传入同一存储）；`copy_words_to()` 支持自拷贝。

## 后端

后端在编译期由 `BITCAL_HAS_AVX2` / `BITCAL_HAS_NEON` 固定，无运行时选择。只有二元位运算（`bit_*` / `*_into`）有 SIMD 路径；查询与移位在所有后端上都是标量循环。

x86-64：`scalar` / `avx2`

- AVX2 build：`-mavx2`（或 `-march=native`）。二元位运算每次处理 4 个字（一条 256 位 `__m256i`），因此 `>= 256` 位才走向量路径，不足 4 个字的尾部逐字处理；`shift` 与查询为 scalar constexpr。
- Scalar build：显式 `-mno-avx2`，所有宽度走标量循环。`BITCAL_NATIVE_ARCH=OFF` 只表示不追加 `-march=native`，不保证关闭 AVX2。

AArch64：`scalar` / `neon`

- NEON build：AArch64 默认启用（编译器定义 `__ARM_NEON`）。二元位运算每次处理 2 个字（一条 128 位 `uint64x2_t`），因此 `>= 128` 位才走向量路径，奇数个字的尾部走 scalar。
- 查询算法（`equals` / `is_zero` / `popcount`）在两种架构上都走 scalar 循环；`NOTES.md` 记录了不做 SIMD 查询的取舍。

`bitcal::active_backend_name` 暴露当前编译期后端名（`"scalar"` / `"avx2"` / `"neon"`），可用于日志或基准指纹；它不是运行时切换开关。

> **编译选项一致性**：后端在编译期固定且库为 header-only，同一程序的所有翻译单元必须以一致的架构与 SIMD 编译选项构建。混用（如部分 TU 带 `-mavx2`、部分不带）会使同一批 inline 内核在不同 TU 中定义不一致，构成 ODR 违规。`bit_block` 的对象布局已不随后端变化，但这不能消除 ODR 违规本身；链接器仍可能任意保留其中一版内核。

## 集成

CMake 源码集成（作为子项目引入时，测试与示例默认关闭）：

```cmake
add_subdirectory(path/to/bitcal bitcal-build)
target_link_libraries(your_target PRIVATE bitcal)
```

BitCal 是 header-only；不使用 CMake 时，也可以直接把 `include/` 加入头文件搜索路径，并自行确保 C++20 与 SIMD 编译选项。x86-64 要启用 AVX2 路径，消费目标自身需带 `-mavx2` 或 `-march=native`；同一程序所有翻译单元的 SIMD 编译选项必须一致。

## 构建

```bash
# 默认开发配置（x86-64 自动 AVX2；AArch64 自动 NEON）
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBITCAL_BUILD_TESTS=ON -DBITCAL_BUILD_EXAMPLES=ON -DBITCAL_NATIVE_ARCH=ON
cmake --build build --config Release -j"$(nproc)"
ctest --test-dir build --output-on-failure -C Release
./build/examples/basic_usage
```

x86-64 scalar 路径（验证 `BITCAL_HAS_AVX2 == 0` 分支，已进 CI；`-mno-avx2` 仅适用于 x86）：

```bash
cmake -S . -B build-scalar -DCMAKE_BUILD_TYPE=Release -DBITCAL_BUILD_TESTS=ON -DBITCAL_NATIVE_ARCH=OFF -DCMAKE_CXX_FLAGS="-mno-avx2"
cmake --build build-scalar -j"$(nproc)"
ctest --test-dir build-scalar --output-on-failure
```

Sanitizer（ASan + UBSan）验证是本地手动步骤，不进 CI；命令见 `AGENTS.md` §7。

## 基准

`benchmarks/` 含一个可执行文件 `benchmark_compare`：BitCal 与 `std::bitset` 对比计时。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBITCAL_BUILD_BENCHMARKS=ON -DBITCAL_NATIVE_ARCH=ON
cmake --build build -j"$(nproc)"
./build/benchmark_compare
```

`std/BitCal` 列是 `std::bitset min / BitCal min`：`> 1` 表示 BitCal 更快。成对测量会在同一轮样本内交替两侧先后，降低机器负载漂移造成的顺序偏差；亚纳秒行需结合 `NOTES.md` 的测量限制解读，解读前先 `taskset -c` 绑核。

结果在本地生成，不入库；计时 harness 自研 `std::chrono`，无 google-benchmark 依赖。

## 仓库结构

```text
include/bitcal/
├── bitcal.hpp          唯一公开入口
├── config.hpp          平台门禁、版本号、编译期后端选择
├── bit_block.hpp       拥有类型 bit_block<Bits>
├── algorithms.hpp      存储协议 concept 与全部公开算法
└── detail/
    └── word_ops.hpp    标量 / AVX2 / NEON 内核
tests/                  单可执行文件测试；support/ 内含逐位参考模型
examples/               可运行示例
benchmarks/             与 std::bitset 的对比基准
NOTES.md                设计取舍与已知不修的限制
```

建议阅读顺序：`config.hpp`（后端如何选定）→ `bit_block.hpp`（数据长什么样）→ `detail/word_ops.hpp`（内核怎么算）→ `algorithms.hpp`（协议与公开算法）。
