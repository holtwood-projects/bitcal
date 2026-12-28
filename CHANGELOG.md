# 更新日志

本项目所有重要变更都将记录在此文件中。

格式基于 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.0.0/)。
版本号使用 `major.minor.patch` 形态，但实验阶段不把版本号当作兼容性承诺；
破坏性变更以对应版本小节中的显式记录为准。

---

## [未发布]

### ⚙️ CI 与工具链

- CI 的 `actions/checkout` 从 `v4` 升级到 `v5`（Node.js 24 运行时），消除 GitHub Actions 的 Node.js 20 弃用提示

## [4.6.0] - 2026-12-28

### ✨ 新增

- `bit_block<Bits>` 增加 C++20 defaulted `operator==`（`!=` 经重写候选自动可用），同宽度块可直接做值相等比较并满足 `std::regular`；`equals()` 继续服务 `bit_block` 与数组 / span 等异构存储形态的比较
- 全部公开算法统一支持 `constexpr`：`bit_and` / `bit_or` / `bit_xor` / `bit_andnot` 与四个 `*_into` 在常量求值中走 scalar 逐字循环，运行时仍走编译期选定的 AVX2 / NEON / scalar 后端
- `*_into` 输出接受可变的静态长度 `std::span` 临时对象（如 `and_into(a, b, std::span<std::uint64_t, 4>(ptr, 4))`）：span 是非拥有借用视图，写入效果仍落在外部存储；拥有型输出对象仍必须是左值，防止结果被静默丢弃

### 🐛 修复

- 二元算法与 `equals` 的宽度一致性检查从函数体 `static_assert` 提升到公开签名的 `requires` 约束；全部返回型算法（`bit_*` 与 `shift_*`）显式返回 `bit_block<static_word_count_v<...> * 64>`，泛型调用方可以用约束探测宽度错配而不触发函数体实例化硬错误
- 修正 `benchmark_compare` 控制台表格两列宽度，竖线不再错位

### ⚡ 性能

- `equals` 从首字提前退出改为无分支 XOR/OR 归约：GCC 15.1 会把提前退出循环编译成带对齐分派、修复路径与标量兜底的 early-break vectorization，而归约形态在基准覆盖宽度上于 GCC / Clang 都生成紧凑向量代码；绑核 min-of-N 中 `equals(equal/last-diff)<256>` 从 0.90 ns 降至 0.49 ns，`<512>` 从 1.79 ns 降至 1.10 ns。代价是首字不同场景失去早退，取舍证据见 `NOTES.md`
- `is_zero` 同步改为无分支 OR 归约（`acc |= data[i]`）：GCC 15.1 `-mavx2` 下从 4~8 条 `cmpq + jne` 降为无分支 `vmovdqu + (vpor) + vptest + sete`，绑核 min-of-N 中 `<256>` 从 0.57–0.66 ns 降至 0.35–0.40 ns，`<512>` 从 0.66–1.13 ns 降至 0.49 ns；`first-set` 场景失去早退，`<320>` / `<512>` 对 `std::bitset::none()` 稳定约 0.6x / 0.9x，其余场景持平至显著更快；Clang 18 `-mno-avx2` 256/320/512 位全模式亦提速 1.10x–1.44x。取舍与实证见 `NOTES.md`

### ♻️ 重构

- `*_into` 与 `copy_words_to()` 的重叠契约精确化为“允许完全重合或完全不相交，禁止部分重叠”；Debug 运行构建用 `std::less` 指针全序检查部分重叠，`shift` 内部融合内核检查任何重叠，Release 与常量求值路径不付出检查成本
- benchmark 单样本迭代数从 5000 提高到 50000：亚纳秒操作的单样本窗口从数微秒扩大到数十微秒，降低计时量化与短时噪声占比，本机完整运行仍约 0.3 秒；并补一行 `andnot_into` 原地写入基准（对比 `out = a; out &= ~b`）覆盖 `*_into` 路径
- `examples/basic_usage` 输出整理：标签对齐、十六进制定宽；新增按字分行的二进制位视图，直观展示 `shift_left(lhs, 65)` 的跨字移动与进位；补 `xor_into` 原地形态调用
- `benchmark_compare` 分区标题去掉历史残留词 `retained`（场景裁剪期的临时叫法，对读者无意义）

### 🧪 测试

- 补 `*_into` 混合存储形态的运行时覆盖：`std::array` / C 数组 / 静态 `std::span` / `bit_block` 在同一次调用里分别充当两侧输入与输出。此前 `*_into` 在运行时只用 `bit_block` 实参被调用过，「四类存储可喂给所有算法」在原地算法上只有编译期断言
- 补编译期契约断言：默认构造为全零、`bit_block` 平凡可复制且为标准布局、`std::regular` 与同类型 `==` / `!=`
- 补二元位运算的 `static_assert` 常量求值覆盖（含全部四个 `*_into`、局部数组与临时静态 `std::span` 输出及 `copy_words_to` 编译期自拷贝），并补临时借用 span 输出与同数组首尾相邻不重叠子区间的运行时断言
- 补宽度错配的负向 concept 契约断言：四个返回型二元算法、四个 `*_into` 与 `equals` 在输入或输出 128/256 位混用时都不可调用；同时断言拥有型右值输出、const 左值与只读 span 输出被拒绝，借用 span 左值 / const 左值 / 右值与可写 C 数组被接受
- 补 `test_queries_cover_vector_widths`：覆盖 256 / 512 位全零、首字最低位、末字最高位与首末字不等边界，锁定无分支归约在向量宽度上无位截断遗漏
- 修正两处移位测试注释：`count >= Bits` 与 `SIZE_MAX` 用例由融合公式自然清零，不再沿用已删除的「短路分支」说法

### 📚 文档

- README 重写为中英双语同文件并前置设计要点：用简短示例、API 简介、位布局、后端、CMake 集成、构建与基准说明替代原长参考页；公开协议、`static_word_count_v` / `mutable_static_word_range`、输出值类别、完全重合规则、`operator==` 与全 API `constexpr` 都在使用入口中可见
- NOTES 记录输出值类别与重叠契约、`std::is_constant_evaluated` 常量求值分叉、`equals` / `is_zero` 改用无分支归约的测量与反汇编证据，以及证伪 AVX2 128-bit 二级尾部与拆分 shift 内核的对照结论；删除已修复的「`bit_*` / `*_into` 非 constexpr」限制
- CHANGELOG 清理：版本历史表补 4.1.0 / 4.3.0 / 4.4.0 / 4.5.0；删除指向不存在 tag 与旧组织名 `LessUp/bitcal` 的 404 链接；统一各版本小节标题的同义写法（「新增功能」→「新增」、「错误修复」→「修复」、`⚠️` 破坏性变更 → `💥`）

### ⚙️ CI 与工具链

