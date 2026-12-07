# 拾物集 — 校园二手交易系统（实验四：软件分析、测试与修复）

本项目基于实验三实现的 **C++17 + CMake + SQLite3 + Dear ImGui** 分层架构，在实验四中完成了跨平台构建适配（Windows 桌面端 + Linux 无头核心库）、静态/大模型/形式化缺陷分析、GoogleTest 单元测试与覆盖率统计、集成测试、AFL++ 模糊测试、GitHub Actions 持续集成（CI）以及多类缺陷修复。

## 目录结构

- `include/secondhand/` & `src/`：
  - `common/`：可注入时钟（`Clock` / `FakeClock`）、加盐 SHA-256 密码哈希、手机号校验与文本批次解析
  - `domain/`：6 个领域枚举、9 个实体类与 `GoodsStateMachine` 商品七状态机
  - `repository/`：SQLite3 RAII 事务封装与 9 个实体仓储（乐观锁条件更新、部分唯一索引）
  - `service/`：10 个核心业务服务及依赖装配容器 `AppContext`
  - `gui/`（仅 Windows 构建）：Dear ImGui + Win32 + DirectX 11 桌面客户端
- `tests/`：
  - `test_runner.cc`：端到端业务规则回归测试套件
  - `unit_gtest.cc`：基于 GoogleTest 的核心子功能边界单元测试套件
  - `integration_gtest.cc`：基于 GoogleTest 的自底向上多模块集成测试套件
  - `fuzz_harness.cc`：面向 AFL++ 的命令行字节流模糊测试驱动入口
- `.github/workflows/ci.yml`：GitHub Actions 持续集成工作流配置

## 跨平台构建与测试

### Windows（MinGW-w64 + CMake，含桌面 GUI）

```powershell
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build -j 4
ctest --test-dir build --output-on-failure -V
```

### Ubuntu / WSL2（GCC + CMake + GoogleTest + gcov 覆盖率）

```bash
cmake -S . -B build-linux -DSECONDHAND_ENABLE_COVERAGE=ON
cmake --build build-linux -j 4
ctest --test-dir build-linux --output-on-failure -V
```
