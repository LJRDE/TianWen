# 天问 · 舰队演习（网页版 / WebGame）

把 `Game/` 下的 C++ 战斗核心（`Battle.h`、`Formation.h`、`BattleSession.h` 等）编译成 **WebAssembly（wasm32-wasi）**，
再由浏览器端的 HTML/CSS + Canvas 2D 完成界面与战场渲染。**战斗逻辑只有一份 C++ 源码**，桌面版与网页版共用。

- 蓝图数据仍读取 `Game/rebuildbeta_data.json`，格式与内容不做任何修改。
- 不依赖任何 npm 包、前端框架或 Emscripten 运行时；运行时只需要浏览器 + 静态文件服务器（或 GitHub Pages）。
- 模拟在模块化 Web Worker 中按固定步长 `0.1s` 推进，主线程只渲染快照与处理输入。
- 编译器使用 [Zig](https://ziglang.org/) 自带的 Clang + wasi-libc/libc++（`zig c++ -target wasm32-wasi`），
  输出单个 `rebuildbeta.wasm`，由 `js/wasm-loader.js` 直接实例化（WASI 导入用最小桩函数满足）。

## 目录结构

```text
Game/WebGame/
├── index.html              页面入口
├── css/style.css           深色战术主题（色板取自 Gui/GuiTheme.h）
├── js/
│   ├── main.js             主控：Worker RPC、编成界面、演习控制、输入与快捷键
│   ├── worker.js           模块 Worker：执行指令并返回 JSON 快照
│   ├── wasm-loader.js      轻量 wasm32-wasi 加载器 + UTF-8 编解码辅助
│   ├── renderer.js         相机 + Canvas 2D 战场渲染（网格/舰船/战机/导弹/拦截线/特效）
│   ├── report.js           战报 DOM 渲染
│   └── format.js           数字格式化与转义
├── native/
│   ├── bridge.cpp          C++ 桥接层：把 BattleSession / BattleEffects / BattleReportView 导出为 C 接口
│   ├── build.sh            构建脚本（Linux / macOS / Git Bash / CI）
│   ├── build.ps1           Windows PowerShell 构建脚本
│   └── smoke_test.cjs      Node 冒烟测试（复用网页端 wasm 加载器跑完整演习流程）
└── wasm/                   构建产物（已加入 .gitignore，由构建脚本或 CI 生成）
    └── rebuildbeta.wasm
```

## 构建

需要 [Zig](https://ziglang.org/download/) 0.14 及以上版本（已正确加入 `PATH`，或通过环境变量 `ZIG` 指定 `zig.exe` / `zig` 路径）。

```bash
# Linux / macOS / Git Bash
bash Game/WebGame/native/build.sh

# Windows PowerShell（设置 ZIG 或确保 zig 在 PATH 中）
$env:ZIG = 'C:\path\to\zig.exe'
powershell -ExecutionPolicy Bypass -File Game\WebGame\native\build.ps1
```

产物为 `Game/WebGame/wasm/rebuildbeta.wasm`（约 390 KB）。构建参数：`-target wasm32-wasi -std=c++17 -Os -fno-exceptions -mexec-model=reactor`，
并显式导出全部 `bb_*` 桥接函数以及 `malloc` / `free` / `memory`。

构建后可用 Node 跑冒烟测试（验证读蓝图 → 编成 → 部署 → 演习 → 战报 → 重开 → 返回编成）：

```bash
node Game/WebGame/native/smoke_test.cjs
```

## 本地运行

`index.html` 需要通过 HTTP 访问（Worker / `fetch` 不能从 `file://` 加载 wasm），在仓库根目录起一个静态服务器即可：

```powershell
# 任选其一
python -m http.server 8000
npx --yes serve -l 8000 .
```

然后访问 `http://localhost:8000/Game/WebGame/`。页面会自动读取 `../rebuildbeta_data.json`；
也可以用右上角「打开本地 JSON」选择任意一份同格式蓝图（例如编辑器修改后的文件）。

## GitHub Pages 部署

`.github/workflows/pages.yml` 会在 CI 中下载 Zig、编译 wasm、运行冒烟测试，并把站点组装为：

```text
_site/
├── index.html ...            现有 Web/ 静态站（地址不变）
└── Game/
    ├── rebuildbeta_data.json
    └── WebGame/              网页版（含 wasm 产物）
```

因此原有站点地址不变，网页版地址为 `https://<用户名>.github.io/<仓库名>/Game/WebGame/`。
网页版是纯静态资源（JS + wasm + JSON），单线程 wasm + 普通 Worker，不需要 `SharedArrayBuffer`，也不需要服务器端。

## 与桌面版（C++ GUI）的对应关系

| 桌面版 | 网页版 |
|---|---|
| `Battle.h` / `Formation.h` / `Fighter.h` / `BattleReport.h` / `ShipData.h` | 原样编译进 wasm，不改逻辑 |
| `Gui/BattleSession.h` | 原样复用（仅拆分 `clampDouble` 依赖，并新增网页端需要的少量编成 API） |
| `Gui/BattleEffects.h` | 原样复用，用于记录导弹弹道、拦截线与最后已知位置 |
| `Gui/BattleReportView.h` | 原样复用，战报数据整理后序列化为 JSON |
| `Gui/BattleGuiApp.h`（Win32 + Direct2D 界面） | `index.html` + `css/style.css` + `js/main.js` |
| `Gui/BattleSceneRenderer.h` / `BattleCamera.h` / `GuiTheme.h` | `js/renderer.js`（Canvas 2D） |
| `Gui/TeamStorage.h`（Win32 文件读写） | 暂未实现队伍预设存取（后续可用 localStorage + 导入/导出文件） |

## 操作说明

编成界面：

- 左侧选择舰船蓝图，点击「加入甲方 +」/「加入乙方 +」编成双方舰队；右侧可按蓝图逐个移除或清空
- 蓝图卡片显示武器基础命中率；若武器配置了按舰级覆盖的 `hitRateByShipType`，会以 `*` 标记并在悬停提示中列出各舰级命中率
- 「示例编成」自动编入双方示例舰队（观澜级指挥母舰 ×2、凛冬级等离子巡洋舰、破阵级突防导弹巡洋舰，并为母舰装配一组玄鸟级战机），便于快速试玩
- 中间预览实时显示阵型部署；**拖动舰船到最近己方阵位可交换站位**，始终保持所选阵型
- 可分别选择甲/乙阵型（方形 / 矩形 / 圆形），调整初始最近距离（±1000 km）与共用间距（±200 km，0 为自动）
- 右侧「战机装配」：选择带机库的母舰后，将战机蓝图装配到母舰；机库不足或无 `CarrierHangar` 时拒绝并提示

演习界面：

| 操作 | 说明 |
|---|---|
| 空格 | 暂停 / 继续 |
| `1`–`5` | 切换倍速 `1x / 2x / 4x / 8x / 16x` |
| `R` | 重新开始 |
| `F` / `Home` | 恢复自动视角 |
| `V` | 开关导弹位置显示 |
| `I` | 开关拦截线显示 |
| `B` | 打开战报（演习中打开会自动暂停，返回后恢复） |
| `Esc` | 返回编成 |
| 鼠标拖拽 / 滚轮 | 平移 / 缩放视角 |

右侧实时显示双方存活舰船与结构值、最近事件流。结束后显示结果横幅，可查看战报、重新开始或返回编成。
战报包含结果统计、型号统计（输出/拦截/生存率）、击毁与取消记录、参战舰船详情以及完整事件明细。

## 当前限制

- 队伍预设保存 / 读取（桌面版 `rebuildbeta_team.json`）尚未移植，可后续用 localStorage + 文件导入导出实现
- 蓝图查看界面简化为编成左侧列表中的属性摘要；桌面版「蓝图查看」中的完整系统树暂未单独成页
- 战报、战场的文本样式为网页端重写，数值与规则与 C++ 版一致
- 必须通过 HTTP(S) 访问（不支持直接双击 `index.html`）