- dev target 启用 `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion`：告警只加在测试 / 示例 / benchmark 开发目标上，不污染 `bitcal` INTERFACE 目标
- CI 的 `Linux x64 Clang` job 增加 Debug 构型测试步骤：不新增 job，同时让 CI 实际执行重叠与越界 Debug 断言
- `.gitignore` 补视频制作插件的本地状态目录 `.v2c/` / `.video_agent/`，避免被误提交
- 删除远端残留的 `main` 分支并将 CI 触发分支收窄为 `[master]`：`main` 是一次未完成迁移的残留，仅有 CI 触发收窄一个独有提交，全部开发、tag 与默认分支始终在 `master`

## [4.5.0] - 2026-12-10

### 💥 破坏性变更

- 删除 `bit_block<Bits>::bits` 与 `bit_block<Bits>::storage_alignment` 两个无仓库内消费者的公开常量：位数可由 `word_count * 64` 推导，对齐可直接使用标准 `alignof(bit_block<Bits>)`，不再复制一份容易漂移的类型元数据
- 零长度 `std::array` / 静态 `std::span` 不再满足 `static_word_range`：库的拥有结果类型 `bit_block<Bits>` 要求 `Bits >= 64`，零宽度此前处于查询可用、返回型算法不可实例化的半支持状态
- 非 Linux 或不受支持架构现在直接在 `config.hpp` 编译报错；不再静默落到 scalar，让未验证平台看起来受支持
- `bit_block<Bits>` 的 32 字节对齐规则不再随 AVX2 后端变化：`Bits % 256 == 0` 时在 scalar / NEON / AVX2 构建中都使用 32 字节对齐，统一对象布局；256 位倍数宽度在 scalar / NEON 构建下的 `alignof` 因此由 8 变为 32
- 删除 `bitcal_benchmark` 可执行文件：它只测 `bit_and` 三个宽度，`benchmark_compare` 的 BitCal 侧已覆盖相同测量，保留两份计时入口只会增加维护面
- 删除 `benchmark_compare` 的 `--json-out` 机器可读报告：没有任何仓库内或文档化的消费者，为其服务的 report 结构体、JSON 转义与 `/proc/cpuinfo` CPU 指纹解析约占 harness 一半体量

### ✨ 新增

- `static_word_count_v<T>`：静态宽度存储协议的编译期字数入口。此前 `static_word_range` 只约束类型，却没有公开的类型级宽度提取方式，消费方在泛型代码中无法仅按协议推导 `N`；detail trait 仍保持内部实现，不作为扩展点

### 🐛 修复

- `static_word_range` 从“只检查内部 extent trait 存在”补强为同时检查 `std::data` 返回可转换为 `const std::uint64_t*`、`std::size` 返回可转换为 `std::size_t`，concept 不再只约束实现细节而忽略它宣称依赖的访问协议

### ♻️ 重构

- `get_optimal_alignment()` 从 `config.hpp` 公开命名空间删除，对齐规则内聚为 `bit_block` 的私有实现细节；对齐保持“仅不引入填充时启用 32 字节”，但后端条件被移除，消掉一类对象布局随 SIMD 编译选项变化的 ABI/ODR 放大因素
- `CMakeLists.txt` 删除未被消费的 `project()` 版本号副本（版本号单一事实源仍为 `include/bitcal/config.hpp`）与 dev target 中重复的 `cxx_std_20` 编译特性声明（已由 `bitcal` INTERFACE 传递）
- benchmark harness 删除未使用的 `<bitcal/bitcal.hpp>` 依赖与已被平台门禁覆盖的 `__linux__` 预处理分支，减少测量基础设施与库头文件的耦合
- benchmark 统计收敛为唯一样本最小值（min-of-N）：median / mean / stdev / cv / max 只被已删除的 JSON 报告消费；NOTES 记录的判读方法本来就是 min-of-N。控制台表格输出列不变（原本就只展示 min）
- `benchmark_compare` 不再经 report 结构体累积结果，改为按宽度分区边测边输出；测量场景与交替先后设计不变
- `benchmark_compare` 场景行去重：13 个计时场景原各写一份“输入 barrier + 求值 + 输出 barrier”闭包（约 10 行 × 13），收敛为 `make_binary_bench` / `make_unary_bench` 两个骨架加按输入复用的行助手，每行场景只写操作本身；测量语义与输出格式不变
- `test_public_contract_all_retained_algorithms_are_accessible` 收敛为 `test_into_alias_results_match_returning_form`：尾部纯 smoke 调用（`[[maybe_unused]]` 的查询与移位）已由编译期 static_assert 覆盖；别名对照所依赖的返回型结果本就不是 maybe_unused，命名与注释改为如实反映该用例的别名正确性价值
- `.gitignore` 删除永不匹配的 `!CMakeLists.txt` 例外行（`CMakeLists.txt` 本就不匹配 `*.cmake`）
- 删除只服务 `binary_words` 一处的 `BITCAL_FORCEINLINE` 宏层：Release 构建未留下未内联的 `binary_words` 符号，本地 AVX2 基线无回归；不再为无收益编译器 attribute 保留公开宏

### 🧪 测试

- 对齐契约测试改为后端无关：256/512/1024 位在所有后端断言 32 字节对齐，320/384/448 位断言自然对齐
- 编译期协议契约补零长度 `std::array` / 静态 `std::span` 的反向断言，以及 `static_word_count_v` 对全部受支持存储形态与 const 限定类型的字数为 4 断言
- 删除 14 个被更强覆盖严格包含的冗余用例（53 → 39）：手写单点 `bit_or` / `bit_xor` / `bit_andnot` 用例已由 256 位随机参考模型（每算子 64 例）与 128/512 位确定性矩阵覆盖；四个 `*_into` 手写用例已由别名一致性测试覆盖；`data()` / `word_count` / smoke 调用在所有存活用例中隐含覆盖；运行时栈对象对齐检查由跨宽度 `alignof` 类型级断言严格蕴含

### 📚 文档

- README 补全此前缺失的逻辑位序约定（word/bit 到全局位号的映射、`shift_left` / `shift_right` 方向、与机器字节序无关）、`bit_andnot` 的 `lhs & ~rhs` 参数序、零长度存储排除与协议封闭性说明
- README / NOTES 的对齐说明改为后端无关；编译选项一致性警示不再把 ODR 混用的后果轻描淡写成性能劣化，明确其本身即 ODR 违规
- NOTES 记录 `static_word_range` 是有意封闭的受支持类型集合，不做没有真实消费者的开放扩展点
- CHANGELOG 移除“遵循语义化版本”的空承诺：README 已明确实验阶段不保证 API 跨版本稳定，历史 minor 版本也已有破坏性变更；版本号只保留 `major.minor.patch` 形态，兼容性语义以显式变更记录为准
- `examples/basic_usage` 补一行数组直接喂给算法的演示：此前示例先把数组拷进 `bit_block` 再计算，与库“统一协议、免拷贝互操作”的核心卖点自相矛盾
- NOTES 增补 equals 伪差距调查实录：`equals` 行曾在未绑核测量中连续多轮呈现 0.3~0.5x 落后，反汇编对照证明 `bitcal::equals` 与 `std::bitset::operator==` 生成逐字节相同的 scalar 提前退出代码，绑核复测回到 ≈1.0x——“连续稳定复现”在未绑核共享机器上仍不足采信；实现不做改动

