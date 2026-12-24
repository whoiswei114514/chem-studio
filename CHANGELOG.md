# 更新记录

## 未发布 — 2026-12-25

- **全库审计修复、画布剪贴板、标准自定义器材/皮肤包与 MCP v2**：
  - **其余热源/支撑/实验器材接口与画布交互修复**：为 `wire-gauze`、`clay-triangle`、`tripod` 补齐 `base` 与水平 `surface` 线段；为 `bunsen` 补齐 `base`；将 `lab:boiling-water-bath` `surface` 移至槽底 `y=84`；为 `lab:alcohol-lamp`、`lab:alcohol-blast-burner` 补齐 `surface`，为 `lab:weighing-bottle`、`lab:covered-chromatography-jar` 补齐 `grip-site`；`portSchema` 升至 `9` 并自动迁移旧存档。为 `studio:heating-mantle` 内凹槽与 `studio:retort-stand` L 形骨架实现精确中空穿透点击（`DrawingItem::shape()`），新增 `Backspace` 删除快捷键，并修复 `duplicateSelection()` 的 UUID 格式为 `QUuid::WithoutBraces`。
  - **完整画布内 `Ctrl+C` / `Ctrl+X` / `Ctrl+V` 与智能粘贴**：支持保留内部连接关系与级联偏移的结构化剪贴板（`application/x-chem-studio-items`）、同步写入透明 2× PNG 以便直接粘贴到 Word/PPT/微信、支持粘贴外部 SVG/位图/文件/器材包/纯文本，并在右键菜单新增剪切/复制/粘贴（含空白处光标位置粘贴）。
  - **标准自定义器材与 Flow / Nano Banana 3 皮肤包体系（`.chemapp.json` / `.chempack`）**：新增开放 JSON Schema（`schemas/chemapp.schema.json`、`schemas/chempack.schema.json`）与格式文档 `docs/APPARATUS_FORMAT.md`，内置基于 ZLIB 的标准 ZIP 读写（`src/core/zip_archive.*`）、可热重载用户器材库（`%APPDATA%/ChemStudio/library/`，支持 `CHEM_USER_LIBRARY_DIR` 覆盖）、位图边缘洪水填充去白底与透明裁边预处理、GUI 可视化端口标定与导入对话框（`CustomApparatusDialog`），以及工具栏一键外观皮肤切换器（默认保留纯矢量 SVG，切换皮肤时自动对齐逻辑尺寸与校准端口并支持半透明动态液位叠加）。
  - **原生 MCP v2 升级（`2025-06-18`）**：工具由 18 个扩展至 **26 个**（附 `annotations` 与 `structuredContent`），新增 5 个 Prompts 装配模板、3 个动态资源模板（`chem://apparatus/{id}`、`chem://apparatus/{id}/chemapp`、`chem://drawing/snapshot.png`）、`chem://custom/packs` 资源、`auto_connect` / `duplicate` / `set_z_relative`、`drawing_auto_connect`、`drawing_validate`、`drawing_history`、`drawing_get_selection`、`molecule_insert_to_canvas`、`apparatus_export_spec`、`apparatus_import_custom`、`apparatus_manage_packs`（实时桥接与无头模式双端支持）。

- **修复夹具夹持、电热套嵌套与滑动支撑次级吸附**：
  - 为 `assets/apparatus` 46 项常用玻璃器皿、导管、漏斗、量具及 `assets/laboratory` 刻度试管补齐 `grip-site` 夹持接口（`studio:syringe` 保持无 `grip-site`，`studio:retort-stand` 保持无 `surface`），共覆盖 50 项 `studio:*` 与对应 `lab:*` 器材，使万能夹、滴定管夹、三爪夹、试管夹、止水夹与坩埚钳均可正常夹持。
  - 为圆底烧瓶 1–4 颈全部变体补齐 `base@(80, 180)`，为试管/侧支试管与坩埚补齐 `base`，为水槽/水浴锅/冰浴补齐内部 `surface` 线段，并为砂浴、加热板与磁力加热搅拌器补齐 `surface` 线段与 `base` 接口。
  - 将 `studio:heating-mantle` 重绘为 `184×148` Chemix 风格纯矢量内凹半球形电热套（内腔透明，双 Z-order 均清晰显示烧瓶、液面与磁力搅拌子），`surface@(92, 86)` 与圆底烧瓶（`R=68`）同心嵌套并保留 `2 px` 均匀间隙。
  - 修复 `DrawingView::mouseReleaseEvent`：保留滑动支撑（`support`）连接时不再抑制其他空闲接口的吸附，并提前清除 `activeDrag` 使联动更新生效，支持沿铁架台滑动万能夹自动夹住烧瓶、沿烧瓶颈滑动烧瓶自动落入电热套。
  - 将 `portSchema` 升至 `8`，自动迁移旧版 `.chem` 存档缺失的 `grip-site`、`base`、`surface` 以及旧版 `154×132` 电热套的外观、尺寸、接口与变换中心（自定义接口保持不变）。

