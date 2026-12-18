# CONTRIBUTING · 接手与贡献指南

本文档面向**代码贡献者**：如何运行项目、整体架构、修改的影响范围、修改后的验证方式，以及云端构建流程。

使用者文档（安装、操作、界面说明）见 [`README.md`](README.md)。尚未实现的想法记录在 [`TODO.md`](TODO.md)，动手前请先查看，避免重复已有工作。

> 本地工作区中可能存在 `cdbg - 副本` 目录，那是备份，请勿修改。所有开发均在本目录进行。

---

## 1. 环境（Windows / Linux）

| 依赖 | 说明 |
|---|---|
| Python 3.9+ | 仅使用标准库，不要引入 Flask / FastAPI 等 pip 包 |
| GCC | 编译需要 `-g -O0`；Windows 实测 `C:\msys64\ucrt64\bin\gcc.exe`，Linux 用 `/usr/bin/gcc` |
| GDB | **必须带 Python 支持**：`gdb --batch -ex "python print(1)"` 能打印 `1` 即合格 |
| Edge | 前端截图 / UI 回归使用 `playwright-core`（位于 `tools/node_modules`），走 `channel: "msedge"`（Windows） |

工具链配置 `config/toolchain.conf` 是唯一权威来源（扫描生成、读取分离）。首次运行时若配置缺失或路径失效，会自动重扫并覆盖，因此整个目录拷贝到其他机器也能直接运行。`CDBG_CC` / `CDBG_GDB` 可临时覆盖，优先级高于配置文件。

```bash
python cdbg.py --toolchain                    # 查看当前使用的 gcc/gdb 及配置位置
python cdbg.py --scan-compiler                # 重新扫描 + TUI 选择
python cdbg.py --scan-compiler --select 2     # 非交互直接选择第 2 套

# Linux / WSL2
sudo apt install gcc gdb
python3 cdbg.py --toolchain
```

**平台差异**：内存布局采集在 Windows 使用 `VirtualQueryEx`（`cdbg/memmap_win.py`），在 Linux 使用 `/proc/<pid>/maps`（`cdbg/memmap_linux.py`），统一入口为 `cdbg/memmap.py`；`collector.py` 不感知平台。Linux 开发建议将仓库放在 WSL 的 ext4 文件系统（如 `~/cdbg`），不要在 `/mnt/c` 上进行主要编译与测试。

---

## 2. 本地运行

```bash
python cdbg.py examples/ch06_pointer.c              # 编译 + GDB + Web + 打开浏览器
python cdbg.py prog.c --no-browser --port 8779      # 手动访问 http://127.0.0.1:8779/
python cdbg.py prog.c --headless                    # 终端输出快照，供 IDE / 脚本调用
python cdbg.py prog.exe --keep-workdir              # 调试现成 exe，保留临时工作目录
python3 cdbg.py prog --keep-workdir                 # Linux：调试现成可执行文件
python cdbg.py prog.c --no-instrument               # 关闭堆跟踪插桩
```

`cdbg.bat` / `start.bat` 是拖拽和「打开方式」入口，`scan_compiler.bat` 是工具链选择器，内部均调用 `python cdbg.py ...`。

**注意**：这些 bat 不会 `cd` 到脚本目录，**启动时的 cwd 不一定是项目根目录**。所有涉及路径的代码都从 `__file__` 定位，不要改为相对 cwd 的路径。

---

## 3. 架构：两条通道

核心设计是**执行控制与数据采集分离**。

```
cdbg.py  main()
   │  toolchain_config.resolve()          —— 本次使用哪个 gcc / gdb
   │     ├── 读 config/toolchain.conf 的「设置项2」
   │     └── 配置缺失 / 路径失效 → compiler_scanner 扫全盘，重写配置
   │  编译（launcher + instrument）
   ▼
DebugSession.start()                       session.py  —— 总编排
   │
   ├── GdbSession  ──MI2──> gdb.exe        执行控制：run / next / step / break / continue
   │        │                               （gdb_session.py）
   │        └── 停稳后等快照文件更新
   │
   └── gdb_probe.py（注入 GDB 的 Python 脚本）
            └── 每次 stop 把 JSON 原子写入临时文件
                     │
                     ▼
              Collector.collect()          collector.py —— 聚合成 Snapshot
                     │   + memmap（外部堆栈边界）
                     │   + curriculum（教学提示）
                     ▼
              Snapshot  ──JSON──>  Web ──SSE / REST──>  前端
```

**设计原因**：MI 通道与 GDB console 解释器混用会导致输出交错、解析错乱。因此采集走独立脚本 + 约定快照文件，两侧仅通过「快照文件更新」信号同步。修改此部分前，请确保不要将两条通道合并。

