# RebuildBeta 重构框架文档

本文档描述当前 `RebuildBeta/` 中的战斗模型、数据格式、部署规则、构建方式和已知简化项。

## 1. 文件结构

| 文件 | 说明 |
|---|---|
| `Unit.h` | 弹药、导弹、单元、武器、机库、雷达、锁定目标等定义 |
| `System.h` | 系统基类及装甲/动力/感知/指挥/仓储系统 |
| `ReBuildBeta_1.h` | 舰船、舰队、已发射导弹、运行时状态 |
| `Fighter.h` | 战机及护航艇/无人机派生类 |
| `BattleZone.h` | 平面坐标、作战区块、距离计算 |
| `Event.h` | 事件类型与事件结构 |
| `EventStream.h` | 事件流容器与按时间排序 |
| `Battle.h` | 战斗主循环、索敌、锁定、攻击、伤害、沉没、结算 |
| `Formation.h` | 指挥舰阵型部署、合法性检查、初始距离二分搜索 |
| `BattleReport.h` | 战报输出与事件明细 |
| `ShipData.h` | 舰船/战机数据 JSON 序列化、读取、查看、交互创建 |
| `ReBuildBeta_1.cpp` | 图形化程序入口（Win32 窗口 + Direct2D） |
| `Gui/D2DTypes.h` | 颜色、矩形、坐标辅助与类型定义 |
| `Gui/TextUtil.h` | UTF-8/UTF-16 转换与数字格式化 |
| `Gui/D2DRenderer.h` | Direct2D + DirectWrite 封装（画刷、文字、基础图元） |
| `Gui/GuiTheme.h` | 深色主题配色与布局常量 |
| `Gui/UiControls.h` | 立即模式按钮、命中检测、进度条等基础控件 |
| `Gui/BattleCamera.h` | 世界坐标与屏幕坐标转换、自动适配、平移、缩放 |
| `Gui/BattleEffects.h` | 单位最后已知位置记录与包围盒计算 |
| `Gui/BattleSceneRenderer.h` | 战场渲染：网格、舰船、战机、导弹/鱼雷实时位置、拦截线与攻击/爆炸特效 |
| `Gui/BattleReportView.h` | 战报数据整理：统计、击毁/拦截记录、幸存舰船与事件明细 |
| `Gui/BattleSession.h` | 演习编成、部署、启动、暂停、倍速与固定步长推进 |
| `Gui/TeamStorage.h` | 多队伍配置 JSON 序列化/摘要列表与 `rebuildbeta_team.json` 独立文件读写 |
| `Gui/BattleGuiApp.h` | 窗口消息循环、主菜单与演习界面布局 |
| `Ships.h` | 预留空头文件 |
| `rebuildbeta_editor.html` | 单文件可视化数据修改工具，直接编辑 `rebuildbeta_data.json` |
| `打开数据修改工具.bat` | 双击用默认浏览器打开修改工具 |
| `README.md` | 本文档 |

数据文件位于仓库根目录：

```text
rebuildbeta_data.json
```

## 2. 编译与运行

使用 MSVC（Direct2D/DirectWrite/User32/GDI32 通过 `#pragma comment(lib, ...)` 自动链接，无需额外依赖）：

```powershell
cl .\ReBUildBeta_1.cpp /utf-8 /EHsc /Fe:test.exe
```

程序为 Windows 图形子系统，不显示控制台窗口。已编译产物：

```text
RebuildBeta/test.exe
```

程序启动时依次尝试读取：

```text
rebuildbeta_data.json
../rebuildbeta_data.json
../../rebuildbeta_data.json
<程序目录>/rebuildbeta_data.json
```

### 2.1 数据修改工具

无需编译，直接双击 `打开数据修改工具.bat`（或 `rebuildbeta_editor.html`），推荐使用 Edge / Chrome：

1. 点击「打开文件」或将 `rebuildbeta_data.json` 拖入页面。
2. 在左侧选择舰船 / 战机，可视化修改基础属性、系统、武器、弹药、导弹、雷达与索敌序列；右侧实时显示攻击间隔、单次齐射仓储消耗、齐射伤害等推导值。
3. 顶部「JSON 源码」标签页可直接批量编辑 JSON，应用时会做语法检查与字段规范化。
4. 点击「保存」写回文件（通过文件选择器打开的文件可直接覆盖保存；否则弹出另存为对话框或下载新文件）。支持 Ctrl+S、撤销 / 重做、自动缓存草稿与校验提示。
5. 「校验」会检查枚举越界、比例范围、仓储容量不足、导弹巡航速度为 0 等常见问题；错误汇总不影响导出，但建议修正后再保存。

