#!/usr/bin/env bash
# 编译网页版战斗核心：使用 Zig 自带的 Clang + wasi-libc/libc++ 输出 wasm32-wasi 模块。
# 用法：确保 `zig` 在 PATH 中（或设置 ZIG=/path/to/zig），然后运行：
#   bash Game/WebGame/native/build.sh
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT_DIR="$SCRIPT_DIR/../wasm"
OUT_FILE="$OUT_DIR/rebuildbeta.wasm"
mkdir -p "$OUT_DIR"

ZIG="${ZIG:-zig}"

EXPORTS=(
  bb_load_data bb_blueprints
  bb_add_ship bb_remove_ship bb_remove_last bb_clear_side bb_clear_lineup
  bb_set_formation bb_set_initial_distance bb_set_spacing
  bb_step_initial_distance bb_step_spacing bb_move_ship
  bb_equip_fighter bb_unequip_last_fighter bb_action_message
  bb_state bb_start bb_restart bb_return_to_setup
  bb_toggle_pause bb_set_speed bb_update bb_snapshot bb_report
  malloc free
)

ARGS=(
  c++ -target wasm32-wasi -std=c++17 -Os -fno-exceptions
  -mexec-model=reactor
  '-Wl,--export-memory' '-Wl,--gc-sections' '-Wl,--strip-all'
)
for fn in "${EXPORTS[@]}"; do
  ARGS+=("-Wl,--export=${fn}")
done

LOG_FILE="$(mktemp)"
if ! "$ZIG" "${ARGS[@]}" -o "$OUT_FILE" "$SCRIPT_DIR/bridge.cpp" >"$LOG_FILE" 2>&1; then
  cat "$LOG_FILE" >&2
  rm -f "$LOG_FILE"
  exit 1
fi
# Zig 对 wasm 目标会输出无害的 -mred-zone 警告，过滤掉保持日志干净
grep -v 'mred-zone' "$LOG_FILE" >&2 || true
rm -f "$LOG_FILE"

echo "Built: $OUT_FILE ($(wc -c < "$OUT_FILE") bytes)"
