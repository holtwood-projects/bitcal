**English** | [中文](#chinese)

<a id="top"></a>

# BitCal

BitCal is a small, header-only C++20 library for bitwise operations on fixed-width word blocks. It is an experimental practice project: the goal is a compact and readable implementation, not a general-purpose bit-manipulation framework.

The library supports Linux on x86-64 and AArch64, with compile-time scalar, AVX2, and NEON backends. `<bitcal/bitcal.hpp>` is the only public include.

## Design highlights

- Widths live in the type system: public algorithm signatures reject mismatched word counts through `requires` constraints.
- The storage protocol is deliberately closed and uses `std::span` directly instead of a custom view layer.
- Object layout does not depend on the selected SIMD backend; 32-byte alignment is used only when it adds no padding.
- Performance decisions are benchmark- and disassembly-driven, including the cases where measurements falsified a design. See `NOTES.md`.

## Small example

```cpp
#include <bitcal/bitcal.hpp>
#include <array>
#include <cstdint>
#include <iostream>

int main() {
    const std::array<std::uint64_t, 4> a_words{0xF0F0F0F0F0F0F0F0ULL, 0, 0, 0};
    const std::array<std::uint64_t, 4> b_words{0xFFFFFFFFFFFFFFFFULL, 0, 0, 0};

    const auto a = bitcal::bit_block<256>::from_words(a_words);
    const auto b = bitcal::bit_block<256>::from_words(b_words);

    const auto both = bitcal::bit_and(a, b);
    const auto not_b = bitcal::bit_andnot(a, b);   // a & ~b

    std::cout << std::hex << both.word(0) << '\n';
    std::cout << std::dec << bitcal::popcount(a) << '\n';
    std::cout << bitcal::is_zero(not_b) << '\n';
}
```

`examples/basic_usage.cpp` shows the same API with more operators and cross-word shifts.

## API in brief

`bit_block<Bits>` owns a fixed-width block. `Bits` must be at least 64 and a multiple of 64. Algorithms can also work directly on `std::array<std::uint64_t, N>`, C arrays, and static-extent `std::span` through the `static_word_range` concept. `mutable_static_word_range` is the type-level writable form used for outputs, and `static_word_count_v<T>` exposes the compile-time word count to generic code. Widths are taken from the storage type, so a width mismatch is a compile-time error rather than a runtime failure.

Main operations:

- bitwise: `bit_and`, `bit_or`, `bit_xor`, `bit_andnot`
- in-place: `and_into`, `or_into`, `xor_into`, `andnot_into`
- queries: `equals`, `is_zero`, `popcount`
- shifts: `shift_left`, `shift_right`

Important details:

- `bit_andnot` always means `lhs & ~rhs`.
- Same-width `bit_block` values support `==` and `!=`; `equals` compares any two storage forms accepted by the protocol.
- A `*_into` output must be disjoint from each input range or exactly coincide with it; partial overlap is not supported. `copy_words_to()` uses the same exact-overlap rule for self-copy.
- An owning output object must be an lvalue. A temporary mutable static-extent `std::span` is accepted because it is a non-owning view of external storage.
- All algorithms are `constexpr`. Binary bitwise operations use SIMD at runtime when available and scalar word loops during constant evaluation.
- The supported storage types are intentionally closed; `static_word_range` is not a user extension point.
- Zero-length storage is not part of the protocol.

Useful `bit_block` members include `word_count`, `from_words()`, `words()`, `data()`, `size()`, `word(i)`, and `copy_words_to()`.

## Bit layout

A block is stored as consecutive 64-bit words. `words[0]` is the lowest word; bit `j` inside `words[i]` is global bit `i * 64 + j`. This logical numbering does not depend on machine endianness.

`shift_left(value, count)` moves global bit `k` to `k + count`; `shift_right` moves it to `k - count`. Bits shifted outside the block are discarded and new bits are zero-filled.

`sizeof(bit_block<Bits>)` is always `Bits / 8`. Widths that are multiples of 256 bits are 32-byte aligned; other supported widths use normal `uint64_t` alignment. SIMD kernels use unaligned loads, so alignment is only a storage optimization, never a correctness requirement.

## Backends

The backend is fixed at compile time. There is no runtime dispatch.

- x86-64: scalar or AVX2. AVX2 handles four words per vector operation, with a scalar tail.
- AArch64: scalar or NEON. NEON handles two words per vector operation, with a scalar tail.
- `bitcal::active_backend_name` reports the compile-time backend for logs and benchmarks.

Because the library is header-only, all translation units in one program must use consistent architecture/SIMD compiler flags. Mixing flags such as `-mavx2` in only some translation units can violate the ODR.

## Use from CMake

```cmake
add_subdirectory(path/to/bitcal bitcal-build)
target_link_libraries(your_target PRIVATE bitcal)
```

You can also add `include/` to the include path directly. If you want the AVX2 path, compile the consuming target with `-mavx2` or `-march=native`.

## Build and test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DBITCAL_BUILD_TESTS=ON -DBITCAL_BUILD_EXAMPLES=ON -DBITCAL_NATIVE_ARCH=ON
cmake --build build --config Release -j"$(nproc)"
ctest --test-dir build --output-on-failure -C Release
./build/examples/basic_usage
```

Force the x86-64 scalar path:

```bash
cmake -S . -B build-scalar -DCMAKE_BUILD_TYPE=Release \
  -DBITCAL_BUILD_TESTS=ON -DBITCAL_NATIVE_ARCH=OFF -DCMAKE_CXX_FLAGS="-mno-avx2"
cmake --build build-scalar -j"$(nproc)"
ctest --test-dir build-scalar --output-on-failure
```

Benchmarks compare BitCal with `std::bitset`:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBITCAL_BUILD_BENCHMARKS=ON -DBITCAL_NATIVE_ARCH=ON
cmake --build build -j"$(nproc)"
./build/benchmarks/benchmark_compare
```

Benchmark output is local-only. Read `NOTES.md` before interpreting very small timings; it also records design trade-offs and limitations that are intentional.

## Status and license

Experimental. The API may change between versions; breaking changes are recorded in `CHANGELOG.md`. Released under the [MIT](LICENSE) license.

---

<a id="chinese"></a>
[English](#top) | **中文**

# BitCal

BitCal 是一个小巧的 C++20 header-only 位运算练习库，操作对象是固定宽度的 64 位字块。它是实验性项目，目标是实现紧凑、可读、容易迭代，而不是做通用位运算框架。

当前支持 Linux x86-64 和 AArch64，后端为编译期选定的 scalar、AVX2 或 NEON。唯一公开入口是 `<bitcal/bitcal.hpp>`。

## 设计要点

- 宽度进入类型系统：公开算法签名通过 `requires` 约束在编译期拒绝字数不匹配。
- 存储协议刻意封闭，直接使用 `std::span`，不发明自定义视图层。
- 对象布局不随 SIMD 后端变化；只有不引入填充时才启用 32 字节对齐。
- 性能取舍由基准和反汇编驱动，包括实测证伪后回退的设计。详见 `NOTES.md`。

## 简单示例

```cpp
#include <bitcal/bitcal.hpp>
#include <array>
#include <cstdint>
#include <iostream>

int main() {
    const std::array<std::uint64_t, 4> a_words{0xF0F0F0F0F0F0F0F0ULL, 0, 0, 0};
    const std::array<std::uint64_t, 4> b_words{0xFFFFFFFFFFFFFFFFULL, 0, 0, 0};

    const auto a = bitcal::bit_block<256>::from_words(a_words);
    const auto b = bitcal::bit_block<256>::from_words(b_words);

    const auto both = bitcal::bit_and(a, b);
    const auto not_b = bitcal::bit_andnot(a, b);   // a & ~b

    std::cout << std::hex << both.word(0) << '\n';
    std::cout << std::dec << bitcal::popcount(a) << '\n';
    std::cout << bitcal::is_zero(not_b) << '\n';
}
```

`examples/basic_usage.cpp` 用同一组数据展示了更多运算符和跨字移位。

## API 简介

`bit_block<Bits>` 拥有固定宽度位存储。`Bits` 必须大于等于 64，并且是 64 的倍数。算法也可以通过 `static_word_range` concept 直接接受 `std::array<std::uint64_t, N>`、C 数组和静态长度 `std::span`。`mutable_static_word_range` 是输出侧使用的类型级可写约束，`static_word_count_v<T>` 则向泛型代码暴露编译期字数。宽度从存储类型推导，所以宽度不匹配会在编译期报错，而不是留到运行时。

主要操作：

- 位运算：`bit_and`、`bit_or`、`bit_xor`、`bit_andnot`
- 原地运算：`and_into`、`or_into`、`xor_into`、`andnot_into`
- 查询：`equals`、`is_zero`、`popcount`
- 移位：`shift_left`、`shift_right`

几个重要约定：

- `bit_andnot` 的语义固定为 `lhs & ~rhs`。
- 同宽度 `bit_block` 支持 `==` / `!=`；`equals` 用来比较协议接受的任意两种存储形态。
- `*_into` 的输出必须与每个输入范围完全不相交，或者与该输入范围完全重合；不支持部分重叠。`copy_words_to()` 的自拷贝也使用同一条完全重合规则。
- 拥有型输出对象必须是左值；可变的静态长度 `std::span` 临时对象可以作为输出，因为它只是外部存储的非拥有视图。
- 所有算法都是 `constexpr`。二元位运算在运行时有 SIMD 路径，在常量求值中使用 scalar 逐字循环。
- 支持的存储类型是刻意封闭的集合，`static_word_range` 不是用户扩展点。
- 零长度存储不属于这个协议。

`bit_block` 常用成员包括 `word_count`、`from_words()`、`words()`、`data()`、`size()`、`word(i)` 和 `copy_words_to()`。

## 位布局

位块由连续的 64 位字组成。`words[0]` 是最低位字；`words[i]` 内第 `j` 位对应全局位 `i * 64 + j`。这是逻辑编号，和机器字节序无关。

`shift_left(value, count)` 把全局位 `k` 移到 `k + count`，`shift_right` 移到 `k - count`。移出范围的位丢弃，空位补零。

`sizeof(bit_block<Bits>)` 始终等于 `Bits / 8`。宽度为 256 位倍数时保证 32 字节对齐，其他支持的宽度使用 `uint64_t` 自然对齐。SIMD kernel 使用 unaligned load/store，因此对齐只是存储优化，不是正确性前提。

## 后端

后端在编译期固定，没有运行时切换。

- x86-64：scalar 或 AVX2。AVX2 每次向量处理 4 个字，尾部用 scalar。
- AArch64：scalar 或 NEON。NEON 每次向量处理 2 个字，尾部用 scalar。
- `bitcal::active_backend_name` 可以输出当前编译期后端，方便日志和基准记录。

因为库是 header-only，同一个程序的所有翻译单元必须使用一致的架构 / SIMD 编译选项。只在一部分翻译单元里加 `-mavx2` 这类选项，可能造成 ODR 违规。

## CMake 集成

```cmake
add_subdirectory(path/to/bitcal bitcal-build)
target_link_libraries(your_target PRIVATE bitcal)
```

也可以直接把 `include/` 加进头文件搜索路径。若要启用 AVX2 路径，消费目标自身需要带 `-mavx2` 或 `-march=native`。

## 构建和测试

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DBITCAL_BUILD_TESTS=ON -DBITCAL_BUILD_EXAMPLES=ON -DBITCAL_NATIVE_ARCH=ON
cmake --build build --config Release -j"$(nproc)"
ctest --test-dir build --output-on-failure -C Release
./build/examples/basic_usage
```

强制使用 x86-64 scalar 路径：

```bash
cmake -S . -B build-scalar -DCMAKE_BUILD_TYPE=Release \
  -DBITCAL_BUILD_TESTS=ON -DBITCAL_NATIVE_ARCH=OFF -DCMAKE_CXX_FLAGS="-mno-avx2"
cmake --build build-scalar -j"$(nproc)"
ctest --test-dir build-scalar --output-on-failure
```

基准程序用于比较 BitCal 和 `std::bitset`：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBITCAL_BUILD_BENCHMARKS=ON -DBITCAL_NATIVE_ARCH=ON
cmake --build build -j"$(nproc)"
./build/benchmarks/benchmark_compare
```

基准结果只在本地生成。解释亚纳秒级数据前先阅读 `NOTES.md`；里面也记录了有意保留的设计取舍和限制。

## 状态与许可证

实验性项目，API 不保证跨版本稳定；破坏性变更会写进 `CHANGELOG.md`。以 [MIT](LICENSE) 发布。