主菜单：

```text
1. 单人游戏      （暂未开放）
2. 服务器游戏    （暂未开放）
3. 演习          （编成舰队并观看战斗演播）
4. 战机装配      （为舰船机库配备战机编组）
5. 蓝图查看      （查看舰船与战机蓝图数据）
退出游戏
```

主菜单支持鼠标点击、`↑/↓` 选择、`Enter` 确认、`1-5` 快捷选择、`F11` 切换全屏。

战机装配：

- 可从主菜单「战机装配」或演习编成界面顶部的「战机装配」按钮进入
- 左侧列出甲/乙双方当前编成的舰船及机库占用（`已装配 / 容量`），点击选择母舰
- 右侧列出所有战机蓝图及其编组、机库占用、弹药、轮数、速度、攻击距离与武器
- 点击「装配到母舰 +」将一组战机编入选中母舰的机库；机库容量不足或母舰没有 `CarrierHangar` 时拒绝并提示
- 点击「卸下一组 −」移除该母舰最后装配的一组战机
- 编成阶段重新构建演习时会按装配表生成战机并绑定运行时 `motherShipId`；同一舰船蓝图多艘编入时按 #1、#2 区分

演习界面：

- 左侧选择舰船蓝图，点击「加入甲方 +」或「加入乙方 +」编成双方舰队（舰船数量无上限）
- 顶部「战机装配」按钮可打开战机装配界面
- 顶部「保存队伍」/「读取队伍」按钮支持在程序目录的 `rebuildbeta_team.json` 中保存多支队伍预设：点击「保存队伍」可选择覆盖已有队伍或「保存为新队伍」（自动命名为 `队伍 1`、`队伍 2`…），点击「读取队伍」可在列表中选择任意一支读取或删除；保存内容包括双方舰船型号与数量、战机装配表、双方阵型选择、初始最近距离与共用间距；读取时优先按蓝图名称匹配，数据顺序变化后仍可识别
- 可调整初始最近距离与共用间距（`0/自动` 使用蓝图默认间距）
- 每个舰队可独立选择「矩形」或「圆形」阵型
- 编成有效时战场实时显示阵型预览；在预览中拖动舰船可自由调整站位，
  系统会自动吸附到最近的己方阵位并与占用该阵位的舰船交换，始终保持矩形或圆形阵型
- 右侧在编成阶段显示当前蓝图的武器/结构详情
- 点击「开始演习」进入战斗演播；界面支持：
  - 空格暂停/继续
  - 速度 `1x / 2x / 4x / 8x / 16x`（快捷键 `1-5`）
  - `R` 重新开始、`F`/`Home` 恢复自动视角
  - 鼠标拖拽平移、滚轮缩放、`F11` 全屏
  - 右侧实时显示双方舰船结构值、存活数量与最近事件流
  - 战场右上角可自由开关「导弹位置」与「拦截线」（快捷键 `V` / `I`）
  - 「导弹位置」只显示飞行中的导弹/鱼雷实时位置，不保留历史轨迹
  - 拦截武器命中产生蓝线，击毁导弹/鱼雷产生红线，线条短暂显示后淡出消失
  - 战斗模拟由独立线程按固定步长推进，UI 线程负责 Direct2D 渲染，通过互斥锁同步状态
- 演习进行中、暂停或结束后均可点击顶部「战报」/「查看战报」直接打开战报（快捷键 `B`）
- 战报界面包含：
  - 结果横幅：甲/乙双方分别显示存活/损失、击杀、拦截、对舰/防空输出、承受伤害、阵型与型号构成
  - 原主程序风格的事件统计条与结束时间
  - 甲、乙双方左右分栏的型号统计：总对舰输出、防空输出、拦截数量、被拦截率、生存率及双方总计
  - 击毁/取消记录
  - 按甲、乙分组的参战舰船列表，点击任意舰船可查看其详细信息（结构值、输出、拦截、导弹、存活时长、生存时间占比、武器配置等）
  - 可滚动的完整事件明细（格式参考原控制台主程序：来源/目标/目标导弹事件/武器/弹药仓储）
  - 支持滚轮滚动，Esc 关闭详情或返回演习