## 未发布 — 2026-12-02

- **原生 C++ MCP 服务端（`chem-studio-mcp.exe`，混合实时桥接 + 无头回退模式）**：
  - 新增零外部运行时依赖的 Stdio JSON-RPC 2.0 MCP 服务端 `chem-studio-mcp.exe`（自动适配标准换行 JSON 与 `Content-Length` 两种帧协议），严格隔离 Windows `stdout` / `stderr` 防止底层库输出污染协议通道。
  - 在 `MainWindow` 中集成仅限当前用户的本地安全 `QLocalServer` 实时桥接（`CHEM_MCP_PIPE` 可覆盖）：桌面窗口运行时 MCP 自动实时操控当前画布并将整批编辑合并为单步可撤销记录；未开窗口或指定 `--headless` / `projectPath` 时自动无头执行。
  - 暴露 **18 个工具与 2 个资源**，覆盖离线 BGE 语义/关键词器材检索、器材几何与端口检查、原子化画布操作（摆放、全部 P1 参数/液位/双相分液/翻转/蒸汽/文字覆写、端口对齐装配与插入深度、柔性探头端点调节、对齐分布与删除）、PNG/SVG/PDF 及 MCP `image` 预览导出、化学方程式配平与计量换算、元素周期表查询、以及 Open Babel SMILES/MOL 解析导出。
  - 新增 `mcp_server` 端到端 CTest 测试套件及使用文档 `docs/MCP.md`。

- **实验工作台交互能力升级（P1 引擎 + 无头 CLI 导出 + 生化/分析器材扩充）**：
  - **器材翻转与多孔参数化**：新增左右/上下镜像翻转（`flipX` / `flipY`，同步镜像端口坐标、端口法线朝向与拖拽手柄，并保持文字标注正向可读）；支持试管架（4–12 孔）、多孔水浴锅（2–6 孔）、比色皿架（4–6 孔）及漏斗架（2–4 孔）的 `holeCount` 参数化切换。
  - **纯矢量动态液位、双相分液与状态交互**：实现 `liquidLevel`、`liquidColor`、`liquidPhase2Color`（支持分液漏斗双相分层）、仪器屏幕与试剂瓶标签 `textOverrides` 动态覆写，以及沸水浴/多孔水浴 `steamEnabled` 蒸汽效果开关（全部采用无 `<clipPath>` / `<linearGradient>` / `<image>` 的纯矢量 SVG 重构管线）。
  - **无头命令行导出**：支持 `--open <file.chem> --export-png <out.png> [--scale 1..8] --export-svg <out.svg>` 离线批量导出高清中英文混排实验图。
  - **新增 29 项实验室/生化分析高频器材（`assets/laboratory` 增至 84 项 / 88 个 SVG，全库 438 项 / 449 个 SVG，检索索引 410 项）**：覆盖带盖纸层析缸、圆筒层析滤纸、展开层析图谱、暗箱紫外分析仪、沸水浴锅、多孔水浴锅、循环水真空泵、722 可见分光光度计、漏斗架、十字夹、三爪夹、软木垫圈、玻璃组织匀浆器、广泛 pH 试纸比色卡、沸石、布氏漏斗胶塞等，统一保持 `#333333` 中性炭黑 2D 侧视风格与 `#0F766E`/银灰高对比配色。

## 未发布 — 2026-11-23