**为什么采用「启动调试」而非 attach**：GDB 在 Windows 上 attach 到已有进程会被系统拒绝（`error 5`，Access Denied）。因此 cdbg 采用 launch 模式——由它启动被调试程序并全程伴随运行，与 IDE 中「用调试器启动程序」是同一机制。

另外，GDB 以 GBK 解码路径，中文路径会导致崩溃。因此源码先复制到**纯 ASCII 临时工作目录**再编译（`launcher.make_workspace`），界面显示的仍是原始路径（由 `_map_back` 映射回来）。

---

## 4. 文件树与模块地图

```text
cdbg/
├─ cdbg.py                    主入口：编译 → 起 GDB → 起 Web → 开浏览器
├─ cdbg/
│  ├─ launcher.py             编译流程、ASCII 工作目录管理
│  ├─ instrument.py           源码插桩（堆跟踪）
│  ├─ gdb_session.py          MI2 会话管理、命令收发
│  ├─ gdb_probe.py            嵌入 GDB 的采集脚本（变量/栈帧/内存/段）
│  ├─ collector.py            采集结果 → Snapshot 的聚合层
│  ├─ memmap.py               内存布局平台门面（按 sys.platform 分派）
│  ├─ memmap_win.py           Windows：VirtualQueryEx
│  ├─ memmap_linux.py         Linux：/proc/<pid>/maps
│  ├─ heap_ledger.py          堆账本解析
│  ├─ curriculum.py           教材知识点映射（提示文案的唯一来源）
│  ├─ snapshot.py             数据模型
│  ├─ session.py              调试会话编排
│  ├─ web_server.py           HTTP + REST + SSE
│  └─ browser.py              打开浏览器
├─ web/                       前端（纯静态，无构建步骤）
├─ shim/                      堆跟踪插桩的 shim 头与实现
├─ examples/                  各章示例程序
└─ tests/                     端到端测试
```

### 后端 `cdbg/`

| 文件 | 职责 | 改动时注意 |
|---|---|---|
| `session.py` | 会话编排：`start` / `command` / `shutdown`、快照发布、phase 管理 | **命令分发总入口**。新增调试动作先在 `command()` 加分支，再配 GdbSession 和前端按钮 |
| `gdb_session.py` | MI2 协议收发、`*stopped` 事件、等待快照文件 | 不要混用 console 命令；`_GDB_SETTINGS` 的项不能带 `set` 前缀 |
| `gdb_probe.py` | 运行在 **GDB 进程内**的 Python：变量、栈帧、字节、段边界 | 这里是 GDB 的 Python 2/3 环境，不是主进程的 Python；异常会静默，注意兜底处理 |
| `launcher.py` | 工具查找、ASCII 工作目录、编译、编译/链接错误诊断 | `DEBUG_FLAGS` 中每个 flag 都有教学含义，不要随意删除。**gcc/gdb 的解析入口在这里**（`find_compiler` / `find_gdb`），顺序为：环境变量 → 配置 → PATH → 常见目录 |
| `toolchain_config.py` | 读 `config/toolchain.conf`，首次运行时自动扫描 | 判断标准是「按配置里的路径能否真正找到该 exe」；进程内只扫一次 |
| `compiler_scanner.py` | 扫描全盘查找 GCC/Clang/MSVC，探测版本、头文件、gdb 是否带 Python；判定「可用」与否，必要时补装 MinGW-w64 | 原为独立工具，现为包内模块；TUI 由 `--scan-compiler` 调起。**「可用」的定义：编译出的程序能被 GDB 读到 DWARF**——MSVC（PDB）、无 gdb、gdb 不带 Python 均判为不可用，仅占位不自动选中。补装包版本固定（`TOOLCHAIN_PACKAGE`），更换版本前先运行 `tests/test_e2e.py`——gdb 18.1 修改了 sections/mappings 的输出格式，会导致「段布局」和「内存区域分区」两块为空。**加速仅在大陆地区且用户同意时启用**，节点为 gh-proxy.org（第三方公共反代），界面上必须写明来源；`CDBG_NO_ACCELERATE=1` 可强制直连 |
| `instrument.py` | 向源码插入一行 `#include "cdbg_shim.h"` | 有失败降级逻辑；插桩只做记录，不改变内存布局 |
| `collector.py` | 探针数据 + memmap + heap ledger → Snapshot | 四个教学分区在此拼装 |
| `snapshot.py` | 全部 dataclass 与 JSON 序列化 | **前后端唯一契约**，改字段必须同步前端渲染 |
| `memmap.py` | 平台门面：Windows `VirtualQueryEx` / Linux `/proc/<pid>/maps` | 新平台只需新增 `memmap_<platform>.py`；`collector.py` 中不要出现平台分支 |
| `heap_ledger.py` | 解析 shim 输出的堆账本 | 记录每块内存是哪一行 malloc 的 |
| `curriculum.py` | 教学提示文案的唯一来源 | 修改提示文案在此进行，不要散落到前端 |
| `web_server.py` | 静态托管 + REST + SSE + 操作日志接口 | 标准库 `ThreadingHTTPServer`，不要引入第三方框架 |
| `oplogger.py` | 操作日志落盘 | 观测者，任何异常都必须静默 |
| `quips.py` | 启动 / 底部小字的词库（来自上游 MIT 词库包，已删改） | 纯装饰，不参与任何业务判断；`fill()` 负责替换 `{file_name}` 等占位符；`/api/quips` 一次返回全量，前端本地随机 |
| `browser.py` | 打开浏览器 | — |

