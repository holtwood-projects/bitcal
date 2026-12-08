# 设计取舍与已知限制

> 跨版本稳定的设计决策与已知不修的限制。
> 已修复 bug 与版本变更见 `CHANGELOG.md`，实施过程见 git log。
> 新发现的设计取舍或已知限制追加至此；已修复的问题不在此记录。

## 设计取舍

### 视图携带运行时宽度；返回型算法取静态宽度 range

`bit_view` / `const_bit_view` 仅存 `(ptr, word_count)`，运行时宽度，服务 `*_into` 原地算法与查询算法——它们需要宽度无关的灵活性（`equals` 容忍宽度错配；外部存储的查询天然是运行时宽度）。

`bit_view` 采用与指针 / `std::span` 一致的浅 const：`const bit_view` 不冻结被引用的字存储，只读语义由 `const_bit_view` 表达。这样不会发明第三套 const 规则；`const bit_block` 仍只产生 `const_bit_view`，所有权边界的 const 语义不被绕过。

返回型算法（`bit_*` / `shift_*`）取静态宽度 word range：`bit_block` / `std::array` / C 数组 / 静态 `std::span` 经 `static_word_range` concept 统一约束，宽度从 extent 推导，可自由混用，宽度错配是编译错误。4.1.0 及更早的视图形态（手写 `<Bits>`、Release 下宽度错配 UB）已移除。

统一协议替代重载转发：`bit_block` 借 `data()` 成员满足 `std::data` 协议，与数组 / span 走同一条泛型路径。此前每个返回型算法要为拥有型单写一条转发重载（6 条纯转发样板），协议化后新增算法零额外样板；`shift` 顺带删除 `count >= 宽度` 短路特判——融合内核对任意 count 由公式天然正确，特判只优化退化输入，与内核“无需特判”的设计矛盾。

不模板化视图本身的原因不变：会使 `*_into` 失去“不关心宽度”的简洁性。静态宽度形态在不触动视图的前提下拿回编译期宽度安全，两类 API 各司其职。

### AVX2 构建下，32 字节对齐只在不会引入填充时启用

`bit_block<Bits>` 的 `sizeof` 始终等于 `word_count * 8`。AVX2 构建下仅当 `Bits >= 256` 且 `Bits % 256 == 0` 时 `alignas(32)`；此时 size 本身就是 32 的倍数，对齐不增加填充。320/384/448 等非 4 字倍数宽度使用自然对齐，分别消除 24/16/8 字节尾部填充。

AVX2 内核仍用 `_mm256_loadu_si256` / `_mm256_storeu_si256`：对齐是存储优化，不是正确性前提，算法必须对任意对齐的 `bit_view` 工作。AArch64 的 NEON 内核使用 `vld1q_u64` / `vst1q_u64`，同样不要求 16 字节对齐，因此 NEON 与 scalar 构建保持 `uint64_t` 自然对齐，不引入新的存储布局。

### AArch64 NEON 只覆盖二元位运算

AArch64 默认具备 NEON（编译器定义 `__ARM_NEON`），因此 ARM64 的 `and` / `or` / `xor` / `andnot` 每次处理 2 个 `uint64_t` 字，尾部走 scalar。查询与移位仍走 scalar。

不把查询和移位也做成 NEON：
- `is_zero` / `equals` / `popcount` 在 ≤512 位块上没有稳定 SIMD 收益，普通循环更小、更容易证明正确；
- 跨 lane 移位需要额外的拼接与进位处理，收益不足以抵消复杂度。

后端在编译期由 `BITCAL_HAS_AVX2` / `BITCAL_HAS_NEON` 固定，不做运行时探测或后端抽象。

### 查询算法统一走 scalar

`popcount` 本来就是逐字 `std::popcount` 循环；`is_zero` 和 `equals` 的 AVX2 分派已删除，统一改为逐字循环。`benchmark_compare` 覆盖全零/首字/末字、相等/首字不同/末字不同模式，避免只测首字提前返回。