蓝图查看：

- 列出全部舰船与战机蓝图
- 右侧展示基础属性、战机属性、系统、武器弹药、导弹、雷达与指挥/仓储等详细信息
- 支持滚轮、方向键 / `W` `S` 切换与 `Esc` 返回主菜单

## 3. 数据模型

### 3.1 舰船 `Ship`

核心字段：

- `ShipID id`：自动生成的唯一 ID
- `name`、`ShipType type`、`ShipModel model`
- `commandValue`：指挥值
- `Position2D position`：平面坐标
- `alive`
- `radarShielding`：雷达屏蔽概率
- `stealthAbility`：隐身能力
- `attackTimeReduction`：攻击时间缩减
- `maxStructure`、`currentStructure`
- `actionTimer`、`ShipState state`
- `Fleet* fleet`
- `systems`：`vector<unique_ptr<System>>`

结构值通过 `ensureStructureInitialized()` 在战斗中自动从 `ArmorSystem::shipStructure` 初始化。

运行时状态 `ShipState`：

```text
Idle
Locking
Launching
Outbound
Attacking
Cooldown
Reloading
Returning
Resupplying
```

### 3.2 舰队 `Fleet`

- `ShipID commandShipId`：指挥舰 ID
- `Position2D anchor`：舰队锚点
- `ships`：`unordered_map<ShipID, unique_ptr<Ship>>`，只保存活动舰船
- `fighters`：活动战机列表
- `launchedMissiles`：已发射导弹列表
- `removedShips`：已沉没对象，保留到战斗结束后清理

沉没时对象从活动列表移入 `removedShips`，不会立即销毁；战斗结算后调用 `cleanupRemoved()` 清理。

### 3.3 系统类型

- `ArmorSystem`：结构值与动能/热能/光学抗性
- `PowerSystem`：舰船速度（当前未接入普通舰船移动）
- `PerceptionSystem`：
  - 降低被鱼雷/导弹命中率
  - 降低被激光命中率
  - 降低被轨道炮/离子命中率
  - `radars`：雷达列表
- `CommandSystem`：
  - 阵型类型 `FormationType`
  - 默认间距 `defaultSpacing`
  - 阵型文字 `formationText`
- `StorageSystem`：仓储容量上限与当前仓储值

### 3.4 单元与武器

`Weapon` 核心字段：

- `name`、`count`、`ammoPerAttack`
- `ammoData`、`missileData`
- `cooldownTime`、`attackTime`、`reloadTime`、`chargeTime`、`lockTime`
- `range`、`antiAir`
- `hitRate`：基础命中率（0~1）
- `hitRateByShipType`：按目标舰级覆盖的命中率，6 项依次对应驱逐舰、护卫舰、巡洋舰、航空母舰、战列巡洋舰、战列舰；`null` 或负数表示沿用 `hitRate`
- `targetSequence`：固定索敌优先级
- `lockState`、`lockTimer`、`lockedTarget`、`lockList`、`attackTimer`

攻击间隔：

```text
冷却 + 充能/装弹 + 攻击时间 × (1 - attackTimeReduction)
```

其中充能/装弹取 `chargeTime > 0 ? chargeTime : reloadTime`。

### 3.5 弹药与导弹

`ammo` 字段：

- `ammoType`：导弹/鱼雷/等离子体/激光/微波/轨道炮
- `thermalDamage`、`kineticDamage`、`lightDamage`、`armorPiercingDamage`
- `storageValue`：每枚弹药仓储值

`Missile` 继承 `ammo`，额外包含：

- `name`、`type`（重型/大/中/小）
- `structureValue`：弹体结构值
- `stealthAbility`、`radarShielding`、`cruiseSpeed`

### 3.6 雷达

`Radar` 字段：

- `name`
- `radarType`：`AntiShip` / `AntiAir` / `General`
- `anchorAbility`：锚定能力 E
- `anchorDistance`：锚定距离

雷达类型规则：