### 前端 `web/`（纯静态，无构建步骤）

每个模块是一个 IIFE，导出一个全局对象，加载顺序写在 `index.html` 底部：

`Addr → MemView → SourceView → VarPanel → Timeline → splitter.js → oplog.js → app.js`

| 对象 | 文件 | 主要接口 |
|---|---|---|
| `Addr` | `addr.js` | `load()` / `set()`，地址显示三种模式 |
| `MemView` | `memview.js` | `render(snap)` / `redrawPointers()`，HEX 网格、变量着色、指针连线 |
| `SourceView` | `sourceview.js` | `render()` / `setBreakpoints()` / `setErrors()` / `retargetBreakpoint()` / `setCursor()` / `getCursorLine()` / `setOnToggleBreak()` |
| `VarPanel` | `varpanel.js` | `renderStack()` / `renderVars()` / `renderLessons()` |
| `Timeline` | `timeline.js` | `push()` / `bind()` / `setOnView()`，快照回看与变量 diff |
| `app.js` | — | 状态中枢：`state` 在 IIFE 内，外部不可访问；所有改动从 `sendCommand()` 和 `updateChrome()` 入口进入 |

`app.js` 中的两个关键函数：

- `sendCommand(cmd, extra)` —— 所有调试命令的唯一出口，管理 busy 状态与按钮禁用；
- `updateButtonStates()` —— 根据 phase / busy / 有无快照决定 8 个按钮的可用性。

新增按钮需要同时修改三处：`index.html`（元素）、`app.js`（`bind()` 绑定 + `updateButtonStates()`）、`web/oplog.js` 的 `TOOLBAR_IDS`（否则不记录日志）。

源码行的三种底色是**有语义的**，不要新增第四种：当前执行行 `--accent-soft`（蓝）、光标/运行到光标的行 `--cursor-soft`（绿，左侧 3px 实边）、鼠标悬停的行 `--cursor-hover`（同色系更淡的绿）。悬停也用绿色，是因为悬停本身暗示「点击后会成为光标行」；此前用中性灰蓝，看起来像第三种状态。

---

## 5. 契约与时序

**Snapshot 是唯一契约。** 采集端产出 dataclass，经 `to_json()` 转为前端消费的 JSON。添加字段时：

1. `snapshot.py` 的 dataclass 加字段；
2. `collector.py` 填值；
3. 前端对应模块的 `render()` 消费。

遗漏任何一步都会静默丢数据（前端不报错，只是显示为空）。

**一次「单步」的完整链路**（排查问题时按此顺序设断点）：

```text
点击按钮 → app.js sendCommand("next")
  → POST /api/command {cmd:"next"}
  → web_server._Handler.do_POST → session.command()
  → GdbSession 发 "-exec-next"
  → GDB 停稳，gdb_probe 写快照 JSON 文件
  → GdbSession 检测到文件更新，Collector 聚合成 Snapshot
  → session._broadcast() 通知订阅者
  → SSE /api/events 推送 → 前端 es.onmessage → applySnapshot()
  → 各模块 render() + updateChrome() + Timeline.push()
```

`/api/state` 是首屏兜底，`/api/events` 是持续推送。`phase` 字段由后端在 SSE 中补充，前端据此决定按钮状态——**不要在前端猜测 phase**。

**`snapshot` 可能为 `null`。** 出现在两个时刻：刚启动（尚未采集）和刚执行 `clear`（清空界面）。SSE 推送 `data: null`，前端 `es.onmessage` 收到 null 后拉取 `/api/state`，`fetchState` 发现 `snapshot` 为空则调用 `clearViewUI()` 将各视图渲染为空——**此路径必须保持可用**，它是「清空」与「首屏无数据」共用的唯一入口。

### 源码插桩的安全性分析

堆跟踪向源码插入**一行** `#include "cdbg_shim.h"`，不修改用户代码。安全性有五重保障：