### ⚙️ CI 与工具链

- x64 AVX2 相关 job 删除冗余 `-mno-avx512f`：显式 `-mavx2` 本身不会启用 AVX512，该负向标志没有实际约束对象

## [4.4.0] - 2026-12-09

### 💥 破坏性变更

- 删除 `bit_view` / `const_bit_view` 视图层与 `bit_block::view()`：视图层即 `std::span` 本身，库不再有自定义视图类型。`*_into` 原地算法与查询算法（`equals` / `is_zero` / `popcount`）从视图形参改为与返回型算法相同的静态宽度协议——`bit_block` / `std::array` / C 数组 / 静态 `std::span` 可直接传入（如 `and_into(a, b, out)`、`popcount(block)`）
- 宽度错配全部升级为编译错误：`*_into` 三方宽度（原 Debug assert / Release UB）、`equals` 两侧宽度（原运行时返回 `false`）改由 `static_assert` 在编译期拒绝；`mutable_static_word_range` concept 排除 `std::span<const uint64_t>` 等只读存储作为 `*_into` 输出
- `equals()` 宽度不一致时返回 `false` 的运行时行为移除（编译错误取代）；外部存储以 `std::span<std::uint64_t, N>(ptr, N)`（运行时地址 + 编译期宽度）构造后参与算法

### ✨ 新增

- `bit_block::size()`：以字为单位返回字数，使 `bit_block` 满足 `std::size` 协议——`std::data` / `std::size` 是连续存储访问的孪生对，数组 / C 数组 / 静态 span 均满足 `std::size`，缺它的 `bit_block` 让消费方泛型代码无法统一推导宽度，协议只完成一半

### 🐛 修复

- `algorithms.hpp` 补齐 `<concepts>` / `<cstdint>` 直接包含：`std::convertible_to` 与 `std::uint64_t` 此前靠传递包含碰巧编译（与 4.3.0 修过的测试 support cstddef 同类）

### ♻️ 重构

- `static_word_range` concept 从 detail 提升为公开协议，并新增 `mutable_static_word_range`：它们是库的架构本体，不再是实现细节
- `binary_words` 内核循环上界编译期固定（`template <typename Op, std::size_t N>`，原始指针形参）：小宽度（如 256 位 = 单条 AVX2 向量）完全展开，内核不再接触视图类型，宽度一致性 assert 随运行时宽度层一起删除
- 查询算法（`equals` / `is_zero` / `popcount`）实现并入公开函数本体，删除 detail 层 `*_words` 包装：静态宽度下的实现只有循环本体，包装层零收益
- 返回型算法统一为单一静态宽度协议：`bit_block` 经新增 `data()` 成员满足 `std::data` 协议，与 `std::array` / C 数组 / 静态 `std::span` 走同一条泛型路径，删除 6 条拥有型转发重载与 `as_word_span` / `compose_binary_block` / `compose_shifted_block` 三层间接、`ShiftOp` lambda 路由；混合形态（如 `bit_and(block, words)`）自然可用，新增算法不再需要转发样板。未文档化的显式模板实参形态 `bit_and<256>(block, block)` 随重载删除不再可用
- `shift_left` / `shift_right` 删除 `count >= 宽度` 短路特判：融合内核对任意 count 由公式天然正确（越界项取 0），特判只优化退化输入，与内核“无需特判”的设计矛盾
- benchmark harness 删除 `bench::active_backend_name()` 纯包装（与库变量同名的零收益间接层），两处调用改用 `bitcal::active_backend_name`；`benchmark_compare` 删除 `to_block` 纯转发，直接调用 `bit_block::from_words`
- CMake 删除 `BITCAL_SIMD_FLAGS` 变量间接层，dev 目标按 `BITCAL_NATIVE_ARCH` 直接加 `-march=native`，消除变量与双重条件判断

### 🧪 测试

- 测试迁移到无视图协议：算法实参不再经 `.view()` 转换，可变写入直接走 `bit_block::data()`；`test_equals_returns_false_for_mismatched_view_lengths` 删除（行为已成为编译错误），`test_bit_view_constness_is_shallow` 删除（类型不存在）；补 `mutable_static_word_range` 正反向、const 限定类型正反向与 `std::size` 协议一致性的编译期契约断言
- 静态宽度协议契约断言补 `bit_block` 正向参与；`test_block_overload_matches_span_form` / `test_bit_block_overload_runtime` 更名去“重载”表述，并补拥有型与数组混合形态的值等价覆盖

### 📚 文档

- README 公开模型重写为「一个拥有类型 + 一个存储协议 concept + 自由算法」三层，删除 `bit_view` / `const_bit_view` 全部说明与视图 const 语义段；契约说明改为全算法宽度错配一律编译错误；NOTES 设计取舍重写为「全库宽度安全编译期化」，记录视图层删除的审计依据
- README 调用形态从“两套重载”改写为统一静态宽度协议（任意静态宽度 word 存储可自由混用），成员表补 `block.data()`

## [4.3.0] - 2026-12-08

### 💥 破坏性变更

- 对齐规则精确化：AVX2 构建下 `bit_block<Bits>` 仅当 `Bits >= 256` 且 `Bits % 256 == 0` 时启用 32 字节对齐，`sizeof` 始终等于 `word_count * 8`；320/384/448 等宽度改回自然对齐（例如 320 位由 64 字节降至 40 字节），不再为未使用的对齐填充付出代价
- `bit_view::data()` 收敛为浅 const 单一重载：与指针 / `std::span` 一致，`const bit_view` 不冻结被引用字存储；只读语义继续由 `const_bit_view` 表达，删除深 const 重载造成的第三套 const 规则

### ✨ 新增

- 新增 AArch64 NEON 后端：`and` / `or` / `xor` / `andnot` 在 ARM64 上每次处理 2 个 `uint64_t` 字，尾部回退 scalar；查询与移位保持 scalar
- `config.hpp` 新增 `BITCAL_ARCH_ARM64` / `BITCAL_HAS_NEON`，`active_backend_name` 在 ARM64 上返回 `"neon"`；仍为编译期固定后端，无运行时选择

### ♻️ 重构

- 语言基线从 C++23 降到 C++20：代码只依赖 `std::span` / concept / `std::popcount`，避免 ARM 服务器默认 GCC 11 因 C++23 特性不足而无法构建
- 删除 `if consteval`：`from_words` / `copy_words_to` 与查询算法改为固定长度逐 word 循环，`constexpr` 与运行时共享同一路径；`bit_block.hpp` 删除 `<cstring>` 与 memcpy/memmove 分派
- 删除 `is_zero` / `equals` 的 AVX2 查询分派，统一走逐 word scalar 循环；`NOTES.md` 已记录其无稳定 SIMD 收益
- `algorithms.hpp` 删除引用 AVX2 intrinsics 的 generic lambda 与 `std::forward` 转发，改为 `and_op` / `or_op` / `xor_op` / `andnot_op` 四个小结构体；`word_ops.hpp` 只保留一个 `binary_words<Op>` 分派
- include 依赖修正：`bit_view.hpp` 移除未使用的 `config.hpp`，`bit_block.hpp` 直接包含 `config.hpp`，`algorithms.hpp` 直接包含 `<array>` / `<iterator>`，`detail/word_ops.hpp` 直接包含所需标准头
- 非 GCC / Clang 编译器下 `BITCAL_FORCEINLINE` 由静默降级为普通 `inline` 改为 `#error`：平台承诺仅为 GCC / Clang，不再保留未经验证的降级分支
- benchmark 与测试 support 头文件补齐 `<cstddef>`，消除对标准库传递包含的依赖，保持 `std::size_t` 使用自包含

