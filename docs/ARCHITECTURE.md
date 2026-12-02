# 项目结构与器材扩展

| 目录 | 内容 |
| --- | --- |
| `src/core` | 化学式、反应配平、分子处理和项目文件 |
| `src/ui` | Qt 界面、画布、器材连接、WebView2 容器 |
| `src/office` | Windows Office COM 集成 |
| `src/viewer` | Three.js 三维分子显示 |
| `assets/apparatus` | 233 项器材（240 个 SVG，含多颈与多孔变体）的矢量图与连接口清单 |
| `assets/laboratory` | 84 项有机蒸馏、层析、夹具与分析仪器（88 个 SVG）及语义检索清单 |
| `assets/biochemistry` | 50 项原创生化/生物 SVG、分类、连接口与署名清单 |
| `assets/physics` | 71 项原创物理与电工 SVG、接口与署名说明 |
| `scripts` | 构建、启动、SDK/模型准备和统一 SVG 生成脚本 |
| `tests` | QtTest 回归、全界面按钮审计与桌面集成检查 |

画布使用 `QGraphicsScene`；器材几何、连接口、变换和连接关系保存为项目数据。全部 4 个内置器材库的 SVG 打包到 Qt 资源中；`findArtwork()` 同时维护历史 `chemix:*` 和 `legacy:asset-*` ID 兼容别名映射以正常加载旧 `.chem` 项目。

## 器材图

基础器材由 `scripts/generate-apparatus.cjs` 及 `scripts/apparatus/`（`svg-style.cjs`、`part-glassware.cjs`、`part-equipment.cjs`、`part-science-misc.cjs`）生成，实验室与生化/物理器材分别由 `scripts/generate-laboratory-art.cjs` 与 `scripts/generate-biophys-art.cjs` 生成，全部采用 Qt `QSvgRenderer` 兼容的经典扁平纯矢量几何路径（无渐变、无滤镜、不含位图或 `<script>`）。`manifest.json` 保存名称、分类、尺寸、校验和以及连接口。

```powershell
node scripts/generate-apparatus.cjs
```

生成后需要同时提交脚本、SVG 和清单，并运行构建与默认测试。

坐标以 SVG 的 `viewBox` 为基准。连接口的 `x/y` 为本地图形坐标，`dx/dy` 为朝外方向，`diameter` 为接口宽度。`segment` 定义允许插入的直线段，`edge` 定义开口两侧，`target` 定义内部目标位置。加载时统一换算成画布中的相对坐标。

使用新的 `studio:` ID 添加器材，避免复用其他器材 ID。新增变体时保证各变体的端口与形状对应。仅有装饰意义的符号可以没有机械连接口。

生化素材使用独立的 `bio:` ID 和 Qt 资源前缀 `/biochemistry`，在“生化器材”来源下检索。清单的 `width/height` 为逻辑绘图尺寸，可以与 SVG 原始尺寸同比例缩放；端口位置、宽度、深度和线段需同步缩放，加载时再归一化。第三方图必须保留清单中的作者、许可、来源、原始 Git blob 哈希和修改说明。

物理器材使用 `physics:` ID 和资源前缀 `/physics`，清单包含连接角色和端口朝外方向。普通电气端口使用非刚性的 `wire` 连接；柔性端点使用 `lead`，只固定接入端，不移动设备或其他端点。光路、气路和机械轨道分别使用对应的接口角色。

探头、电线和软管在画布中按已保存端点动态绘制，目录缩略图仍使用 SVG。端点位置和朝向保存在 `ports` / `portDirections`，拉长后相对坐标可超出原始尺寸；探头倍率保存在 `probeAttenuation`，旧文件缺省为 10。探头外壳拖动保持抓取点，小幅吸附修正使用单独的拖动朝向和目标状态，避免把预览方向当作下一次拖动方向。

## 开发检查

修改器材时请检查缩略图、实际画布和导出结果。对导管、塞子、瓶口等部件，应额外检查连接、旋转、尺寸变化和断开后的行为。

现有测试包含外部素材适配的历史用例，这些用例不会在缺少资源的默认构建中运行。新增内置器材的检查应进入默认测试，不能依赖开发者电脑上的私人目录。