1. shim 头**先 include 标准库、再定义宏**——避免宏污染声明
2. 插入点位于**最后一个 `#include` 之后**——标准库头文件均已加载完毕
3. 检测到用户**自定义 malloc / free** 时直接放弃插桩
4. 插桩后**编译失败会自动降级**为不插桩重编一次
5. 插桩只做「记录」，**不改变任何内存布局或执行顺序**

---

## 6. 改代码的硬规矩

以下规则违反后不会立即报错，但会引入难以排查的回归，动手前参阅第 3、5、7 节：

1. **Snapshot 是前后端唯一契约。** 加字段需同步修改三处：`snapshot.py` 的 dataclass → `collector.py` 填值 → 前端对应模块 `render()` 消费。遗漏一步会静默丢数据。
2. **执行控制和采集是两条通道，不要合并。** MI2 走 `gdb_session.py`，采集走注入的 `gdb_probe.py` + 约定快照文件；两侧仅通过「文件更新」信号同步。混用 GDB console 命令会导致输出交错。
3. **新增按钮需修改三处**：`index.html`（元素）、`app.js`（`bind()` 绑定 + `updateButtonStates()`）、`web/oplog.js` 的 `TOOLBAR_IDS`（否则操作日志不记录该按钮）。
4. **不要在前端猜测 `phase`**，它由后端在 SSE 中补充；`snapshot` 可能为 `null`（首屏、清空后），此路径必须保持可用。
5. **打包只能用 standalone，不能用 onefile。** onefile 会把资源解压到 `%TEMP%\onefile_xxx`，而源码用 `__file__` 定位 `config/web/shim`，路径全部错乱、前端无法打开。详见 `tools/build_standalone.py` 顶部注释。
6. **配置中存绝对路径**，判断「是否可用」必须落到 `os.path.isfile`，不能只看配置是否存在。

---

## 7. 已知的坑（代码中已规避，勿移除）