- 反舰：只能锚定舰船
- 防空/通用：可锚定舰船、战机、导弹

## 4. 阵型部署

实现位于 `Formation.h`。

### 4.1 指挥舰

- 舰队必须指定 `commandShipId`
- 阵型由该指挥舰的 `CommandSystem::formationType` 决定
- 指挥舰拥有多个 `CommandSystem` 时，优先采用配置了 `defaultSpacing` / `formationText` 或非方形阵型的系统
- 未指定或指挥舰无指挥系统时部署失败并返回原因

### 4.2 间距

优先级：

1. 指定 `--d` / `spacingOverrideSet`：双方共用同一间距
2. 否则每方取舰队所有蓝图默认间距最大值
   - 优先所有指挥系统中最大的 `CommandSystem::defaultSpacing`
   - 否则从 `formationText` 中“间距”后的数字解析
   - 都没有时：圆环默认 `4000`，其余默认 `1200`

当前导入蓝图默认均为 1200 km（观澜级综合信息巡洋舰的密集化指挥系统默认圆环 / 800 km）。

### 4.3 阵型生成

- 方形：`ceil(sqrt(n))` 为边长，逐行填槽，按已占槽位重心居中后乘间距
- 矩形：`floor(sqrt(n))` 为行数，列数容纳全部舰船，逐行填槽，按重心居中
- 圆环：
  - 首舰在圆心
  - 第 k 环半径 = `k × spacing`
  - 每环容量取相邻两舰弦长不小于间距的最大值
  - 环上均匀分布

### 4.4 合法性检查

输出记录（不中止战斗）：

- 任意两舰距离是否小于间距
- 坐标是否重复
- `minDistance`

### 4.5 双方位置与初始距离

- 甲方锚点 `(0, 0)`
- 乙方锚点 `(anchorDistance, 0)`，整体平移不镜像
- `initialDistance` 默认 `12000` km，指双方最近两舰净距
- 使用二分法求最小 `anchorDistance`

参数解析支持：

```text
--d <value> / --d=<value>
--distance <value> / --distance=<value>
```

## 5. 战斗机制

### 5.1 每帧顺序

`Battle::tick(deltaTime)`：

1. `currentTime += deltaTime`
2. 自动初始化结构值
3. `updateWeapons()`
4. `updateFighters()`
5. `processPendingDamage()`
6. 事件流按时间排序
7. 胜负结算

### 5.2 索敌

`selectTarget()`：

- 按 `targetSequence` 逐级查找
- 每级选择距离最近目标
- 支持敌方舰船、空中战机/护航艇/无人机、已发射导弹/鱼雷
- 防空武器检查 `range`，反舰武器当前不做射程限制
- `targetSequence` 为空时自动选择最近敌方舰船
- 同一舰船的多门防空武器不会锁定相同目标：已被本舰其他防空武器锁定（`Locking`/`Locked`）的舰船、战机或导弹会被跳过，并改选下一个满足条件的最近目标

### 5.3 锁定与锚定

锁定与锚定合并为一次概率判定：

```text
锁定+锚定概率 = min(1, X × E / L)
```

- `X`：目标雷达屏蔽概率
- `L`：目标隐身能力
- `L <= 0` 时概率为 1
- `E`：发起方自身雷达中，满足以下条件的最大 `anchorAbility`：
  - 雷达类型可以锚定该目标
  - 目标在 `anchorDistance` 内

流程：

1. 武器选择目标，进入 `Locking`
2. 累计 `lockTime`
3. 到期进行一次概率判定
4. 成功进入 `Locked`
5. 失败清空目标并重新索敌，重新等待 `lockTime`
6. `Locked` 期间目标失效则解除锁定

战机使用自身系统内的雷达计算 `E`。

### 5.4 攻击与仓储

武器在 `Locked` 状态按攻击间隔产生一次 `Attack` 事件，随后按发拆分：

```text
单次攻击发数 = 武器数量 count × ammoPerAttack
```

每一发都独立生成一条 `Damage` / `Miss` 事件并独立判定命中、独立结算护甲；导弹/鱼雷武器每一发对应一枚独立 `LaunchedMissile`，可被分别拦截。

单次发射仓储消耗：

```text
武器数量 × ammoPerAttack × ammo.storageValue
```

