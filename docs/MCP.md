# Chem Studio MCP 服务端（`chem-studio-mcp.exe` v2）

Chem Studio 内置原生 C++20 **Model Context Protocol (MCP)** 服务端 `chem-studio-mcp.exe`（标准 **Stdio JSON-RPC 2.0** 传输，同时兼容换行分隔 JSON 与 `Content-Length` 帧格式，最高支持 `2025-06-18` 协议规范与 `structuredContent` / tool `annotations`），让 AI 助手（Antigravity、Claude Desktop、Cursor 等）可以直接搜索实验器材、自动吸附装配实验装置图、校验重叠/悬空接口、插入 2D 分子结构、导入自定义 `.chemapp` / `.chempack` 器材与 **Google Flow / Nano Banana 3** 皮肤包，并导出高清 PNG、纯矢量 SVG 与 A4 PDF。

## 混合工作模式（Hybrid Mode）

1. **实时画布桥接模式（Live GUI Mode）**：
   - 运行桌面端 `ChemStudio.exe` 时，主窗口自动在仅限当前用户的本地命名管道（默认 `chem-studio-live-v1-<USERNAME>`）启动 IPC 桥接，不开放任何网络端口。
   - MCP 操作实时同步到窗口画布，且整批编辑合并为 **1 条可撤销（Ctrl+Z）历史记录**。
2. **无头文档回退模式（Headless Mode）**：
   - 未开启 `ChemStudio.exe`、传入 `--headless`、或指定 `projectPath` 时，自动在进程内无头工作台执行。

## 客户端配置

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

## 暴露的工具（26 个）

| 类别 | 工具名 | 说明 |
| :--- | :--- | :--- |
| **工作台与项目** | `chem_health` | 检查运行模式（`live` / `headless`）、GUI 在线状态、版本与器材库规模 |
| | `chem_project_info` | 查看当前会话或指定 `.chem` 文件标题、页面、反应式、SMILES 与画布统计 |
| | `chem_project_open` | 打开 `.chem` 项目文件并可选切换页面 |
| | `chem_project_save` | 保存当前工作区为 `.chem` 项目文件 |
| | `chem_project_new` | 重置为干净工作区 |
| **器材库与标准包** | `apparatus_search` | 离线 `BAAI/bge-small-zh-v1.5` 语义 + 关键词混合检索 |
| | `apparatus_list_catalog` | 按功能域与二级分类分页浏览器材目录 |
| | `apparatus_inspect` | 查询器材尺寸、枢轴、全部端口与可调参数 |
| | `apparatus_export_spec` | 将任意内置或自定义器材导出为标准 `.chemapp.json`（含尺寸、端口与 SVG/液腔） |
| | `apparatus_import_custom` | 导入 `.chemapp.json` / `.chemapp` / `.chempack` 或内联 JSON 规范并热重载器材库与 GUI 面板 |
| | `apparatus_manage_packs` | 列出已安装器材/皮肤包、一键切换 `activeSkinPack`（如 Flow/Banana 3 皮肤）或移除自定义包 |
| **实验绘图画布** | `drawing_inspect` | 查看画布包围盒、所有器材实例场景坐标、端口占用与连接 |
| | `drawing_clear` | 清空画布或加载内置示例装置 |
| | `drawing_apply_operations` | 批量原子操作：`add_apparatus`、`add_text`、`add_image`、`update_item`、`move_flexible_port`、`set_custom_port`、`connect`、`auto_connect`、`disconnect`、`delete_items`、`duplicate`、`align`、`distribute`、`arrange`、`set_z_relative`、`fit_view` |
| | `drawing_check_connection` | 预检两器材间特定或全部端口是否兼容连接 |
| | `drawing_auto_connect` | 自动选择最佳兼容空闲端口对接单对或批量器材 |
| | `drawing_validate` | 自动体检画布重叠（已排除电热套/铁架台中空区）、未接流体/磨口接口、越界与异常缩放 |
| | `drawing_history` | 查询撤销栈状态或执行 `undo` / `redo` |
| | `drawing_get_selection` | 获取当前画布选中的器材列表 |
| | `drawing_export` | 导出高清 PNG（可选返回 MCP `image` 预览块）、纯矢量 SVG 与 A4 PDF |
| **化学与分子** | `chemistry_balance_reaction` | 配平化学方程式、元素与电荷守恒校验、化学计量换算 |
| | `chemistry_analyze_formula` | 解析化学式/离子式，计算摩尔质量与质量分数 |
| | `chemistry_element_info` | 查询 1–118 号元素完整物化数据 |
| | `molecule_from_smiles` | Open Babel 解析 SMILES 为规范 SMILES、MOL (V2000/3D) 与 SVG/PNG |
| | `molecule_from_molfile` | 解析 MOL 文本或 `.mol` 文件，输出规范 SMILES、质量与 SVG/PNG/3D |
| | `molecule_insert_to_canvas` | 将 SMILES 或 MOL 生成的 2D 矢量分子结构直接插入实验绘图画布 |

## Prompts 专家装配模板（5 个）

- `assemble_distillation`：常压蒸馏装置规范装配指引
- `assemble_reflux`：加热回流装置（球形冷凝管 + 铁架台 + 万能夹 + 电热套）
- `assemble_titration`：酸碱滴定装置指引
- `assemble_filtration`：抽滤/常压过滤装置指引
- `balance_and_stoichiometry`：方程式配平与计量换算工作流

## 资源与动态资源模板

- `chem://catalog/summary`：全库器材数量（含 `studio`/`laboratory`/`biochemistry`/`physics`/`custom` 与领域统计）
- `chem://workspace/state`：当前工作区状态摘要
- `chem://apparatus/{id}`：任意器材几何与端口 JSON
- `chem://apparatus/{id}/chemapp`：任意器材标准 `.chemapp.json`
- `chem://drawing/snapshot.png`：当前画布实时 PNG 快照（`image/png` blob）
- `chem://custom/packs`：已安装器材包与当前激活皮肤包清单
