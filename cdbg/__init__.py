"""cdbg — 面向 C 语言初学者的可视化调试器。

设计目标：把「程序内存视图」和「源代码」双向关联起来，让初学者直观看到
变量在哪、指针指向哪、递归时每层栈帧长什么样。
"""

#: 发布版本号：整个项目唯一的版本来源。
#: 本地跑源码、更新检查（updater.py）、CI 打包发布读的都是它，CI 不再自行递增。
#: 发版规则：改完代码准备推送时把它 +1；CI 确认 v<版本号> 还没发布过，就直接
#: 用这个版本号打包（见 .github/workflows/build.yml）。忘了提升的话，定时
#: 构建会报错提醒，而不是悄悄生成一个和源码对不上的版本。
__version__ = "1.1.4"
__all__ = [
    "snapshot", "launcher", "gdb_session", "collector", "memmap", "curriculum",
    "toolchain_config", "compiler_scanner", "updater",
]