- 仓储不足时武器不能攻击
- 有 `StorageSystem` 时扣除对应 `currentStorage`
- 同一次攻击中各发伤害为单发弹药数值，不再乘以发数

### 5.5 导弹

导弹武器发射时按发记录 `LaunchedMissile`（每发一枚，拥有独立的 `damageEventId` 与结构值）：

- `speed`
- `structureValue`
- `launchTime`
- `damageEventId`
- `sourcePosition`：发射舰位置快照
- `targetPosition`：目标位置快照

飞行时间：

```text
非导弹/鱼雷：0
导弹/鱼雷：距离 / cruiseSpeed
```

导弹当前位置通过发射时位置快照线性插值得到，不依赖舰船当前是否存活。

### 5.6 命中率

```text
命中率 = 武器基础命中率 × (1 - 命中率降低 - 闪避率)
```

- 武器基础命中率在生成伤害事件时确定并写入 `Event::baseHitRate` 快照：
  - 攻击舰船时，若目标舰级在武器 `hitRateByShipType` 中配置了值（≥ 0），使用该值；否则使用武器 `hitRate`
  - 攻击导弹/鱼雷或战机（`ShipType::Unknown`）时使用武器 `hitRate`
  - 导弹/鱼雷到达目标时仍使用发射时快照的命中率，不受中途状态变化影响
- 最终命中率会被限制在 `[0, 1]`
- 命中率降低来自目标 `PerceptionSystem`，按弹药类型选择
- 目标为导弹时闪避率 = `radarShielding + stealthAbility × 0.01`
- 每发独立进行命中判定，未命中产生该发对应的 `EventType::Miss`（沿用其伤害事件 ID）

### 5.7 伤害结算

装甲系统：

- 动能：`max(0, 原始 - 动能抗性)`
- 热能：`原始 × (1 - 热能抗性)`
- 光学：`原始^(1 - 光学抗性) × (1 - 热能抗性)`
- 无视护甲：直接结算

生命值归零后：

- 调用 `Ship::sink()`
- 移入 `Fleet::removedShips`
- 产生 `DestroyShip` 事件

### 5.8 防空拦截

- 防空武器可锁定已发射导弹/鱼雷
- 同一舰船的多门防空武器不会锁定相同目标（导弹/鱼雷或舰船/战机），会自动改选其他可锁定目标
- 防空武器按发拆分，每发命中分别削减目标 `LaunchedMissile::structureValue`
- 导弹结构值归零：
  - 移除导弹
  - 移除该导弹对应的待结算伤害事件
  - 产生 `Cancelled` 事件

### 5.9 事件类型

- `Damage`：伤害
- `Miss`：未命中
- `Attack`：攻击
- `LaunchAircraft`：放飞战机
- `DestroyShip`：击毁舰船
- `Cancelled`：被取消

事件包含：

- `EventID id`
- `type`、`time`
- `sourceShipId`、`targetShipId`
- `targetMissileEventId`
- `weaponName`
- `damageData` 弹药快照
- `missileSnapshot` 导弹快照

### 5.10 战斗结算与清理

- `Fleet::allSunk()` 只看活动普通舰船，不计战机
- 一方全沉/双方全沉产生胜负或平局
- 结算后清理 `removedShips`
- `Battle::start()` 会重置时间、事件流、伤害队列、已发射导弹、舰船/战机运行时状态与武器锁定状态

## 6. 战机

`Fighter` 继承 `Ship`。

字段：

- `fighterType`：`Mounted` 挂载式 / `Loaded` 载弹式
- `targetCategory`：被锁定时匹配类型：战机/护航艇/无人机
- `groupCount`、`hangarCostPerGroup`
- `flightSpeed`、`launchTime`、`resupplyTime`、`attackRange`
- `targetSequence`
- `ammoCount`、`attackRounds`
- `motherShipId`
- `lockedTarget`、`lockTimer`、`remainingRounds`、`remainingAmmo`
- `motherLost`、`motherLastPosition`

派生类：

- `Fighter` → `targetCategory = "战机"`
- `EscortBoat` → `targetCategory = "护航艇"`
- `Drone` → `targetCategory = "无人机"`

### 6.1 流程

挂载式：

```text
锁定 → 出仓 → 飞行 → 攻击一轮 → 返航 → 补给 → 出仓
```

