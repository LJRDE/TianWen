# 天问（WenJiang / TianWen）

《天问》是一个原创架空科幻企划，包含**双星纪世界观设定文档**与基于该设定的**舰队战斗演习程序**。

> 核心设定：公元 2182—3060 年，太阳系与比邻星系相距 4.246 光年，光邮往返至少八年，舰队航程以数百年计。政令以光速追赶舰队，舰队以数百年追赶政令——这是一个“共同文明可以没有共同现在”的异步时代。

## 目录结构

```text
WenJiang/
├── Docs-文档/                 世界观设定与编年史
│   ├── 编年史/
│   │   └── 历史V0.1.md        双星纪设定与编年史（2182—3060）
│   └── 势力信息/
│       ├── README.md          势力总览
│       └── <势力名>/势力信息.md
├── Game/                      舰队战斗演习程序（C++ / Win32 / Direct2D）
│   ├── README.md              战斗模型、数据格式与操作说明
│   ├── ReBUildBeta_1.cpp      图形化程序入口
│   ├── *.h                    战斗、编成、战报、渲染等模块
│   ├── rebuildbeta_data.json  舰船 / 战机蓝图数据
│   ├── rebuildbeta_editor.html 可视化数据修改工具
│   ├── rebuildbeta_team.json  队伍预设（运行时数据）
│   └── WebGame/               网页版（C++ 核心编译为 WebAssembly + Canvas 2D 界面）
├── Web/                       静态网页（可直接打开 index.html）
│   ├── index.html             页面入口
│   ├── style.css              站点样式
│   ├── app.js                 路由与交互
│   ├── data.js                自动生成的站点数据
│   └── build.mjs              站点数据构建脚本
├── LICENSE                    专有许可证
└── .gitignore
```

## 文档

- [历史V0.1.md](./Docs-文档/编年史/历史V0.1.md)：世界观基础设定、物理条件、政治地理、主要势力、社会制度、舰级谱系与五卷编年史。
- [势力总览](./Docs-文档/势力信息/README.md)：日域联邦内外九大势力的定位与索引。

## 静态网页

`Web/` 是一个零依赖的静态站点，用于浏览编年史与九大势力信息：

- **首页**：双星纪概览、五卷编年史快捷入口、九大势力卡片；
- **编年史**：全文阅读，事件以时间线卡片呈现，右侧提供本页目录与滚动高亮；
- **势力总览**：九大势力索引，内部链接可直接跳转到对应势力页；
- **势力详情**：势力定位、介绍、上一势力 / 下一势力切换；
- 响应式布局、移动端侧边栏、阅读进度条与回到顶部。

直接用浏览器打开 `Web/index.html` 即可（数据已内嵌在 `Web/data.js`，无需本地服务器）。修改 `Docs-文档` 下的 Markdown 后，运行以下命令重新生成站点数据：

```powershell
node Web/build.mjs
```

`Web/` 为纯静态目录，也可直接托管到 GitHub Pages 等静态托管服务。仓库已包含 GitHub Actions 工作流 [.github/workflows/pages.yml](./.github/workflows/pages.yml)：在 GitHub 仓库的 **Settings → Pages → Build and deployment → Source** 选择 **GitHub Actions** 并运行该工作流，即可发布到 `https://<用户名>.github.io/<仓库名>/`。

## 演习程序

`Game/` 是一个基于 Direct2D 的舰队战斗演习与战报查看程序，支持：

- 从蓝图数据编成甲、乙双方舰队，自定义阵型、初始距离与间距；
- 为母舰装配战机编组，支持挂载式与载弹式战机流程；
- 按固定步长推进战斗，实时演播舰船、导弹、战机、拦截线与爆炸特效；
- 查看战斗结果、型号统计、单舰详情与完整事件明细；
- 使用 `rebuildbeta_editor.html` 可视化编辑 `rebuildbeta_data.json`。

详细机制、数据格式与操作说明见 [Game/README.md](./Game/README.md)。

### 编译

使用 MSVC：

```powershell
cd Game
cl .\ReBUildBeta_1.cpp /utf-8 /EHsc /Fe:test.exe
```

Direct2D / DirectWrite / User32 / GDI32 通过 `#pragma comment(lib, ...)` 自动链接，无需额外依赖。编译产物（`*.exe`、`*.obj` 等）已被 `.gitignore` 忽略。

### 数据修改工具

双击 `Game/打开数据修改工具.bat`，或将 `Game/rebuildbeta_data.json` 拖入 `Game/rebuildbeta_editor.html`，即可在浏览器中可视化编辑舰船与战机蓝图。

### 网页版（WebGame）

`Game/WebGame/` 把同一套 C++ 战斗核心（`Battle.h`、`BattleSession.h` 等）用 Zig（Clang + wasi-libc）编译成 wasm32-wasi 模块，
界面与战场渲染由 HTML/CSS + Canvas 2D 实现，仍读取 `Game/rebuildbeta_data.json` 且不修改其格式。

- 静态资源，可直接托管到 GitHub Pages，访问路径为 `https://<用户名>.github.io/<仓库名>/Game/WebGame/`
- 先安装 Zig 0.14+，再运行 `bash Game/WebGame/native/build.sh` 或 `powershell -File Game/WebGame/native/build.ps1` 生成 `wasm/rebuildbeta.wasm`
- 本地用任意静态服务器打开（例如仓库根目录 `python -m http.server 8000` 后访问 `http://localhost:8000/Game/WebGame/`）
- `.github/workflows/pages.yml` 已包含下载 Zig、构建 wasm、冒烟测试与组装站点的步骤

详细说明见 [Game/WebGame/README.md](./Game/WebGame/README.md)。

## 许可证

本项目采用限制性专有许可证：**不可商用、不可转载、不可分支**，不是开源许可证。完整条款见 [LICENSE](./LICENSE)。
