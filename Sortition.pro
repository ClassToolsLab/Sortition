TEMPLATE = subdirs
CONFIG += ordered

# 主插件（SortitionMain）与功能插件（Portion）各自独立构建，
# 但 DLL 统一输出到 ../../src/release/packages/Sortition 运行时目录。
SUBDIRS += \
    SortitionMain \
    Portion