### 🐛 修复

- benchmark 计时从 `high_resolution_clock` 改为 `steady_clock`：libstdc++ 中前者是 `system_clock` 的别名（非单调，受 NTP 调整影响），与 `NOTES.md` 记录的亚纳秒测量伪影教训一致
- `static_word_range` 排除动态 `std::span` extent，避免将 `std::dynamic_extent` 误当作静态 word 数参与返回型算法模板实例化
- benchmark CPU 指纹补 ARM64 回退：`/proc/cpuinfo` 无 `model name` 时依次读取 `Hardware` / `CPU part`
- `benchmark_compare` 的 `equals` 改用两个独立对象、`is_zero` 改用确定性非零数据，补全全零/首字/末字、相等/首字不同/末字不同模式与 320 位宽度；`shift` 改用运行时 count，避免常量折叠成专用路径；同时加宽操作名列，修复长操作名导致的表格错位
- `benchmark_compare` 的成对测量改为在同一轮样本内交替 BitCal / `std::bitset` 的测量先后，降低机器负载漂移造成的顺序偏差；测量剖面集中到 benchmark harness 单一事实源，样本数从 25 调整为 26，保证两侧先测次数相同；表格比值列从模糊的 `Ratio` 改为 `std/BitCal`，明确 `> 1` 表示 BitCal 更快

### 🧪 测试

- 测试入口在没有任何自注册用例时显式失败；补 C 数组、静态 `std::span` 与动态 `std::span` 约束的编译期/运行时回归覆盖
- 新增 `active_backend_name` 与 `BITCAL_HAS_AVX2` / `BITCAL_HAS_NEON` 一致性测试
- 更新查询与对齐测试注释，移除对 AVX2 专用路径和 `if consteval` 的过时描述
- 补 320/384 位二元运算与查询的随机/确定性覆盖：分别覆盖 5 字块与 6 字块，在 AVX2 / NEON / scalar 各自的分派与尾部上验证；同时补 `*_into` 的 `out == lhs` / `out == rhs` 别名
- 补 `sizeof` 静态断言（256/320/384/448/512/1024）与字面 `alignof` 断言，替换原先 `alignof == get_optimal_alignment` 的同义反复测试
- 测试参考模型 `reference_popcount` 显式转换 `std::popcount` 的返回值，消除严格编译器警告下的 sign-conversion 噪音
- 新增 `bit_view` 浅 const 契约的编译期类型断言与运行时写入回归测试

### ⚙️ CI 与工具链

- CI 新增 `ubuntu-24.04-arm` GCC build/test job，覆盖 AArch64 NEON 路径；x64 scalar job 的 `-mno-avx2` 保留为 x86 专用
- `.clang-format` Standard 从 `Latest` 改为 `c++20`；`.clangd` 的显式 `-std=c++23` 同步为 `-std=c++20`
- `.clang-tidy` 排除 clang-tidy 21 新增的 `portability-avoid-pragma-once`：项目头文件统一使用 `#pragma once`，不改用 include guard
- CI paths 过滤补 `NOTES.md`：README / CHANGELOG 均触发 CI，文档真相三者待遇应一致
- `AGENTS.md`「已验证本地命令」补 ASan + UBSan 本地构建命令（§4.3 的 sanitizer 政策此前无对应可复现命令）
- x64 GCC / Clang build job 与 clang-tidy job 改用显式 `-mavx2 -mno-avx512f`，不再依赖 `-march=native` 的 runner CPU；ARM64 job 保持默认 NEON
- AGENTS.md 的 sanitizer 命令在 x86-64 显式 `-mno-avx2`，AArch64 强制 scalar 则用 `-mgeneral-regs-only`
- clang-format / clang-tidy job 固定 LLVM 18，并移除未使用的 `clang-tools` 安装，避免 `ubuntu-latest` 默认 LLVM 版本漂移导致格式化与静态检查结果不可复现

### 📚 文档

- README 平台与后端说明改为 Linux x86-64 / AArch64，补充 NEON 路径、自然对齐、查询 scalar 与 ARM64 CPU 指纹说明
- AGENTS.md 平台与实现约束同步为 C++20、`scalar` / `avx2` / `neon`，CI 说明补 ARM64 job
- NOTES.md 新增 AArch64 NEON 取舍、C++20 普通循环设计，并把查询算法统一为 scalar 的口径写实
- README 后端小节补编译选项一致性警示：同一程序所有翻译单元必须以一致的架构与 SIMD 编译选项构建，混用会因 inline 内核定义不一致构成 ODR 违规，链接器任意保留一版造成无声性能劣化
- 对齐与 API 口径修正：README / NOTES 明确 `sizeof` 始终等于 payload，AVX2 仅在 `Bits >= 256` 且为 256 位倍数时启用 32 字节对齐；`BITCAL_NATIVE_ARCH=OFF` 不保证关闭 AVX2；“CTAD 推导”改为“函数模板实参推导”；README 算法表补 `constexpr` 标注
- README 补 CMake 源码集成方式、核心类型常用成员表、`bit_view` 浅 const 语义、`active_backend_name` 契约、`std/BitCal` 基准比值含义与 `--json-out` 用法；NOTES 同步浅 const 设计依据、交替测量的边界与亚纳秒测量限制
- README 状态段从「不保证 API 跨大版本稳定」修正为「不保证 API 跨版本稳定」：4.1.0 / 4.2.0 已在 minor 版本内携带破坏性变更，原表述与实际版本实践不符

## [4.2.0] - 2026-08-20

### 💥 破坏性变更

- 平台支持收敛为 Linux x86-64（GCC / Clang）：移除 `config.hpp` 中 `_MSC_VER` / `_M_X64` 预处理分支与 `CMakeLists.txt` 中 MSVC `/arch:AVX2` 分支（CI 从未覆盖 Windows，benchmark harness 依赖 GCC/Clang 内联汇编与 `__VERSION__`，MSVC 路径为未经测试的死代码）
- `bit_block::from_words()` 与 `copy_words_to()` 参数从动态 `std::span<const std::uint64_t>` 改为静态 `std::span<const std::uint64_t, word_count>`：从 `std::array` 构造的调用获得编译期宽度保证；手动 `(ptr, count)` 构造仍可行但退化为 precondition UB（原 `assert` 保护移除）
- `BITCAL_BUILD_TESTS` / `BITCAL_BUILD_EXAMPLES` 默认值改为“仅顶层项目 ON”：以 `add_subdirectory` / FetchContent 集成 BitCal 的下游项目不再默认构建测试/示例（此前默认 ON 会污染下游目标空间）
- 返回型算法（`bit_*` / `shift_*`）视图形态从 `const_bit_view` 改为静态宽度 word range（`std::span<const uint64_t, N>` / `std::array` / C 数组，`static_word_range` concept 约束）：宽度从 extent 推导（无需手写 `<Bits>`），宽度错配从 Release UB 降级为编译错误；原 `bit_and<256>(view, view)` 形态移除

