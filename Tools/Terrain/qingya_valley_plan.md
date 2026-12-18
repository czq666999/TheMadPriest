# 青崖谷 · 武侠山水开放区域 实施方案

目标：在 `TheMadPriest` 里做一块约 **2.0 km × 2.0 km（≈4 km²）** 的写实武侠山水区域 `Lvl_QingyaValley`，走燕云十六声这类作品的技术路线：**Landscape + PCG 程序化植被 + Water 水体 + Lumen/体积雾 + World Partition**。只用免费资源，缺的部分用程序化或白模补上。现有玩法（GAS、联机、AI、存档）全部沿用。

> [!IMPORTANT]
> 定位是"同一技术路线的高质量纵切片"，不是 3A 量级的开放世界。俯视角下远景看得少，美术投入优先放在**地表、植被密度、雾和光**这些俯视下最显眼的地方。

## 一、区域布局（已由脚本生成）

| 区域 | 位置 | 作用 |
|---|---|---|
| 青崖山寨 | 西南高台（约 77 m） | 出生点、工作台、山寨长老、木桩 |
| 竹林山道 / 竹海 | 中西部河畔 | 野生月光蛊、野兽 |
| 镜湖 | 北部山间（约 37 m） | 湖畔栈道、月光蛊 |
| 云台古寺 | 西北山巅 | 观景台、野生玉皮蛊 |
| 渡口村 | 中部河谷台地（约 16 m） | 村落、渡口、集市 |
| 茶山梯田 | 东北 | 药草采集 |
| 断崖峡谷 | 东南环形峭壁，北侧唯一入口 | Boss 战场 |
| 河流 | 西→东贯穿，3 座桥 | 古桥 / 石桥 / 竹桥连接 4 条道路 |
| 四周山脉 | 边缘 | 天然边界，不用空气墙 |

生成器：[generate_qingya_valley.py](file:///z:/UE_demo/CrazyGu/TheMadPriest/Tools/Terrain/generate_qingya_valley.py)，输出目录 `TheMadPriest/Tools/Terrain/Output/`：

| 文件 | 用途 |
|---|---|
| `Heightmap_2017.png` / `.r16` | 16 位高度图，Landscape 导入用 |
| `Weight_Grass/ForestFloor/Rock/RiverPebble/Path.png` | 5 张地表材质权重图（逐像素和 = 255） |
| `Density_Bamboo/Pine/Broadleaf/Grass/Reeds/Rocks.png` | PCG 植被散布密度图（已扣除道路、水域、村落） |
| `zones.json` | 区域、河流样条、湖、道路样条、桥位、玩法刷新点（UE 世界坐标，cm） |
| `Preview.png` | 俯视预览图 |

Landscape 导入参数（务必一致）：分辨率 `2017×2017`、Section `63×63`、每组件 `2×2` Section、组件 `16×16`、Location `(-100800, -100800, 0)`、Scale `(100, 100, 100)`。

## 二、分阶段实施（每阶段交给 Codex，单独验收）

| 阶段 | 内容 | 关键技术 |
|---|---|---|
| **M1 地形落地** | 启用插件；新建 World Partition 地图；导入高度图和 5 个权重层；坡度自动地表材质；基础光照大气 | Landscape、World Partition、Landscape Material Layer Blend、Lumen、SkyAtmosphere、Volumetric Cloud、Exponential Height Fog |
| **M2 水体** | 按 `zones.json` 生成河流样条和镜湖 | Water 插件（WaterBodyRiver / WaterBodyLake） |
| **M3 PCG 植被** | 竹海、松林、阔叶林、草、芦苇、碎石，按密度图散布并避开道路建筑 | PCG Graph + Texture Data 采样、Nanite 植被、可选 Procedural Vegetation Editor 生成树木 |
| **M4 建筑与地标** | 山寨、渡口村、古寺、3 座桥、码头；先用程序化白模，再替换为免费资源 | 模块化白模 + Fab 免费资源（需要你本人在 Fab 领取） |
| **M5 玩法接入** | 把出生点、工作台、长老、野蛊、药草、野兽、Boss 按 `zones.json` 布置；NavMesh；HLOD；单人 + 联机回归 | NavMesh、World Partition HLOD、Data Layers |
| **M6 氛围打磨** | 晨雾山谷、时间光照、风、后处理调色；俯视镜头取景调整 | Post Process、Volumetric Fog、风场 |

## 三、资源来源（免费）

- **Fab 上标注 Free 的资源**（含部分 Quixel Megascans 写实素材，Fab 每月也有限时免费）。领取需要你登录 Epic 账号在 Fab 上点"获取"并加入项目，这一步 AI 代劳不了。
- **UE 5.8 自带**：PCG Biome Core / Biome Sample 插件示例、Water 插件材质、引擎基础网格、Procedural Vegetation Editor（实验性，可程序化生成树）。
- **程序化 / 白模兜底**：领不到的资源先用程序化白模顶上，不影响玩法和流程。

## 四、风险

- Water、PCG Biome、Procedural Vegetation Editor 在 5.8 仍属**实验性**插件，可能需要绕开个别问题。
- 4 km² 写实植被对性能要求高：要靠 Nanite、World Partition 流送、HLOD 和 PCG 运行时剔除，M5 会做性能检查。
- 新地图用新名字 `Lvl_QingyaValley`，不改动 `Lvl_DemoSlice` 和原 `Lvl_TopDown`，随时可以退回。