载弹式：

```text
锁定 → 出仓 → 飞行 → (攻击 → 冷却 → 装弹/充能) × n → 返航 → 补给 → 出仓
```

### 6.2 攻击位置

以目标为圆心、`attackRange` 为半径的圆上，距离母舰最近的点：

```text
d = hypot(母舰.x - 目标.x, 母舰.y - 目标.y)
攻击点 = 目标 + (母舰 - 目标) × attackRange / d
```

### 6.3 约束

- 母舰没有 `CarrierHangar` 不能搭载/放飞战机
- 战机出击后仍占用母舰机库容量
- 无武器战机留在机库，不锁定目标
- 战机攻击消耗弹药：
  ```text
  Σ(武器 count × ammoPerAttack)
  ```
- 补给不修复结构值
- 补给消耗母舰仓储值
- 战机可锁定舰船、战机、导弹
- 母舰沉没后：
  - 战机完成当前打击
  - 返航到母舰最后位置停留
  - 仍属于舰队但不再参战
  - 可被击毁
- 战机自身 `attackTimeReduction` 与母舰机库 `attackTimeReduction` 叠加

## 7. 数据文件 JSON 格式

顶层：

```json
{
  "version": 1,
  "ships": [ ... ],
  "fighters": [ ... ]
}
```

舰船对象包含：

- `kind`: `"ship"` / `"fighter"`
- 基础属性
- `systems` 数组

系统对象包含：

- `kind`: `Armor` / `Perception` / `Power` / `Command` / `Storage` / `System`
- 系统公共字段
- 派生字段
- `units` 数组

武器 `kind = "Weapon"` 包含：

- `ammo` 对象
- `missile` 对象
- 基础武器字段
- `hitRate`：基础命中率（0~1）
- `hitRateByShipType`：长度为 6 的数组，依次对应驱逐舰、护卫舰、巡洋舰、航空母舰、战列巡洋舰、战列舰；每项为 0~1 的数值或 `null`（继承 `hitRate`）
- `targetSequence`：二维数组

雷达在 JSON 中作为 `kind = "Radar"` 单元保存；加载器会将其放入 `PerceptionSystem::radars`。

## 8. 图形化演习流程

1. 启动程序进入主菜单
2. 选择「演习」
3. 左侧选择舰船蓝图并分别加入甲方、乙方（首个带 `CommandSystem` 的舰船自动作为指挥舰）
4. （可选）点击「战机装配」为带机库的舰船配备战机编组
5. （可选）点击「保存队伍」将当前编成保存为新队伍或覆盖已有队伍，之后可在「读取队伍」列表中选择读取或删除
6. 使用步进按钮调整初始最近距离与共用间距，为双方选择矩形/圆形阵型
7. 实时预览阵型部署与合法性检查结果；拖动舰船可在合法阵位间交换站位
8. 点击「开始演习」按固定步长 `0.1s` 推进战斗
9. 观察战场动画与右侧事件流；可暂停、切换倍速、平移缩放视角
10. 直到：
    - 一方获胜/平局
    - 超过 120 秒双方均未造成伤害，自动停止并显示未分胜负
11. 结果显示在战场中央，可「查看战报」「重新开始」或「返回编成」
12. 战报可随时从顶部按钮直接打开，支持型号统计与单舰详情查看

## 9. 当前简化与待办

- 普通舰船不移动，`PowerSystem::shipSpeed` 尚未参与移动
- `CommandSystem` 的阵型已用于部署，但圆形作战/密集布阵/间距下降等旧字段未参与战斗计算
- 武器攻击已按 `count × ammoPerAttack` 拆分为多发独立伤害/命中事件与独立导弹，每发分别结算命中、护甲与拦截
- 随机数种子固定为 `123456789u`，暂不支持回放种子配置
- 战机通过「战机装配」按机库容量编入母舰：每个装配项对应一组战机（`hangarCostPerGroup` 占用机库），`groupCount` 目前为展示/固定编组数量，未拆成多架独立战机单位
- 图形化已实现 Direct2D 演习界面、战报查看与蓝图查看；单人游戏与服务器游戏暂未开放
- 事件系统是指令式事件记录 + 待结算伤害列表，没有统一事件消费/回放机制
