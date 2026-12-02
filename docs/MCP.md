# Chem Studio MCP 服务端（`chem-studio-mcp.exe`）

Chem Studio 内置原生 C++20 **Model Context Protocol (MCP)** 服务端 `chem-studio-mcp.exe`（标准 **Stdio JSON-RPC 2.0** 传输，同时兼容换行分隔 JSON 与 `Content-Length` 帧格式），让 AI 助手（Antigravity、Claude Desktop、Cursor 等）可以直接搜索实验器材、按端口规则自动吸附装配实验装置图、定制液位/双相分液/蒸汽/仪表屏文字覆写、配平化学方程式、解析 SMILES/MOL 分子结构，并导出高清 PNG、纯矢量 SVG 与 A4 PDF。

## 混合工作模式（Hybrid Mode）

`chem-studio-mcp.exe` 支持两种模式无缝切换：

1. **实时画布桥接模式（Live GUI Mode）**：
   - 运行桌面端 `ChemStudio.exe` 时，主窗口会自动在当前 Windows 用户权限隔离命名管道（`QLocalServer::UserAccessOption`，默认 `chem-studio-live-v1-<USERNAME>`）上启动本地 IPC 桥接服务，不开放任何网络端口。
   - MCP 工具调用会自动实时操作你正在查看的 Chem Studio 窗口：摆放器材、端口对接、修改液位或文字覆写都会立即在界面呈现，且整批 `drawing_apply_operations` 合并为 **1 条可撤销（Ctrl+Z）历史记录**。
2. **无头文档回退模式（Headless Mode）**：
   - 当本机没有打开 `ChemStudio.exe` 窗口、或启动时传入 `--headless`、或在工具参数中明确指定 `projectPath` 读写特定 `.chem` 文件时，自动使用进程内无头工作台引擎直接完成装配、化学计算与高清导出。

## 客户端配置

在 Antigravity（`~/.gemini/config/mcp_config.json`）或其他 MCP 客户端中加入：

```json
{
  "mcpServers": {
    "chem_studio": {
      "command": "D:/Program Files/Chem Studio PNG/chem-studio-mcp.exe",
      "args": [],
      "env": {}
    }
  }
}
```

### 命令行参数

- `--headless`：强制忽略运行中的 `ChemStudio.exe` 窗口，始终使用进程内无头工作台。
- `--pipe <name>`：覆盖默认 IPC 管道名称（亦可设置环境变量 `CHEM_MCP_PIPE`）。
- `--version` / `-v`：输出版本号到 stderr 并退出。
- `--help` / `-h`：输出帮助信息到 stderr 并退出。

## 暴露的工具（18 个）

| 类别 | 工具名 | 说明 |
| :--- | :--- | :--- |
| **工作台与项目** | `chem_health` | 检查运行模式（`live` / `headless`）、GUI 在线状态、版本与器材库规模 |
| | `chem_project_info` | 查看当前会话或指定 `.chem` 文件标题、当前页面、图形与连接统计 |
| | `chem_project_open` | 打开 `.chem` 项目文件并可选切换页面 |
| | `chem_project_save` | 保存当前工作区为 `.chem` 项目文件 |
| | `chem_project_new` | 重置为干净工作区（无阻塞确认弹窗） |
| **器材库与检索** | `apparatus_search` | 离线 `BAAI/bge-small-zh-v1.5` 语义 + 关键词混合检索，返回端口与参数能力 |
| | `apparatus_list_catalog` | 按功能域与二级分类分页浏览器材目录 |
| | `apparatus_inspect` | 查询器材尺寸、枢轴、全部端口本地坐标/朝向/类型/口径，以及可调参数（口数/孔数/液位/蒸汽/文字字段） |
| **实验绘图画布** | `drawing_inspect` | 查看画布包围盒、所有器材实例实时场景坐标、全部端口场景位置与占用状态、全部连接 |
| | `drawing_clear` | 清空画布或加载内置示例装置（可撤销） |
| | `drawing_apply_operations` | 批量执行原子画布操作（支持出错整体回滚与单步撤销）：`add_apparatus`、`add_text`、`add_image`、`update_item`、`move_flexible_port`、`set_custom_port`、`connect`、`disconnect`、`delete_items`、`align`、`distribute`、`arrange`、`fit_view` |
| | `drawing_check_connection` | 预检两器材间特定或全部端口是否兼容连接及具体连接模式 |
| | `drawing_export` | 导出高清 PNG（可选返回 MCP `image` 预览块供视觉检查）、纯矢量 SVG 与 A4 PDF |
| **化学与分子** | `chemistry_balance_reaction` | 配平化学方程式、元素与电荷守恒校验、化学计量换算，可选同步到 GUI |
| | `chemistry_analyze_formula` | 解析并规范化化学式/离子式，计算摩尔质量与各元素质量分数，输出 Unicode/HTML/LaTeX |
| | `chemistry_element_info` | 按序数、符号、中英文名或周期/族/类别查询 1–118 号元素完整物化数据 |
| | `molecule_from_smiles` | Open Babel 解析 SMILES 为规范 SMILES、MOL (V2000 / 3D) 与 SVG/PNG 结构图 |
| | `molecule_from_molfile` | 解析 MOL 文本或 `.mol` 文件，输出规范 SMILES、质量与 SVG/PNG/3D |

## 暴露的资源（2 个）

- `chem://catalog/summary`：全库器材数量（按包、领域与可见项统计）。
- `chem://workspace/state`：当前会话（Live GUI 或 Headless）工作区状态摘要。

## 典型 AI 协作流程示例（减压/常压反应装配）

1. 调用 `apparatus_search` 检索 `"圆底烧瓶"`、`"直形冷凝管"`、`"沸水浴"`，获取标准器材 `kind` ID。
2. 调用 `apparatus_inspect` 确认各器材的 `ports` 名称、`availableNeckCounts` 与 `supportsLiquid`。
3. 调用 `drawing_apply_operations`：
   - 添加 `studio:round-bottom-flask`（设置 `neckCount: 2`、`liquidLevel: 0.45`、`liquidColor: "#BFE5F5"`）与 `studio:gas-jar` / `studio:liebig-condenser`；
   - 使用 `connect` 按端口名自动吸附对接（`assembly` / `hose` / `automatic`）或设置 `insertionDepth`；
   - 使用 `add_text` 补充中文标注。
4. 调用 `drawing_export` 设置 `includeBase64Png: true`（或输出 `.png` / `.svg` / `.pdf`）检查最终成品，并可调用 `chem_project_save` 保存 `.chem` 源文件。
