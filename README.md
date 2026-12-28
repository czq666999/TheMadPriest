# TheMadPriest（蛊道 3D 俯视角 ARPG — UE 5.8 C++ / GAS / Listen Server）

> 基于 **Unreal Engine 5.8.4** 开发的 3D 俯视角仙侠动作 RPG 联机 Demo（灵感源自《蛊真人》），采用 **C++ 核心架构 + GAS 技能系统 + FastArray 增量网络复制 + Behavior Tree / 战术包抄 AI + Actor 对象池 + 异步资源加载**，支持单人游玩与 Listen Server 局域网/直连多人联机。

---

## 一、核心技术亮点与实测指标

| 模块 | 技术方案 | 实测 / 量化结果 |
|---|---|---|
| **C++ 核心底座** | 45 个源码文件，覆盖 GAS / Account / Game / Inventory / AI / Combat / Core / Save / Data | **4,190 行**自定义 C++，UE 5.8 编译 **0 Error / 0 Warning** |
| **GAS 技能与战斗** | `UGuAbilitySystemComponent` + `UGuAttributeSet` + `UGuDamageExecCalc` + `GameplayCue` | 6 蛊虫技能 + 2 复合杀招 + 3 段 Montage 普攻 + 服务器权威死亡/3 秒自动重生 + 二转合炼 |
| **账号认证与联机切世界** | `UGuAccountSubsystem` + `AMadPriestGameModeBase`（`PreLogin`/`PostLogin`/`Logout`） | 加盐哈希注册/登录、防同账号重复在线、单人/好友/多人世界无缝切换与退出自动存读档 |
| **增量网络复制** | `UGuInventoryComponent`（双 `FFastArraySerializer`）+ 衰减 5 Hz 节流 | 持续衰减服务端回调 **123 → 8（-93.5%）**；同帧双人抢蛊竞态 **1 / 0 原子判定** |
| **对象池与异步加载** | `UGuPoolSubsystem`（`UWorldSubsystem`）+ `UGuAssetAsyncSubsystem`（`FStreamableManager`） | 预热后 **22 次复用、0 次额外 SpawnActor**；软引用异步加载 + 弱引用/切图安全守卫 |
| **AI 与俯视角透视** | C++ `MadPriestAIController` + BT 节点 + `AGuAOEWarningActor` + `UCameraOcclusionComponent` | 双兽包抄（90 cm → **347.4 cm**）；Boss 0.26 s 切目标 + 红圈预警；MPC 世界空间圆形透视窗 |

---

## 二、系统架构图

```mermaid
flowchart TB
    subgraph Client["客户端（Local Player / UI）"]
        PC["BP_TopDownController<br/>输入 / 锁定 / Server RPC"]
        UI["UMG 事件驱动 UI<br/>WBP_CombatHUD / Inventory / Refining / Workbench / Elder"]
    end

    subgraph Server["权威服务端（Listen Server / Standalone）"]
        Char["AMadPriestCharacterBase<br/>ASC(Mixed) + 死亡状态机 + 存读档"]
        GAS["GAS 子系统<br/>UGuAttributeSet / UGuDamageExecCalc<br/>6 技能 + 2 杀招 + 3 段普攻 + GameplayCue"]
        Inv["UGuInventoryComponent<br/>双 FastArraySerializer + 5Hz 衰减节流<br/>空窍容量 / 心神格 / 1→2 转突破"]
        AI["AI 行为树<br/>MadPriestAIController<br/>BT_WildBeast(包抄) / BT_MountainBoss(红圈 AOE)"]
        Core["引擎级子系统<br/>UGuPoolSubsystem(对象池)<br/>UGuAssetAsyncSubsystem(异步加载)"]
    end

    PC -- "Reliable Server RPC" --> Char
    Char --> GAS
    Char --> Inv
    GAS -- "SetByCaller / ExecCalc" --> Char
    GAS -- "GameplayCue 多播" --> Client
    Inv -- "FastArray NetDeltaSerialize" --> UI
    Char -- "OnHealth / Essence Delegate" --> UI
    AI -- "AGuAOEWarningActor(时间戳同步)" --> Char
    GAS --> Core
    UI --> Core
```

---

## 三、核心玩法与操作指南