- **MI 设置不能带 `set` 前缀**：`-gdb-set pagination off` 正确，`-gdb-set set pagination off` 错误（静默失败，曾导致程序窗口无法隐藏）。
- **必须启用 `mi-async`**：否则程序 `continue` 后，GDB 阻塞在 `wait_for_inferior` 中不再读 stdin；后续命令**完全无响应**（实测 `-exec-interrupt`、`console kill` 6 秒无响应）。表现为「停止按钮失灵 → 再点调试也起不来 → 只能重启」。已写入 `_GDB_SETTINGS`。
- **停止程序须「先 interrupt 再 kill」**：程序运行中直接 `console kill` 会返回 `^error ... ContinueDebugEvent failed (error 87)`；`-exec-interrupt`（返回 `*stopped signal-received`）后再 kill 才立即返回 `=thread-group-exited`。`GdbSession.kill()` 封装了此顺序。
- **杀掉程序后快照文件还会再写一次**：探针从「中断」那一刻开始采集，写完时可能已是下一条命令之后。直接 `sync_seq()` 会读到旧序号，导致下一次 `debug` 立即拿到「程序已退出」快照、界面误报「已退出」。用 `sync_settled()`（轮询至 seq 稳定）记录序号；另外 `_collect_locked` 中还有一道兜底：「事件说停住了、快照却说退出了 → 再等一份」。
- **编译必须 `-fno-inline`**：开启内联会导致单步时行号跳跃，教学体验严重受损。
- **GDB 中文路径崩溃**：见第 3 节，源码必须先进入 ASCII 目录。
- **断点会吸附**：`break file:18` 实际落在第 18 行之后第一个有机器码的位置，空行、纯声明行会被跳过。界面显示的是 GDB 回报的真实落点 `bkpt.line`，而非用户点击的行——`retargetBreakpoint()` 即为此用途。
- **取消断点必须发送命令，不能只改本地标记**：`SourceView.toggleBreak()` 会先翻转本地 `Set` 让红点立即消失，但**后端须另外收到 `{cmd:"break", on:false}`**。只改本地会导致后端仍保留断点，下一条命令触发的 `fetchState` 又把红点恢复——表现为「删了又长回来」。`app.js` 中 `setOnToggleBreak` 的回调两个方向都要发命令。同理，`sendCommand` 因 busy 丢弃命令时须补一次 `fetchState`，将乐观更新的界面拉回真实状态。
- **同一行重复插入会留下两个断点**：GDB 允许同一位置挂多个断点，`_user_breakpoints` 是 `行号 → 断点号`，第二个会覆盖第一个的编号——于是「删一次还剩一个」。`set_line_breakpoint()` 中有两道去重（插入前查、吸附冲突后再查），多出的立即 `-break-delete`。
- **Windows 地址顺序与教材相反**：代码段在高位（`0x7FF6…`），栈在低位（`0x5FF8…`）。界面按**教材逻辑顺序**排列区块，但标注真实地址。
- **`%p` 与 GDB 地址格式不同**：前者 16 位大写无 `0x`，后者小写带 `0x`。统一在 `snapshot.format_address*()`。
- **函数内的 `static` 不在 GDB 的 global block**：只能从当前栈帧的可见变量中识别，再按地址归入 `.data` / `.bss`。
- **被调试程序有独立控制台**：不能与 MI 共用 stdin，否则 `scanf` 会读到调试命令或挂起。
- **未初始化局部变量**：值可能是栈上的残留数据，界面须明确标注「尚未初始化」；全局变量才是 0。
- **Dev-C++ 自带的 gdb 没有 Python**：实测 `C:\Program Files (x86)\Dev-Cpp\MinGW32\bin\gdb.exe` 返回「Python scripting is not supported in this copy of GDB」。选它作调试器时程序能编译运行，但 `gdb_probe.py` 加载失败 → 界面无任何变量。扫描时已按「gdb 的 Python 支持」将其排后。
- **配置中存的是绝对路径**：换设备、卸载重装、改盘符都会使其失效。判断「是否可用」必须落到 `os.path.isfile`，不能只看配置存在——否则会拿不存在的路径去 `Popen`，报错信息与真实原因相距甚远。
- **「清空界面」必须在会话层清除，不能只擦 DOM**：画面是 `/api/state` + SSE 的投影，前端擦除后，任何一次 `fetchState`（下一条命令的 finally、刷新页面）都会恢复旧快照。`session._clear_view()` 做三件事：程序仍在运行则先 kill、`snapshot = None`、`state_name = "not-started"`，再 `_broadcast(None)`。**断点刻意不清**（属于源码上的设置）。此分支必须在 `command()` 中**提前 return**，否则后续 `_collect_and_broadcast` 会立即恢复刚清除的快照。
- **清空界面时 `render(source, null)` 会保留上一行的 `currentLine`**：这是刻意设计（重画源码时避免高亮乱跳），因此清空须先调用 `SourceView.clearPosition()` 显式清除蓝行/绿行。
- **长按强制结束只杀 inferior，不杀 gdb**：Windows 用 `taskkill /PID <pid> /F`，Linux 用 `SIGKILL` 结束被调试程序；GDB 收到退出事件后自行恢复，符号表和断点均保留，按「调试」可直接重来。PID 从快照中读取（`session._target_pid`），**每次启动新 inferior 都必须清空**：Windows 会复用 PID，使用旧 PID 可能误杀无关进程。
- **`taskkill` 的输出不要用 `text=True` 接收**：中文系统上是 GBK，更换区域设置会解码报错；只关心退出码，stdout/stderr 一律 `DEVNULL`，并带 `CREATE_NO_WINDOW` 避免闪黑框。
- **「停止执行」的点击不能挂在 `click` 上**：长按 1 秒后松手，`click` 也会触发，等于强杀后又发一条 stop。改为 `pointerdown` 起计时、`pointerup` 收尾（挂在 `window` 上，指针拖出按钮再松开也要收尾，否则进度条会一直挂着），不满 1 秒才走普通 `stop`。
- **「停止 / 重启」永远不置灰、不排队**：程序卡在 `scanf` 或某条命令长期无响应时，它们是唯一的出路。前端 `updateButtonStates` 对这两个按钮无条件 `enabled`，`setControlsDisabled` 名单中不含它们；`sendCommand` 用 `URGENT_CMDS` 绕过 `state.busy` 队列。后端 `command()` 中 stop / restart / force-kill / clear 在 `_exec_lock` **之前**返回，并先 `_abort_wait.set()` 叫停正在等待的命令。
- **等待程序停下的几秒内不能持有 `_lock`**：此前 `command()` 整个方法（含 8 秒等待）都在 `with self._lock` 内，导致在 `scanf` 上按「跳出函数」时，停止、重启按钮乃至 `/api/state` 全部被阻塞（日志中那次 11 秒的 finish 即由此而来）。现在 `_lock` 只保护状态字段、`_exec_lock` 只串行化执行类命令，等待发生在两把锁之外。
- **`_abort_wait` 是「一次性的叫停信号」**：`_wait_stopped` / `_wait_new_snapshot` 按 0.2 秒轮询它，因此停止能在一个 tick 内生效。但**监视线程的采集必须 `abortable=False`**——它是一个已经过去的中止信号，误用会导致「重启后新程序的快照永远等不到」（表现为重启后界面一直显示「运行中」、行号停在旧位置）。
- **跳出函数要先检查当前栈帧**：`-exec-finish` 的语义是「运行到当前函数返回」，停在 `scanf` 等系统函数中时需等待输入才返回，一条命令可耗时 11 秒。`session._finish_guard()` 在发给 GDB **之前**判断：当前帧不是用户代码（`_is_user_frame`：GDB 常把库源码报成无路径的 `ucrt_scanf.c`，或落在 mingw/ucrt/include 目录下）、或已停在 `main`，则直接返回提示信息，命令不发出。
- **徽章上的临时提示要「占位」**：`setBadge()` 只负责写文字，而 `updateChrome()` 随时会被 SSE 快照刷新调用——不占位的话提示只存活到下一帧（实测 200ms 即被「就绪」覆盖）。现在 `setBadge` 记录 `badgeHold = {text, until}`（默认 2 秒），`updateChrome` 在到期前不修改徽章；同一句话正在显示时直接 return，连续点击也不会将计时重置为「永远显示」。
- **底部小字：词库写死在 Python 中**（`cdbg/quips.py`）。打包成单文件 exe 后没有「源码目录」，为几行文字再加一条资源定位与编码处理不值得；前端通过 `/api/quips` 一次获取全量、本地随机，不为换文字发请求。点击监听挂在 `document` 的**捕获阶段**，按钮自身的 handler 即使 `stopPropagation` 也无法阻止换词。「隐藏」只改 DOM、不写 `localStorage`——它只管「这一次」，刷新后应恢复。
- **文案中的占位符须替换**：上游词库含 `{file_name}` / `{provider}`，不替换则界面会直接显示花括号，易被误认为缺陷（`quips.fill()`）。
- **「程序输出」面板只能隐藏、不能删除**：`bindConsole()` / `pollConsole()` / `setConsoleHint()` 及输入表单的 submit 都依赖 `console-panel` / `console-output` / `console-hint` / `console-input` / `console-form` 这几个 id；`pollConsole()` 取不到 `console-output` 会**直接 return**（静默失效），Linux 上将无法再向 `scanf` 提供输入。当前方案是「HTML 中默认 `hidden`，`setConsoleHint(mode)` 中 `mode === "pty"` 才显示」。
- **`.panel` 自带 `display: flex`，会覆盖 `[hidden]` 的 `display: none`**（作者样式优先于 UA 样式）。因此 `theme.css` 中必须有 `.panel-console[hidden] { display: none; }`，否则「隐藏」的面板仍占据整行高度。
- **面板显隐取决于后端 `mode`，不要看 UA**：Windows 上是 `own`/`shared`（程序有独立控制台窗口），Linux 是 `pty`。WSL 场景下 cdbg 运行在 Linux、浏览器在 Windows，按 `navigator.userAgent` 隐藏会失去唯一的输入入口。

