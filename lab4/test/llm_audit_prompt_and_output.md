# 大语言模型（LLM）代码缺陷审计记录

## 1. 结构化 Prompt 设计

为避免大模型在长代码上下文中产生遗漏或泛泛而谈，本次实验采用**“角色设定 + 架构上下文约束 + CWE 缺陷分类检查表 + 路径级触发证据要求 + 结构化 JSON 输出”**五段式 Prompt：

```text
你是一名资深 C++17 系统安全与软件可靠性审计专家。请对“拾物集”校园二手交易系统的核心模块代码（common/security.cc、repository/repositories.cc、service/goods_service.cc、service/reservation_service.cc、service/governance_service.cc、service/platform_service.cc）进行深度缺陷审计。

【系统架构约束】
1. 持久层采用 SQLite3 C API 封装（Database / Statement / ScopedTransaction）。
2. 核心状态流转通过 GoodsStateMachine::Transition() 收口。

【重点审计维度】
1. 内存安全类：Memory Leak (CWE-401)、Double Free (CWE-415)、Use-After-Free (CWE-416)、Stack/Heap Buffer Overflow (CWE-120/121/122)。
2. 指针与可选值安全：NULL Pointer Dereference (CWE-476)、未判空的 std::optional 解引用。
3. 数值与边界安全：有符号整数溢出 (CWE-190)、IEEE-754 浮点数 NaN/Inf 比较绕过 (CWE-20)。
4. 数据库与并发事务安全：SQL 注入 (CWE-89)、事务未回滚/非原子状态更新 (CWE-362/667)。

【输出要求】
对每一处疑似缺陷，必须给出：
- CWE 编号与缺陷名称；
- 精确文件路径、行号与触发代码片段；
- 具体触发输入或执行路径推导（拒绝无路径依据的猜测）；
- 按实验要求的 JSON 结构输出。
```

## 2. 模型审计结果与人工复核判定

| 编号 | 模型报告的 CWE 与名称 | 位置 | 人工复核结论 | 复核依据 |
| --- | --- | --- | --- | --- |
| 1 | `CWE-401` `MemoryLeakOnEarlyReturn` | `src/service/platform_service.cc:165` | **True Positive** | `new char[256]` 分配后，当 `!ofs.is_open()` 成立提前 `return` 时未执行 `delete[] header_buf`，确认存在 256 字节堆内存泄漏。 |
| 2 | `CWE-415` `DoubleFreeOnAbortFrame` | `src/common/security.cc:248` | **True Positive** | 输入以 `"ABORT:"` 开头时在分支内执行 `std::free(work_buf)`，但未置空也未返回，函数末尾第 265 行再次 `std::free(work_buf)` 触发双重释放。 |
| 3 | `CWE-121` `StackBufferOverflowInTagCopy` | `src/common/security.cc:257` | **True Positive** | `CMD|<tag>|<payload>` 中当 `<tag>` 长度 `>= 24` 时，`memcpy` 与 `tag_buf[tag_len] = '\0'` 写越界覆盖栈帧。 |
| 4 | `CWE-476` `NullPointerDereferenceBeforeCheck` | `src/service/reservation_service.cc:572` | **True Positive** | 先执行 `viewer->role == UserRole::kAdmin` 解引用指针，下一行才判断 `if (viewer == nullptr)`，游客空指针调用必崩溃。 |
| 5 | `CWE-20` `ImproperFloatingPointNaNPriceValidation` | `src/service/goods_service.cc:56` | **True Positive** | IEEE-754 标准下 `NaN <= 0.0` 为 `false`，传入 `NaN` 或 `+Inf` 会绕过价格校验写入数据库并污染总成交额（GMV）统计。 |
| 6 | `CWE-89` `SqlInjectionInDynamicWhereClause` | `src/repository/repositories.cc:540` | **False Positive（误报）** | 模型看到 `"SELECT COUNT(*) FROM goods g" + where.str()` 字符串拼接即告警 SQL 注入；实查第 471~536 行，`where` 仅拼接静态列名与 `?` 占位符，所有用户输入均经 `bind_all()` 参数化绑定，不存在注入。 |
| 7 | `CWE-667` `MissingTransactionRollbackOnEarlyReturn` | `src/service/reservation_service.cc:98` | **False Positive（误报）** | 模型单文件审计 `reservation_service.cc` 时未跨文件追踪 `database.cc` 中 `ScopedTransaction::~ScopedTransaction()` 的 RAII 析构自动 `ROLLBACK` 机制，误判提前返回会遗留未关闭事务锁。 |