### ✨ 新增

- `bit_block` 增加 `words()` 访问器（静态 span，与 `from_words` / `copy_words_to` 对称），作为返回型算法静态宽度形态的入口

### 📚 文档

- `NOTES.md` 已知限制「变换类算法整体非 constexpr」缩窄为「仅 `bit_*` 非 constexpr」（`shift_*` 随融合内核化成为 constexpr；「不做 AVX2 shift」的跨 lane 复杂度理由保留）
- 版本历史表删除"状态"列（全标"✅ 稳定"与 README"实验性"定位矛盾）
- 4.0.0 亮点段移除已退役的"vNext"命名
- README 核心类型表补 512 宽度示例（测试与基准已覆盖）
- AGENTS.md 补充平台约束（§1）、注释原则（§4.4）、禁止事项（§8），修正 `cmake/` 过时引用
- `config.hpp` 对齐注释澄清：32 字节对齐是 `bit_block` 自身存储的保证，AVX2 分派路径用 unaligned `loadu`/`storeu`，对齐非正确性前提（原注释"AVX2 dispatch path loads/stores `__m256i`"暗示需 32 字节对齐，与实现不符）
- 审核文档收敛：`findings.md` / `progress.md` / `task_plan.md` 收敛为根 `NOTES.md`，只留跨版本的设计取舍与已知限制；过程性产物不再入库（已修复 bug 靠 CHANGELOG，实施过程靠 git log）；`AGENTS.md` §2.1 加 `NOTES.md` 指向
- `README.md` 后端段对齐措辞澄清：32 字节对齐是存储保证、非 `__m256i` 路径的正确性前提（与 NOTES/config.hpp 口径统一）
- `README.md` 契约说明补别名契约：`*_into` 内核逐字独立，`out` 可别名 `lhs` / `rhs`（含同一视图）；`copy_words_to` 支持自拷贝
- `NOTES.md` 新增「popcount 走 scalar 路径」设计取舍（含实测数据与原因）；已知限制澄清变换类算法（`bit_*` / `shift_*`）整体非 constexpr；`AGENTS.md` §4.3 同步 CI benchmark 编译覆盖
- `NOTES.md` 新增「亚纳秒基准在高负载机器上不可信」已知限制：记录 median-of-samples + 先测 BitCal 的顺序在负载波动下的系统性失真（含 `is_zero<512>` 摆动实证）与绑核 + min-of-N 复测方法；「popcount 走 scalar 路径」条目同步修正“残留差距”为测量伪影（绑核隔离实验证伪，4 路拆分累加器尝试无收益已回退）
- `README.md` 调用形态与契约说明重写为静态宽度形态；`NOTES.md` 视图宽度条目重写为「视图携带运行时宽度；返回型算法取静态宽度 range」
- 源码注释统一为中文：`config.hpp` / `word_ops.hpp` / `bit_block.hpp` / `bit_view.hpp` / `algorithms.hpp` / `test_bitcal.cpp` / `reference_model.hpp` / `basic_usage.cpp` / `benchmark_bitcal.cpp` 的英文注释全部译中文（技术术语与标识符如 `AVX2`、`loadu`/`storeu`、`if consteval` 保留），遵循 AGENTS.md §4.4「注释只写 why」，与 README/NOTES 中文口径统一

### ⚒️ 工程化收敛

- CI 新增 Clang build/test job（`CC=clang CXX=clang++`），与 GCC job 并行；AGENTS.md §4.3 同步修订为"format-check + GCC/Clang 两个 build/test job"
- `benchmark_bitcal.cpp` 防优化从 `volatile` 改为 `bitcal::bench::do_not_optimize`（asm barrier），消除不必要的内存写回对微基准测量的扭曲
- `.clang-format` Standard 从 `c++17` 改为 `Latest`（原值与 C++23 基线矛盾）
- `benchmarks/CMakeLists.txt` 删除冗余 `cmake_minimum_required`（子目录无需重复声明）
- 删除 benchmark 文件的 Doxygen `@file`/`@brief` 头（项目无 Doxygen 工具链）
- 删除 `examples/basic_usage.cpp` 与 `benchmarks/benchmark_compare.cpp` 中静态 span 改造后遗留的未使用 `#include <span>`（`from_words` 改为接收 `std::array` 隐式转换，调用方不再显式使用 span）
- CI 新增 scalar build/test job（`-mno-avx2` + `BITCAL_NATIVE_ARCH=OFF`），覆盖 `BITCAL_HAS_AVX2 == 0` 分支；此前 CI 两个 job 均走 AVX2 路径，scalar 分支从未被编译和测试
- `README.md` 与 `AGENTS.md` §4.3 scalar 路径描述同步（"本地手动执行，不进 CI" -> "已进 CI"；sanitizer 验证仍为本地手动）
- `benchmark_bitcal.cpp` 计时收敛到 `bitcal::bench::measure_ns`（删除自研 `SimpleTimer` / `run_benchmark`）：基线基准与对比基准统一为同一测量方法（warmup + 25 样本中位数/CV），两组可执行文件数字可直接互比
- CI GCC job 开启 `BITCAL_BUILD_BENCHMARKS=ON`（仅编译覆盖、不运行）：此前 benchmarks 不在任何 CI job 编译，代码可能静默腐烂
- `benchmark_compare` / `benchmark_bitcal` 报告主列从 median 改为 min：负载尖峰只会向上污染测量，min 是稳健下界（实证见 NOTES「亚纳秒基准在高负载机器上不可信」）
- clang-tidy 进 CI：新增根 `.clang-tidy`（Checks / `WarningsAsErrors: '*'` / 命名规则的唯一事实源，clangd 自动拾取，删除 `.clangd` 内联 `ClangTidy.Add` 块），新增 CI clang-tidy job（apt 装 `clang-tidy`+`clang-tools` → cmake 导出 compile_commands → `run-clang-tidy --warnings-as-errors='*'`），4 个 TU 零诊断
- `CMakeLists.txt` 开启 `CMAKE_EXPORT_COMPILE_COMMANDS`：clangd 的 `CompilationDatabase: build` 开箱即用（INTERFACE-only 库无副作用）
- `benchmark_compare` / `benchmark_bitcal` 被测 lambda 输入侧也加 `do_not_optimize`：此前只 pin 输出，输入可能被常量传播或提升为循环不变式；输入+输出双侧 pin 消除测量扭曲，且 BitCal 与 std::bitset 两侧对称保证对比公平

### ♻️ 重构