- **全库统一中性炭黑 `#333333` Chemix 对齐 2D 正交侧视矢量风与纯矢量架构**：
  - 将 `assets/apparatus` 全部 **233 项**基础/通用/电学/生物器材（含前景遮挡 `#B8BCC2` 后缘的四颈及 1–3 颈球形圆底烧瓶变体共 236 个 SVG）与 `assets/laboratory`（55 项，现已于 2026-12-02 扩充至 84 项）、`assets/biochemistry`（50 项）、`assets/physics`（71 项）统一深度对齐为 Chemix 风格 2D 正交线稿：加粗匀称轮廓（`glassSw 4.0`）、倒 U 形 `∩` 盐桥与 T 形三通管、阶梯肩部标准磨口与 `#DCE8EC` 内弧、拉丝银灰极简机身（加热板、磁力搅拌器、天平、沙浴/水浴/冰浴、三脚架、波形石棉网、浅灰白底学生电源与 `#CBE590`/`#CBEAF6` 高对比仪表屏，**0 渐变 / 0 磨砂斜线填充 / 0 滤镜**）。
  - `assets/apparatus` 新增 12 项独立矢量器材（U 形干燥管、具支 U 形管、曲颈甑、玻璃活塞、简易启普发生器、固液制气装置、电解池、铁圈带石棉网、燃烧匙、滴定管夹、止水夹、砝码）。
  - 统一升级全部水冷冷凝器（`studio:liebig-condenser`、`studio:allihn`、`studio:graham` 等）：严格采用**对侧逆流冷却水口**（`water-in` 位于下方、`water-out` 位于上方且水平方向相反）、平滑三次贝塞尔螺旋蛇形盘管及对称连续球形泡。
  - `assets/biochemistry` 全面重绘 **50 项**生化/生物器材（全部 9 项原第三方图已替换为 `WTFPL-2.0` 原创纯矢量 SVG，新增 PCR 热循环仪、酶标仪、超净工作台、垂直电泳槽、生物光学显微镜等），`50/50` 均为纯原创矢量图。
  - `assets/physics` 全面重绘 **71 项**物理与电工器材（数字万用表、逻辑分析仪、频谱分析仪、霍尔效应、光电效应、杨氏模量等）。
  - 运行时彻底统一为纯矢量内嵌 QRC 资源加载，不再依赖外部 PNG 资产包，并在 `findArtwork()` 中保留历史 `chemix:*` / `legacy:asset-*` ID 向后兼容映射以正常打开旧版 `.chem` 存档。
- **两级功能域分类与目录精简去重**：取消按素材来源分割的方式，改用 10 大功能领域（`apparatusDomain`）+ 二级子分类；在 `search.json` 隐藏冗余重复项与生活装饰杂项后，检索目录提供 **381 项**不重名器材与基本图形（376 项内置器材 + 5 项基本图形），历史 ID 仍可通过兼容映射打开。
- **离线向量检索**：集成 `BAAI/bge-small-zh-v1.5`（ONNX Runtime 1.20.1 CPU 推理）与关键词回退检索，支持中文自然语言描述检索、输入防抖、过期结果抑制、键盘上下键选择及回车插入。
- **元素周期表全面重构**：支持 118 号元素完整中文名称、10 类元素着色与筛选、实时搜索、动态 **Bohr 电子层模型图**、结构化性质网格以及「插入文稿」「复制信息」「计算摩尔质量」快捷操作。
- **界面与全量测试审计**：修复绘图工具栏下拉按钮重影重叠、反应配平表微调框裁剪、素材库首次打开预览空白等问题；新增 `button_audit` 全界面逐按钮几何与功能回归测试。

## 未发布 — 2026-11-11

- 经审阅合并 40 项原创物理与电工器材及 283 个接口，内置器材总数增至 295 项。
- 修正旧器材开口与接口：开放管口之间不再错误绑定，电气接线不再把整台仪器锁为刚性装配，旧项目恢复时剔除无效和重复连接。
- 示波器探头的探针、BNC 和接地夹独立拖动、连接和重接；可直接抓取探头外壳随拖动转向，并修改 1X–1000X 倍率。
- 电线和软管的两端独立移动；统一支持端口拖动、占用检查及撤销，修正端点与尺寸手柄的点击优先级。
- 探针可接信号发生器 CH1 / CH2：针尖或外壳靠近插孔时预览吸附，小幅修正不会丢失目标，其他已连接端保持固定。
- 增加大小窗口中的真实鼠标拖动，以及朝向、倍率、三端接线、取消、保存恢复与导出回归。

- 加入离线 Ketcher / Indigo 结构绘制视图，支持直接画键、原子、环和立体结构，不再仅由 SMILES 生成。
- 绘图 KET、MOL 和 SVG 随 `.chem` 保存，新增项目保存/打开以及 KET、RXN 导出。
- 增加实际鼠标绘制、原生 WebView2、空图/旧结果防护、结构往返和导出测试。

- 经用户审阅加入 34 项生化器材 SVG：25 项原创图及 9 项保留 CC BY 署名的第三方改编图。
- 新增“生化器材”来源、六类用途分类与中英文搜索词，内置器材总数增至 255 项。
- 电泳槽及电源按可见插孔接线，层析柱和布氏漏斗补充对应开口；独立设备不添加虚构连接口。
- 新增素材哈希、许可、渲染、拖放、保存、SVG / PNG 导出及接线回归测试。

## 0.1.0 — 2026-11-07

- 首次公开源码，采用 WTFPL v2，提供中文构建和使用文档。
- 提供 221 项重新绘制的 SVG 器材示意图，以及多颈烧瓶变体。
- 支持装置连接、可扩展画布、缩放旋转、对齐、撤销与项目保存。
- 增加图片与多行文字插入。
- 塞孔随实际插入连接显示，断开后恢复实心；提供 90° 弯管。
- 提供化学式、反应配平、化学计量、二维与三维分子结构及 Office 集成。
- 构建路径可配置，默认测试不依赖外部素材包。