---

## 8. 测试与调试工作流

```bash
python tests/test_e2e.py              # 端到端冒烟：编译 → 起 GDB → 采集 → 单步
python tests/test_batch.py            # 批量测试 examples/
python tests/test_batch.py D:/cdesign # 批量测试任意目录（自带跳过第三方旧代码的逻辑）
python tests/test_examples.py         # 示例集
python tests/test_memmap_linux.py     # /proc/<pid>/maps 解析（平台无关，任何系统均可运行）

# Linux / WSL2（在 ~/cdbg 等 ext4 目录中运行）
python3 tests/test_memmap_linux.py
python3 tests/test_examples.py
python3 tests/test_e2e.py
```

Linux 上交互式程序（`ch10_input.c`）通过 PTY 运行，输出与输入均在 Web 的「程序输出」面板中；非交互示例的行为与 Windows 一致。

批量测试对每个源文件执行四关：**编译 → 启动 → 停在 main → 采集到变量信息**。源程序本身存在编译错误时，只要工具能定位到出错位置（文件/行号/原因），即视为工作正常——源程序的错误不是工具的问题。

前端 UI 回归使用现成的截图脚本（在 `tools/` 下运行，需先启动一个 `--no-browser --port 8779` 的实例）：

```bash
node shot.js http://127.0.0.1:8779/ shot.png btn-debug:2 btn-next:1
node ui_check.js http://127.0.0.1:8779/           # 断点开关全流程 + 三种行底色，输出两张图
node ui_clear_test.js http://127.0.0.1:8779/     # 清空界面（含刷新后不复活）+ 长按停止
node ui_forcekill_test.js http://127.0.0.1:8779/ # 程序卡在 scanf 时长按强制结束（配 ch10_input.c）
```