- `shift_left` / `shift_right` 改为单遍融合内核（`detail::shift_left_fused` / `shift_right_fused`，分离读写、单遍完成词移+位移、无串行 carry 依赖链），`compose_shifted_block` 删除预拷贝循环；`shift_left` / `shift_right` 整体 constexpr；`word_ops.hpp` 删除不再使用的 `<cstring>`
- `algorithms.hpp` 二元运算的 AVX2/scalar lambda 对提取为 `detail::and_ops` / `or_ops` / `xor_ops` / `andnot_ops`（`static constexpr` 成员），`*_into` 与 `bit_*<Bits>` 共享同一定义，消除 8 处重复（特别是 `andnot` 的 `_mm256_andnot_si256(b, a)` 参数反转只写一次）
- `algorithms.hpp` 注释精简：删除编译器优化细节（死存储消除）和与 README 重复的 CTAD 说明
- 删除冗余测试 `test_public_contract_core_types_accessible_through_umbrella`，其断言并入 `test_block_view_smoke`（含 `const_bit_view` 运行时路径）
- `benchmark_compare.cpp` 提取 `append_row` helper，消除 9 处重复的 row 构造模式
- `CMakeLists.txt` 删除 MSVC `/arch:AVX2` 死分支与仅服务该分支的 `include(CheckCXXCompilerFlag)`，`BITCAL_SIMD_FLAGS` 简化为 `-march=native`（平台收敛收尾）
- `popcount` 回退逐字 `std::popcount` 循环，删除 AVX2 LUT 路径（详见 ⚡ 性能）；`popcount_words` 不再需要 `if consteval` 分叉（纯 scalar 循环天然 constexpr）
- 修正 `test_block_storage_alignment` 过时注释（"alignment for __m256i load/store" → 存储保证、非正确性前提）
- 删除 `tests/support/random_cases.hpp` 遗留的未使用 `#include <span>`（此前同类遗留仅清理了 examples/benchmarks）
- `compose_binary_block` / `compose_shifted_block` 删除运行时宽度 assert（span 静态 extent 已在编译期保证）；测试与基准迁移至 block / span 形态

### ⚡ 性能

- `popcount` 删除 AVX2 LUT 路径（`popcount_bytes_avx2` + `_mm256_sad_epu8`），回退逐字 `std::popcount`：`benchmark_compare` 实测（AVX2 + POPCNT 机器）LUT 路径在其生效的 256/512 位块上慢于 scalar popcnt（`popcount<256>` 1.51 ns vs 0.58 ns、`popcount<512>` 1.72 ns vs 1.11 ns），4.1.0「AVX2 加速 popcount」声明被项目自身基准证伪（取舍记录见 `NOTES.md`）；`is_zero` / `equals` AVX2 分派保留（实测 ≤512 位与 scalar 持平），措辞不再称“加速”

### 🧪 测试

- 补 shift 的 constexpr 编译期断言（`static_assert(test_shifts_remain_constexpr())`，覆盖 count=64/65/256）+ 128 位词内位移极端（count=1/63）与纯词移（count=64）确定性用例 + 512 位随机对照（此前 shift 确定性用例与随机对照最大只到 256 位）
- 补 `equals` 的 AVX2 路径回归覆盖：256/512 位确定性用例（块内部分相等、跨 vec 块不等）+ 256 位随机对照参考模型。此前 `equals` 的"不等 -> 提前返回"分支仅在 ≤192 位（走 scalar 尾部）或自比（恒真）下被覆盖，AVX2 路径（≥4 字）无断言保护
- 补 `shift_left` / `shift_right` 的 256 位随机对照测试：随机 count ∈ [0, Bits] 对照逐 bit 参考模型，覆盖此前手工用例未碰的中间 shift 值
- 测试自动注册：引入 `BITCAL_TEST_CASE(name)` 宏（前置声明 + 静态注册器 + 函数定义，零动态分配、函数局部静态头规避 SIOF），`main()` 从约 95 行手动 `run_case` 注册缩为一行 `run_all_registered(g_counters)`，49 个用例全自发现——新增用例无需再触碰 `main()`，杜绝漏注册

## [4.1.0] - 2026-07-20

### 💥 破坏性变更

- 工程化定位收敛为"业余练习库"：移除分发库基础设施（install/export/LTO/hardening/cmake config 包），不再保留预编译二进制分发姿态
- 移除 `README.en.md` 双轨镜像（AGENTS.md §5 已声明不保留 Markdown 双轨）
- 后端契约收敛为 `scalar` 与 `avx2`；移除 `sse2` / `avx512` 的保留公开承诺
- 从活动主流程移除 OpenSpec-first 资产（`openspec/`、opsx 命令集）
- 移除 `backend_kind` enum 与 `default_backend()`（不存在运行时选择）；替换为编译期 `active_backend_name` 字符串常量
- `shift_left<Bits>()` / `shift_right<Bits>()` 的 count 参数从 `int` 改为 `size_t`（负数不再静默视为零移位）
- 删除 `vcpkg.json`（声明 google-benchmark 但 benchmark harness 自研 `std::chrono`，`install-features` 为死配置）

### ⚒️ 工程化收敛

- `CMakeLists.txt` 从 ~140 行收敛到 ~55 行：删 `install(EXPORT ...)`、`bitcal-config.cmake.in`、`cmake/` 目录、`BITCAL_ENABLE_LTO` + `check_ipo_supported`、`BITCAL_ENABLE_HARDENING` + 6 个 hardening flag、版本号正则解析、`GNUInstallDirs` / `CMakePackageConfigHelpers`
- `project()` 版本改为独立硬编码（仅 CMake 元数据；代码版本号单一事实源仍是 `include/bitcal/config.hpp`）
- `benchmarks/CMakeLists.txt` 删 git commit 探测、`BITCAL_BUILD_TYPE` 宏、`find_package(benchmark)` 与 `BITCAL_HAS_GBENCH` 宏（vcpkg.json 已删，永远找不到，benchmark_harness 自研 `std::chrono`）
- `benchmarks/benchmark_bitcal.cpp` 删 `#ifdef BITCAL_HAS_GBENCH` 双轨分支（死代码）

### ✨ 新增

- 返回型算法（`bit_and` / `bit_or` / `bit_xor` / `bit_andnot` / `shift_left` / `shift_right`）新增 `bit_block<Bits>` 重载，CTAD 推导 `Bits`：`bit_and(a, b)` 替代 `bit_and<256>(a.view(), b.view())`。原地算法与查询算法不受影响（视图转换已自动生效）

### 🐛 修复

- `get_optimal_alignment<Bits>()` 增加 `BITCAL_HAS_AVX2` 条件：仅在 `Bits >= 256 && BITCAL_HAS_AVX2` 时返回 32 字节对齐。此前 scalar build 下 `bit_block<256>` 也强制 32 字节对齐，与"scalar 路径用自然对齐以避免死零初始化存储"的注释自相矛盾
- `detail::shift_left_array` 反向循环改用 `i < N` 守护（与 `shift_right_array` 一致）：消除 `word_shift == 0` 时 `size_t` 下溢导致死循环的潜在隐患

### ♻️ 重构

