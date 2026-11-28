#!/bin/sh
# 用本机 Ghidra headless 跑仓库里的取证脚本。
#
#   工具链/re/ghidra/run.sh FindTodo.java
#   工具链/re/ghidra/run.sh DumpBlobRefs.java
#
# 说明：
#   * 需要本机已装 Ghidra（默认 /Users/ikun_cxkpro/Applications/ghidra_12.1.4_PUBLIC），
#     或设置 GHIDRA_HOME。
#   * 项目路径里的 .gpr/.rep 在 <固件项目>/ghidra-analysis/project 下，项目名 vela043。
#   * -noanalysis：不要再分析一遍（项目里已有结果），否则 13MB 镜像要跑很久。
set -eu

GHIDRA_HOME=${GHIDRA_HOME:-/Users/ikun_cxkpro/Applications/ghidra_12.1.4_PUBLIC}
PROJECT_DIR=${PROJECT_DIR:-/Users/ikun_cxkpro/Projects/固件修改/10p/3.101.043/ghidra-analysis/project}
PROJECT_NAME=${PROJECT_NAME:-vela043}
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SCRIPT=${1:?用法: run.sh <脚本名.java>}

[ -x "$GHIDRA_HOME/support/analyzeHeadless" ] || {
    echo "找不到 analyzeHeadless：$GHIDRA_HOME/support/analyzeHeadless" >&2
    echo "设置 GHIDRA_HOME 指向 Ghidra 安装目录" >&2
    exit 2
}
[ -d "$PROJECT_DIR" ] || { echo "找不到 Ghidra 项目目录：$PROJECT_DIR" >&2; exit 2; }
[ -f "$HERE/$SCRIPT" ] || { echo "脚本不存在：$HERE/$SCRIPT" >&2; exit 2; }

exec "$GHIDRA_HOME/support/analyzeHeadless" "$PROJECT_DIR" "$PROJECT_NAME" \
    -process -noanalysis -scriptPath "$HERE" -postScript "$SCRIPT"