`ui_check.js` 按 2560×1600 @150% 的真机视口（CSS 1707×1067、DPR 1.5）运行，依次执行同一行的「设 → 取消」、设两个再取消一个、点击空行验证吸附，每一步同时对比**界面红点**与 `/api/state` 中的 `breakpoints`——两者不一致即出现「删了又长回来」的回归。`ui_clear_test.js` 会在清空后 `reload()` 一次：若清空只擦 DOM，刷新就会恢复旧快照，此断言专门针对该问题。

排查编译问题时用 `--keep-workdir` 保留临时目录；排查状态时用 `--headless` 直接查看终端快照。日志默认被 `_Handler.log_message` 静默，调试 HTTP 时临时打开。

---

## 9. 操作记录器

**目的**：记录用户输入操作，落盘至 `log/oplog_<启动时刻>.log`，供事后复盘。

**设计原则：纯旁路，不得干扰调试器。** 它出错时主程序必须照常工作。

- `cdbg/oplogger.py` —— 一次启动一个文件，文件名带毫秒时间戳；路径从 `__file__` 定位，与 cwd 无关；读写共用一把锁；所有写盘异常静默。
- `web/oplog.js` —— 观测层，**不修改任何现有处理函数**：
  - 按钮点击 → 捕获阶段 `document.addEventListener('click', ..., true)`；
  - 按钮禁用/启用 → 对 8 个上排按钮挂 `MutationObserver(attributeFilter:['disabled'])`；
  - busy 进退 → 包装 `window.fetch`，跟踪 `/api/command` 的生命周期（`state.busy` 在 IIFE 内不可访问，但两者生命周期严格一致），原样返回同一 Promise；
  - 加载文件 → 观察 `#prog-name` 文本变化；
  - 写日志用 `sendBeacon`，失败退回 `fetch(keepalive)`，全程 `try/catch`。
- `web_server.py` —— `POST /api/oplog` 接收事件（置于 session 检查之前，始终返回 `ok`）；`GET /api/oplog` 供查看器读取。
- `web/oplog.html` —— 独立查看页 `http://127.0.0.1:<端口>/oplog.html`，1.5 秒自动刷新，**主界面不加任何按钮**。

**扩展方式**：前端要新增事件，直接 `emit('类型', '描述', {字段: 值})`，后端会将字段原样追加到行尾。不要为了记日志修改 `app.js` 的业务逻辑。

事件类型：

| 类型 | 写入方 | 说明 |
|---|---|---|
| `SESSION` / `PAGE` / `FILE` | 后端 / 前端 | 启动、页面就绪、加载的文件 |
| `CLICK` / `KEY` / `INPUT` | 前端（捕获阶段） | 用户的按键操作 |
| `BTN` | 前端（观察 disabled） | 上排按钮的启用/禁用变化，数量最大，复盘时可过滤 |
| `BUSY` / `CMDRES` | 前端（包装 fetch） | 命令发出的时刻 / 后端的响应（ok / waiting / killed / msg） |
| `LOC` | 前端（观察 `#status-loc`） | 程序位置：`文件:行号 函数`——**每一步都有一行** |
| `PHASE` | 前端（观察 `#status-badge`）+ 后端 | 未执行 / 运行中 / 就绪 / 程序已退出，以及「继续运行」「停止执行」等动作 |
| `CMD` | 后端 | 每条命令的耗时、结果、`killed`、`waiting` |
| `SNAP` | 后端 | 每次采集完成：行号、函数、状态、seq、栈帧数 |
| `BREAK` | 后端 | 断点设置的行、GDB 实际落点行 |
| `WAIT` | 后端 | 未等到 `*stopped`（多卡在 scanf 等待输入） |
| `ERROR` | 前端 | 页面异常 / 未处理的 Promise 拒绝 |

> 注意：时间戳是**服务端接收的时刻**（前端只发 type/message/字段），`sendBeacon` 不保证到达顺序，因此同一毫秒内的事件顺序可能颠倒（例如后端写的 `PHASE` 排在 `CLICK` 前面）。

---

## 10. 云端构建与发布

工作流位于 `.github/workflows/build.yml`，打包脚本为 `tools/build_standalone.py`。

**触发规则：**

| 方式 | 何时运行 |
|---|---|
| 手动 `workflow_dispatch` | 随时，在 Actions 页选择 "Build cdbg (Windows standalone zip)" → Run workflow；可填 `version` 指定版本号（如 `1.1.4`），留空则用 `cdbg/__init__.py` 的 `__version__` |
| 定时 `schedule` | 每天 UTC 17:00（北京时间次日 01:00）。`git push` 本身**不触发**构建，推送后要等这一次定时或手动触发 |
| 空跑保护 | 定时触发时对比 `last-built` tag 与当前 HEAD，无新提交则跳过 |