| 按键 | 功能 | 说明 |
|---|---|---|
| **左键** | 移动 / 交互 | TopDown 点击寻路移动 |
| **右键** | 近战三连段 | GAS Montage 三连击（8 → 10 → 16 伤害，1.25 s 连段窗口） |
| **鼠标中键** | 智能锁定 | 鼠标指向 ±45° 扇形内 900 cm 自动锁定（Boss 优先加权） |
| **滚轮** | 镜头缩放 | 600 ~ 1400 cm 平滑缩放 |
| **F / R** | 野外交互 | 靠近野生蛊：`[F]` 抓取入袋 / `[R]` 就地打坐炼化（含 QTE）；靠近药草/工作台/长老：`[F]` 采集或对话 |
| **Tab** | 储物袋与空窍 | 四页签（未炼化 / 已炼化 / 空窍 / 杂物材料），支持喂食、治疗、入窍与使用恢复药 |
| **1** | 月光蛊（月刃） | 瞬发远程气刃，可被强化为「强化月光蛊」 |
| **2** | 玉皮蛊（护体） | 5 秒 40% 减伤光罩，持续占用 1 格心神 |
| **3** | 杀招·裂月玉盾 | 双蛊联动（月光+玉皮），占用 2 格心神，85% 基础成功率（受损蛊降概率，失败触发反噬） |
| **Left Shift** | 疾风蛊（闪避） | C++ RootMotion 位移 + 0.45 s 无敌帧（`State.Invulnerable`，可无伤躲 Boss 红圈） |
| **4** | 生机蛊（疗伤） | 6 秒持续回血（`IncomingHeal` HoT） |
| **5** | 毒蛊（施毒） | 900 cm 球扫叠加 3 层持续毒伤 |
| **6** | 杀招·毒月连斩 | 二转解锁（与山寨长老突破至二转，开启「一心三用」3 格心神与 10 格空窍） |
| **Esc** | 暂停菜单 | 优先关闭已开面板，支持继续、保存进度、返回主菜单与退出 |

---

## 四、C++ 源码目录结构

```text
Source/TheMadPriest/
├── Account/
│   ├── GuAccountTypes.h                   # 认证结果枚举、世界模式与账号记录结构
│   ├── GuAccountRegistrySave.h/.cpp       # 权威账号注册表序列化
│   └── GuAccountSubsystem.h/.cpp          # 跨地图登录会话、加盐哈希校验与单人/多人世界切换
├── AI/
│   ├── MadPriestAIController.h/.cpp       # 行为树启动与黑板 HomeLocation 初始化
│   ├── BTService_UpdateGuTarget.h/.cpp    # 0.25s 索敌最近存活玩家
│   ├── BTDecorator_TargetInRange.h/.cpp   # 距离条件装饰器
│   └── BTTask_TriggerEnemyAction.h/.cpp   # 服务端权威触发敌人技能动作
├── Character/
│   └── MadPriestCharacterBase.h/.cpp      # ASC(Mixed)、死亡重生状态机、存读档、二转突破、顿帧击退与社交雷达
├── Combat/
│   └── GuAOEWarningActor.h/.cpp           # 服务器时间戳同步扩散红圈预警与范围 GAS 伤害
├── Core/
│   ├── CameraOcclusionComponent.h/.cpp    # 俯视角相机遮挡检测与 MPC 圆形透视窗驱动
│   ├── GuPoolSubsystem.h/.cpp             # UWorldSubsystem Actor 对象池（投射物/飘字）
│   └── GuAssetAsyncSubsystem.h/.cpp       # FStreamableManager 异步加载与切图安全守卫
├── Data/
│   └── GuDataTypes.h                      # FGuDefinitionRow / FKillerMoveRecipeRow（含软引用）
├── Game/
│   └── MadPriestGameModeBase.h/.cpp       # PreLogin/PostLogin/Logout 联机权威认证、防顶号与自动存读档
├── GAS/
│   ├── GuAbilitySystemComponent.h/.cpp    # 自定义 ASC（State.Dead 拦截激活）
│   ├── GuAttributeSet.h/.cpp              # Health/MaxHealth/PrimevalEssence/MaxEssence/GuMasterRank + 元属性
│   ├── GuDamageExecCalc.h/.cpp            # SetByCaller 伤害与玉皮减伤倍率结算
│   └── GuGameplayAbility_WindDash.h/.cpp  # C++ RootMotion 冲刺与无敌帧技能
├── Inventory/
│   ├── GuFastArrayTypes.h/.cpp            # 双 FFastArraySerializer 与 PostReplicatedReceive 批量广播
│   └── GuInventoryComponent.h/.cpp        # 单一数据源库存、空窍/心神、5Hz 衰减节流、制作强化与二转合炼
└── Save/
    └── GuSaveGame.h/.cpp                  # 版本化 C++ USaveGame 序列化
```

---

## 五、运行与联机说明

1. **直接运行打包版**：打开 `Packaged/Windows/TheMadPriest.exe`，进入主菜单。
2. **双人本地联机测试**：
   - 窗口 A 点击 **「创建房间 (Listen Server)」**（监听 `7777` 端口）。
   - 再启动一个 `TheMadPriest.exe`（窗口 B），保持默认地址 `127.0.0.1`，点击 **「加入房间」** 即可联机体验同步战斗、双人抢蛊、Boss 切目标与红圈预警。
3. **从源码构建**：需要 Unreal Engine 5.8 + Visual Studio 2022（Windows 10/11 SDK），右键 `TheMadPriest.uproject` 生成工程文件或直接运行 `Build.bat`。
   > 注：遵循 Fab 资产许可协议，第三方场景美术包（如 `Singapore_Canal` 等）未随代码仓库分发；克隆后可直接打开 `/Game/TopDown/Lvl_DemoSlice` 运行完整玩法，或自行在 Fab 免费导入对应环境资产包后打开 `Lvl_GuVillage`。