4.1.0 曾为 popcount 引入 AVX2 LUT 方案（拆 nibble + `_mm256_shuffle_epi8` 查表 + `_mm256_sad_epu8` 归约），`benchmark_compare` 实测将其证伪（AVX2 + POPCNT 机器，中位数）：

| 操作 | BitCal（AVX2 LUT） | std::bitset | 比值 |
|------|--------------------|-------------|------|
| `popcount<256>` | 1.51 ns | 0.58 ns | 0.39x |
| `popcount<512>` | 1.72 ns | 1.11 ns | 0.64x |

原因：LUT 方案每 32 字节约 9~10 条指令；`popcnt` 指令每 8 字节 1 条、吞吐量 1/cycle。256/512 位（LUT 路径生效的 4~8 字块）规模下 scalar popcnt 更快，LUT 只在无 POPCNT 的机器处理宽缓冲时才有意义——本项目支持的平台上 POPCNT 已基本普及，`std::popcount` 直接映射 `popcnt` 指令。

回退后复核曾观察到 128/192 位约 0.5x 于 `std::bitset` 的“残留差距”，进一步隔离实验（绑核 + min-of-N 微基准，对照 scalar 循环 / 4 路拆分累加器 / `std::bitset`）证明该差距是测量伪影而非代码差距：干净测量下三者全部宽度持平（0.7~0.9ns）。曾尝试手工 4 路拆分累加器以隐藏 `popcnt` 延迟，干净测量与负载下均无收益，按“小巧”原则回退。

### C++20 基线与普通循环

代码只依赖 C++20（`std::span` / concept / `std::popcount`），不再使用 C++23 的 `if consteval`。

`from_words` / `copy_words_to` 与查询算法都使用普通循环：
- `constexpr` 与运行时共享同一路径，不需要 `std::is_constant_evaluated` 或 `if consteval` 分叉；
- GCC 11 即可编译，避免 ARM 服务器默认编译器过旧导致的构建阻塞；
- 固定长度循环保留给编译器优化空间；本次未单独对 `from_words` / `copy_words_to` 做微基准，优先保证简单与可移植。

### 亚纳秒基准在高负载机器上不可信

`benchmark_compare` 用“每样本多次迭代，报告 min（同时保留 median）”，并在同一轮样本内交替 BitCal 与 `std::bitset` 的测量先后，避免长时间顺序测量把负载漂移系统性归因给其中一方。交替只能降低顺序偏差，不能消除测量噪声：在负载波动的共享机器上，亚纳秒级操作（如 `popcount<128>`）的比值仍可能失真，中位数也无法剔除持续数百毫秒的尖峰。实证：`is_zero<512>` 代码未变，相邻两轮比值曾在 0.50x 与 1.16x 之间摆动。

解读/复测亚纳秒行时：绑定 CPU（`taskset -c`）并看 min-of-N（而非 median-of-samples）；或只关注 ≥10ns 量级的行。本轮 popcount LUT 证伪结论不受影响（差距为 2~3 倍且机制上 LUT 指令数更多，不依赖亚纳秒精度）。

## 已知限制（不修）

### Shift 无 SIMD 路径；仅 `bit_*` 非 constexpr

`shift_left` / `shift_right` 为融合单遍 scalar 内核（`detail::shift_left_fused` / `shift_right_fused`，读入写出、单遍完成词移+位移、无 memcpy/memset），纯 scalar 循环天然 constexpr，无运行时分派、无需 `if consteval`。已知限制为：仅 `bit_*` 非 constexpr；其分派路径保留运行时 SIMD，查询类（`popcount` / `is_zero` / `equals`）constexpr 不变。

不做 AVX2 移位的原因：跨 lane 移位需 `_mm256_permutevar8x32_epi32` + 跨 128-bit lane 进位处理，复杂度高。NEON 跨 lane 移位同样需要额外拼接，且 ≤512 位块 scalar shift 的绝对耗时足够低；`benchmark_compare` 已有计时基线可复评。