**流程**：`check`（判断是否构建、读取版本号）→ `build`（Windows runner + Python 3.14 + Nuitka + MSVC）→ 上传 artifact → 创建正式版 Release → 打 `last-built` tag 记账。

**版本号**：`cdbg/__init__.py` 的 `__version__` 是**唯一版本来源**，本地源码、更新检查（`updater.py`）、CI 发布读的都是它。

- 发版规则：改完代码准备推送时，把 `__version__` 加 1（如 `1.1.3` → `1.1.4`）。CI 确认 `v<版本号>` 这个 tag 还不存在，就直接以该版本号打包并创建 Release；因为源码和装机包是同一个号，本地跑源码不会再把云端最新版误判成「有新版本」。
- CI **不再**按 tag 自动加 1：那样生成的发布号只存在于装机包里，工作区源码的 `__version__` 永远停在旧值，本地和云端必然对不上。
- 忘了提升版本号时，定时任务发现 `v<版本号>` 已发布但 HEAD 又前进了，`check` 会**报错中止**并提示先提升 `__version__`，不会悄悄发布一个和源码不一致的版本。
- 手动触发可填 `version` 覆盖（打包前注入覆盖源码值）；同一版本重复构建只更新 zip 与标题/说明，不重复创建 Release。
- Release 标题为 `Ver<版本号>`，为**正式版**（无 pre-release 标签），会出现在仓库首页并标记为 Latest。旧的 `alpha` 预发布版保留作历史，不影响 Latest。

**Release notes**：自动列出自上次构建（`last-built`）至本次提交之间的每个 commit 说明、commit 号、日期和改动文件列表，作为版本说明。

每个 Release 的 tag 指向构建时的 commit，因此 zip 与 GitHub 自动生成的源码包出自同一份代码。同一版本号重复构建时只更新 zip 与标题/说明，不重复创建 Release。

选择 Windows runner 的原因：Nuitka 生成 Windows PE exe 必须调用 MSVC 链接器，`windows-latest` 自带 MSVC 与 Windows SDK，Linux runner 无法做到。

**产物**：`cdbg-windows-x64.zip`，解压即用。内含 `cdbg.exe` + `cdbg/gdb_probe.py` + `web/` + `shim/` + `examples/` + 空 `config/` + `README.txt`。打包时剔除本机 `toolchain.conf` 与 `log/`。

**本地复现云构建**（需已安装 Nuitka 的 `C:\Python314\python.exe`）：

```bash
python tools/build_standalone.py --output <pack下的独立目录> --msvc
```

本地构建产物按约定统一放在工作区的 `pack\` 下，**每次构建单独建一个文件夹**，不要污染源码目录；清理时分批手动删除，不使用批量删除（会触发风控）。

---

## 11. 提交与 PR

- 一个提交只做一件事，commit message 写明「改了什么、为什么」，不要写 `update` 之类的模糊信息。
- 修改了 `snapshot.py` 的字段，PR 描述中列出前后端同步修改的位置。
- 改动 GDB 时序、断点、清空、强制结束等逻辑，附上对应的 `ui_*.js` 回归结果。
- 不确定是否引入回归的，先运行第 8 节的全套测试再提交。
- 实现了 [`TODO.md`](TODO.md) 中的某一项，从清单中删除对应条目，并将关键决策补进本文档。

---

## 12. 上手建议

1. 先运行 `python tests/test_e2e.py` 确认工具链正常；
2. 用 `--no-browser --port 8779` 启动，浏览器打开界面，另开标签页打开 `/oplog.html`；
3. 查看内存数据结构：在 `snapshot.py` 设断点（`collector.py` 是填值处）；
4. 查看执行控制：在 `session.command()` 与 `GdbSession` 的命令收发处设断点；
5. 修改前端前先阅读 `app.js` 的 `state` 与 `updateChrome()`，绝大多数界面异常都从这两处查起。

---

## 13. 许可证与致谢

本项目使用 **MIT License**（见 [`LICENSE`](LICENSE)）。提交 PR 即表示同意贡献内容同样按 MIT 授权。

交互设计参考了 **Red Panda Dev C++（小熊猫 Dev-C++，royqh1979/RedPanda-CPP）**：快捷键语义、GDB 启动方式、工具链字段命名等，目的是让 C 语言初学者从 Dev-C++ 切换过来时无需重新学习。上游项目以 **GPL v3** 发布（`Dev-CPP-master.zip` 内 `LICENSE` 为证）；本项目是独立的 Python/HTML 实现，**未包含其源码**，仅参考行为设计——因此以 MIT 授权，并在致谢中注明来源。

`Dev-CPP-master.zip` 源码包仅作参考，已列入 `.gitignore`，请勿提交进仓库。