- 公开 in-place 位运算 API 补齐：`or_into()`、`xor_into()`、`andnot_into()`（与 `and_into()` 并列）
- 删除死 SIMD 与宏层：`avx_ops.hpp`、`avx512_ops.hpp`、`sse_ops.hpp`、`neon_ops.hpp`、`scalar_ops.hpp`、`backend_ops.def`、`detail/backend.hpp`
- `*_into` 与 `bit_*` 二元算法统一为经 `binary_words` 的单一分派路径
- 移位 `count >= Bits` 时短路返回零 block（不再先 copy 再清零）
- scalar 辅助函数移除 `BITCAL_FORCEINLINE`（仅 AVX2 分派路径保留）
- 测试收敛为单套 `test_bitcal`，删除 `test_bitcal_detail`
- `bit_view` 解耦为独立类，存 `uint64_t*` 并提供 `operator const_bit_view()` 隐式转换；移除原继承基类 + `const_cast` 恢复可变性的微妙写法
- `popcount` / `is_zero` / `equals` 走 AVX2 分派（运行时），`if consteval` 保留 scalar constexpr 路径
- `detail/scalar_impl.hpp` 与 `detail/x64_dispatch.hpp` 合并入 `detail/word_ops.hpp`，detail 层从三文件收敛为单文件
- 全量 `clang-format` 应用于 `include/`、`tests/`、`examples/`、`benchmarks/`，CI 增加 `clang-format --dry-run --Werror` 步骤

### ⚡ 性能

- AVX2 加速 `popcount`（LUT + `_mm256_sad_epu8`）、`is_zero`（`_mm256_testz_si256`）、`equals`（`_mm256_cmpeq_epi64` + `_mm256_testc_si256`），>= 4 字块走 SIMD + scalar 尾部回退

### 🧪 测试

- 新增 CTAD `bit_block` 重载测试：编译期 `static_assert`（6 个算法返回类型 + 视图形态与 CTAD 形态值等价）+ 运行时值验证（`bit_and` / `bit_or` / `bit_xor` / `bit_andnot` / `shift_left(64)` / `shift_right(64)` 各字结果）
- 新增 `bit_or` / `bit_xor` / `bit_andnot` 的 128 位确定性测试矩阵
- 新增 `shift_left(0)` / `shift_right(0)` 空操作回归测试
- 新增 shift 边界用例：`shift(Bits-1)` 单 bit 保留、`shift(Bits+1)` 超宽短路、`shift(SIZE_MAX)` 极端 count
- 新增 `popcount` / `is_zero` / `equals` 的 constexpr `static_assert` 覆盖
- `test_vnext_block_storage_alignment` 断言条件从 `BITCAL_ARCH_X86` 改为 `BITCAL_HAS_AVX2`，与 `get_optimal_alignment` 新逻辑一致

### ⚙️ 构建

- `BITCAL_ARCH_X86` 排除 32 位 x86（`__i386__` / `_M_IX86`）；项目为 x86-64-first
- `<immintrin.h>` 仅在 `BITCAL_HAS_AVX2` 时引入（非 AVX2 TU 编译更快）
- 不再跟踪 `benchmarks/results/`（加入 `.gitignore`）；结果本地重新生成
- 移除 `changelog/` fragment 目录（唯一事实源为根 `CHANGELOG.md`）
- 清理 `.gitignore`：删除 `build_arm64/`、`node_modules/`、`_site/`、`_book/`（honkit 已删）、`.windsurf/`、`_bmad/`、`_bmad-output/`、`.omc/`（AI 工具残留）

### ⚙️ CI 与工具链

- CI 矩阵收敛：删 scalar matrix job（`-mno-avx2` + `BITCAL_NATIVE_ARCH=OFF`）、删 sanitizer-test job（ASan + UBSan）。scalar 路径与 sanitizer 验证改为本地手动执行
- CI 保留最小可信路径：`format-check` + 单 `build-and-test` job（avx2 Release）
- CI 触发路径移除 `cmake/**` 与 `README.en.md` 引用
- CI 矩阵降到最小保留集，并移除 `openspec/**` 触发
- CI 增加 `clang-format` dry-run 检查 job
- CI 触发路径列表移除 `vcpkg.json`，新增 `.clang-format`

### 📚 文档

- README 收敛：删英文 README 链接、删"vNext 活动重设计"措辞（v4.0.0 已发布）、删迁移说明段、补"实验性业余练习库 + 源码集成分发模型 + scalar 本地手动验证 + 无 google-benchmark 依赖"说明
- README 补"宽度约束说明"：明示 `Bits % 64 == 0` 是硬约束，仅服务 64 倍数宽度场景，不覆盖任意位宽需求（Curve25519 / Bloom / 位图索引）
- README quick start 改用 CTAD 形态（`bit_and(a, b)`），补"调用形态"段说明视图形态与拥有型形态的差异
- AGENTS.md §4.3 工程化约束补全：显式声明"不引入 install/export/LTO/hardening/cmake config 包"与"scalar + sanitizer 本地手动验证，不进 CI 矩阵"
- README 后端与 API 描述改为与实现一致
- README 增加 scalar build 命令、契约说明（`equals` 容忍宽度不一致，其他算法 Release 下宽度不一致为 UB）、benchmark_compare 用途说明
- 重写项目治理文档（`AGENTS.md`）为轻流程策略
- 删除低价值白皮书附加资产（`design-evolution` 页面、`docs/diagrams/`）
- 删除 VitePress 文档站点（`docs/` 全部）、`PRODUCT.md`、`CONTRIBUTING.md`、issue/PR 模板、`release.yml` / `docs-pages.yml` CI、`CLAUDE.md` / copilot 指令（并入 `AGENTS.md`）
- README / CHANGELOG 单语化（中文为准），删除 `.zh-CN` 镜像

## [4.0.0] - 2026-05-15

### 🚀 亮点

本版本基于 C++23 完成全新三层架构重设计：

1. **拥有型存储** 通过 `bit_block<Bits>`
2. **非拥有型访问** 通过 `bit_view` / `const_bit_view`
3. **自由算法** 如 `bit_and<Bits>()` 和 `and_into()`

### 💥 破坏性变更

- **语言基线升级至 C++23**（从 C++17）
- **新公开模型**：`bit_block` + `bit_view` + 自由算法替代旧的 `bitarray` 中心模型
- **无兼容层**：旧 `bitarray` API 不再保留
- **平台重心**：x86-64 现为首要优化目标

### ✨ 新增

- `bit_block<Bits>` — 拥有型定宽存储，x86-64 上保证 32 字节对齐
- `bit_view` / `const_bit_view` — 用于外部存储的非拥有型字视图
- 自由算法：`bit_and<Bits>()`、`bit_into()`、`is_zero()`、`popcount()`
- `and_into()` 内核的 AVX2 快速路径
- 基于 span 的字导入/导出辅助函数

### 🔧 内部架构

