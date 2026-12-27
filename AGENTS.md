# BitCal Agent Operating Manual

本文件是 BitCal 仓库内 AI/自动化协作者的执行手册。

## 1. 项目定位

BitCal 是一个 C++20、header-only、实验性质的 SIMD 位运算练习库。

默认目标：
- 小巧、可读、可快速迭代
- 对外描述必须与实现一致
- 优先删复杂度，不堆流程

平台与编译器：Linux x86-64 / AArch64（GCC 11+ / Clang；本地验证 Clang 18、21）。不保留未经 CI 验证的平台分支。

## 2. 仓库真相

### 2.1 契约真相

- 代码真相：`include/bitcal/`
- 行为真相：`tests/test_bitcal.cpp`
- 使用入口：`README.md`（中英双语同文件，中文语义为准）
- 变更记录：根 `CHANGELOG.md`（中文为准）
- 设计取舍与已知限制：根 `NOTES.md`（中文为准）

### 2.2 代码与后端范围

- 当前公开后端仅保留：`scalar`、`avx2`、`neon`
- 不保留无调用的“预留后端”实现文件
- 不保留死宏生成层

### 2.3 目录职责

- 核心库：`include/bitcal/*.hpp`
- 测试：`tests/test_bitcal.cpp`
- 示例：`examples/*.cpp`
- 基准：`benchmarks/*.cpp`
- 构建：`CMakeLists.txt`

## 3. 工作方式

- 代码先行，小步提交
- 改动围绕一个目标闭环：实现 + 测试 + 文档
- 不引入大型流程门禁；保持可回滚边界

## 4. 实现约束

### 4.1 API 与行为

- 保持 `<bitcal/bitcal.hpp>` 作为稳定入口
- 公开 API 变化必须同步 README 与测试
- 禁止“文档已支持、实现未支持”的漂移

### 4.2 测试

- 只用现有轻量宏测试框架
- 新行为优先补到 `tests/test_bitcal.cpp`
- 删除不再支持行为的测试
- 用例用 `BITCAL_TEST_CASE(name)` 宏自注册（前置声明 + 静态注册器，零动态分配、函数局部静态头规避 SIOF）：新增用例无需修改 `main()`，测试函数保持 internal linkage

### 4.3 工程化

- BitCal 是 header-only 实验库；CI 只保留最小可信路径（format-check + x64 GCC/Clang/scalar + ARM64 GCC 四个 build/test job，x64 GCC 与 ARM64 GCC job 附带 benchmark 编译覆盖、不运行，x64 Clang job 附带 Debug 测试覆盖断言路径 + clang-tidy job）
- `.clang-tidy` 是 clang-tidy 规则的唯一事实源（CI clang-tidy job 与 clangd 均自动拾取，`WarningsAsErrors: '*'`），配置只改这里，不在 `.clangd` 重复
- 不引入分发库基础设施（install/export/LTO/hardening/cmake config 包）
- 版本号单一事实源：`include/bitcal/config.hpp`（`CMakeLists.txt` 的 `project()` 不复制版本号）
- sanitizer 验证在本地手动执行，不进 CI 矩阵（scalar 路径已由 CI scalar job 覆盖）
- `.clang-format` 的 `Standard` 设为 `c++20`，确保与项目语言基线（C++20）一致

### 4.4 注释与风格

- 注释只写 why（设计动机、隐藏约束、反直觉的 workaround），不写 what（函数名和代码已表达的信息）
- 不使用 Doxygen `@file` / `@brief` 文件头（项目无 Doxygen 工具链）
- 测试函数名即规格说明；内部注释仅在边界用例的"为什么值得测"不明显时添加

## 5. 文档约束

- 不维护 Markdown/HTML 双轨镜像
- README 中英双语同文件（中文语义为准）；CHANGELOG 单语（中文为准），不保留 `.zh-CN` 镜像
- 不保留独立文档站点（已删 `docs/`）；README 承载全部对外说明

## 6. AI 工具链约束

- `AGENTS.md` 是唯一跨代理规则源（已合并原 `CLAUDE.md` 与 `.github/copilot-instructions.md`）
- 与维护者统一中文沟通
- 阶段性大改优先 review；发现漂移先收敛一致性再扩展

原则：只保留真能降低成本的资产。

## 7. 已验证本地命令

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBITCAL_BUILD_TESTS=ON -DBITCAL_BUILD_EXAMPLES=ON -DBITCAL_NATIVE_ARCH=ON
cmake --build build --config Release -j"$(nproc)"
ctest --test-dir build --output-on-failure -C Release
```

同一条命令在 x86-64 上按 `__AVX2__` 走 AVX2 或 scalar，在 AArch64 上按 `__ARM_NEON` 走 NEON。本地已在 GCC 11.4 / Clang 18、21 的 AArch64 环境验证。

Sanitizer 验证（§4.3 本地手动政策的落地命令，ASan + UBSan；Debug 保留 assert）。x86-64 需显式 `-mno-avx2` 才保证走 scalar；AArch64 默认仍走 NEON，强制 scalar 见下方：

```bash
cmake -S . -B build-san -DCMAKE_BUILD_TYPE=Debug -DBITCAL_BUILD_TESTS=ON -DBITCAL_NATIVE_ARCH=OFF -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -mno-avx2"
cmake --build build-san -j"$(nproc)"
ctest --test-dir build-san --output-on-failure
```

AArch64 若要同时强制 scalar 路径，将上面的 `-mno-avx2` 换成 `-mgeneral-regs-only`。

## 8. 禁止事项

- 不制造无调用死代码
- 不保留过时后端声明
- 不保留未经 CI 验证的平台预处理分支
- 不把实验仓库治理成重流程系统
- 不引入与体量不匹配的基础设施

## 9. 完成标准

- API/测试/README/CHANGELOG 一致
- 代码路径可解释，无摆设层
- CI 保持最小且稳定
- 新增复杂度有明确收益