```
bitcal/bitcal.hpp          # 唯一稳定公开入口
├── bit_block.hpp          # 拥有型存储
├── bit_view.hpp           # 非拥有型视图
├── algorithms.hpp         # 公开自由算法
└── detail/
    └── word_ops.hpp       # scalar 内核 + x86-64 分派 + 视图层字操作
```

### 📊 性能基线

本版本建立 x86-64 benchmark 基线（结果本地生成、不入库，运行 `benchmarks/` 可执行文件复现）；ARM 路径暂无 benchmark。


## [3.0.0] - 2026-05-08

### 💥 破坏性变更

- 从受支持的公开 API 表面移除了 `bitcal::ops` 命名空间
- 移除了公开 traits：`is_bitarray`、`is_bitarray_v`、`bitarray_traits`
- 移除了公开契约中的显式 `bit64` 转换便捷入口
- 文档已收敛为仅描述保留的 `bitarray` 公开 API

### 🔁 迁移说明

- 将 `bitcal::ops` 调用替换为 `bitarray` 成员函数，例如 `popcount()`、`count_leading_zeros()`、`count_trailing_zeros()`、`andnot()`、`reverse()`
- 对已有 `uint64_t` 缓冲区使用 `set_word()` 赋值，使用 `word()` / `operator[]` 做只读提取
- 删除对已移除公开 traits 的依赖，直接使用文档化的类型别名或模板参数

### 📦 打包

- 仓库安装示例与徽章已统一固定到 `v3.0.0`
- `vcpkg.json` 包版本已更新为 `3.0.0`


## [2.1.0] - 2026-04-16

### 🚀 亮点

- **新增：** 全 SIMD 后端原生 ANDNOT 运算
- **性能：** `is_zero()` 提速最高 2.3×，`~` 提速 1.7×，`reverse()` 提速 1.4×
- **测试：** bit1024 完整测试覆盖
- **基础设施：** ARM32 CI 支持，CMake 标志自动检测

### ✨ 新增

- **ANDNOT 运算** — 使用原生 SIMD 指令的 `bitarray::andnot(mask)`
  - SSE: `_mm_andnot_si128`
  - AVX: `_mm256_andnot_si256`
  - NEON: `vbicq_u64`
- **统一二元运算分派** — `dispatch_binop<Op>` 模板，减少约 40% 代码重复
- **bit1024 单元测试** — 1024 位运算的完整测试覆盖
- **基准测试目录** — 基于 Google Benchmark 的性能测试套件

### ⚡ 性能提升

| 优化项 | v2.0 | v2.1 | 提升 |
|--------|------|------|------|
| `operator~` | 标量回退 | SIMD 非运算 | **1.7×** (256 位) |
| `is_zero()` | 多指令 | 单指令 | **2.3×** (256 位) |
| `clear()` | 循环实现 | `std::memset` | **1.9×** (1024 位) |
| `reverse()` | 使用临时数组 | 原地操作 | **1.4×** (256 位) |

### 🐛 修复

| 问题 | 平台 | 解决方案 |
|------|------|---------|
| MSVC SSE2 检测 | Windows | 添加 `_M_X64` 检查 + `<intrin.h>` |
| NEON NOT 运算 | ARM | `vmvnq_u64` → `veorq_u64`（兼容性） |
| NEON 变位移 | ARM | `vshlq_n_u64` → `vshlq_u64`（运行时支持） |
| SSE 256 位位移进位 | x86 | 修复 4 字进位链 |
| AVX 256/512 位位移 | x86 | 修复跨通道进位传播 |
| 包含顺序 | 所有 | 内部函数必须在命名空间外 |

### 🏗️ 基础设施

- 添加 ARM32 交叉编译 CI 作业
- CMake 自动检测 SIMD 编译器标志

---

## [2.0.0] - 2026-01-08

### 🔄 完全重写

这是一次从面向对象继承设计到现代 C++17 模板设计的**完全架构重构**。

### 🏗️ 架构变更

| 方面 | v1.x | v2.0 |
|------|------|------|
| 设计模式 | 继承 + 虚函数 | 模板 + `if constexpr` |
| 分派方式 | 运行时 | 编译期 |
| 依赖项 | 外部（spdlog） | 无（纯头文件） |
| API 风格 | 单例模式 | 值类型 + 运算符 |

### ✨ 新增

- **纯头文件设计** — 零编译依赖
- **编译期 SIMD 选择** — 通过 `if constexpr` 自动选择后端
- **完整 ARM NEON 支持** — ARM 上的 128/256/512 位运算
- **运算符重载** — `&`, `|`, `^`, `~`, `<<`, `>>`
- **位计数** — `popcount()`, `count_leading_zeros()`, `count_trailing_zeros()`
- **位操作** — `get_bit()`, `set_bit()`, `flip_bit()`, `is_zero()`, `clear()`, `reverse()`
- **类型别名** — `bit64`, `bit128`, `bit256`, `bit512`, `bit1024`
- **底层 API** — 面向原始指针操作的 `ops` 命名空间

### 📊 性能对比

| 平台 | 运算 | 标量 | SIMD | 加速比 |
|------|------|------|------|--------|
| x86 AVX2 | 与运算-256 | 12.3 ns | 2.1 ns | **5.9×** |
| x86 AVX2 | 异或运算-512 | 24.8 ns | 4.3 ns | **5.8×** |
| ARM NEON | 与运算-128 | 8.4 ns | 3.2 ns | **2.6×** |

### ❌ 移除项

- 虚函数开销
- 单例模式
- 运行时类型检查
- 外部依赖（spdlog）

### ✅ 平台支持

- Linux (x86-64, ARM64, ARM32)
- Windows (x86-64, MSVC 2017+)
- macOS (x86-64, ARM64 Apple Silicon)

### ⚠️ 迁移说明

v1.x **不再维护**。用户应迁移到 v2.x。

---

## [1.x] - 旧版

基于继承和虚函数的原始实现。

**状态**：不再维护。用户应迁移到 v2.x。

---

## 版本历史

| 版本 | 日期 | 亮点 |
|------|------|------|
| v4.6.0 | 2026-12-28 | 全 API `constexpr`、`requires` 宽度约束、借用 span 输出、`operator==`、无分支归约与 Debug 重叠检查 |
| v4.5.0 | 2026-12-10 | 协议封闭、对齐后端无关、平台门禁；`static_word_count_v` |
| v4.4.0 | 2026-12-09 | 删除视图层，全库宽度安全编译期化 |
| v4.3.0 | 2026-12-08 | AArch64 NEON 后端，语言基线降至 C++20 |
| v4.2.0 | 2026-08-20 | 首版 tag + Release：中文注释统一、测试自注册、clang-tidy 进 CI、基准防优化 |
| v4.1.0 | 2026-07-20 | 定位收敛为业余练习库，移除分发基础设施 |
| v4.0.0 | 2026-05-15 | C++23 重设计，全新三层架构 |
| v3.0.0 | 2026-05-08 | 公开接口收口、迁移说明 |
| v2.1.0 | 2026-04-16 | ANDNOT，性能提升 |
| v2.0.0 | 2026-01-08 | 完全重写，纯头文件 |
| v1.x | 2025 | 基于继承的设计（已废弃） |
