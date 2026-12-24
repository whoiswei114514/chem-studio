# Chem Studio 标准器材与外观皮肤包格式（`.chemapp` / `.chempack`）

Chem Studio 默认内置 **438 项纯矢量 SVG** 器材（标准矢量模式），同时通过开放的 **`.chemapp` / `.chempack`** 标准支持：

1. **自定义器材导入与分享**（SVG、PNG 或 WebP）。
2. **外观皮肤包（Skin Pack）一键切换**（例如在 **Google Flow / Nano Banana 3** 中重绘的高质感拟真玻璃/金属插画）。

JSON Schema 定义见：
- [schemas/chemapp.schema.json](../schemas/chemapp.schema.json)
- [schemas/chempack.schema.json](../schemas/chempack.schema.json)

## 一、单件自包含格式：`.chemapp.json`

最小示例（SVG 或 Base64 PNG 二选一）：

```json
{
  "format": "chem-studio-apparatus",
  "schemaVersion": 1,
  "id": "user:my-flask",
  "name": "自定义反应瓶",
  "domain": "reaction",
  "category": "烧瓶与反应容器",
  "search": "my flask 自定义 反应瓶",
  "width": 160,
  "height": 184,
  "svg": "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"160\" height=\"184\" viewBox=\"0 0 160 184\">...</svg>",
  "ports": [
    { "id": "mouth", "x": 80, "y": 8, "dx": 0, "dy": -1, "type": "glass-female", "diameter": 32 },
    { "id": "grip-site", "x": 80, "y": 28, "dx": 1, "dy": 0, "type": "grip-site", "segment": [80, 14, 80, 44] },
    { "id": "base", "x": 80, "y": 180, "dx": 0, "dy": 1, "type": "base" }
  ]
}
```

## 二、套包与皮肤包格式：`.chempack`（ZIP 或文件夹）

将 `manifest.json` 与对应 `.svg` / `.png` / `.webp` 资源文件放入同一目录或打包为 `.chempack`（标准 ZIP）：

```json
{
  "format": "chem-studio-pack",
  "schemaVersion": 1,
  "id": "banana3-studio",
  "name": "Nano Banana 3 拟真皮肤",
  "version": "1.0.0",
  "packType": "skin",
  "assets": [
    {
      "id": "round-bottom-flask",
      "skinOf": "studio:round-bottom-flask",
      "image": "round-bottom-flask.png",
      "removeLightBackground": true,
      "trimTransparent": true
    }
  ]
}
```

当 `skinOf` 指向内置器材 ID（如 `studio:round-bottom-flask`）时：
- **自动继承**内置矢量器材的 `width`、`height`、全部精密校准 `ports`、`liquidCavity`、`neckCount` 等参数（亦可在皮肤包内按需覆写）。
- 在绘图页左侧 **外观皮肤** 下拉框一键切换「标准矢量 (SVG)」或任意已安装皮肤包，画布上已有装置原地刷新皮肤而不丢失位置、连接、液位与标签。

## 三、Google Flow / Nano Banana 3 重绘推荐流程

1. 导出内置参考图或 `.chemapp.json`（可在 MCP 调用 `apparatus_export_spec` 或在「自定义导入」对话框导出），作为比例参考。
2. 在 Google Flow 中使用 Nano Banana 3 以 **纯白背景、正交 2D 侧视、无阴影无文字** 提示词重绘对应器材 PNG。
3. 直接将 PNG 拖入 Chem Studio 或在「自定义导入」对话框勾选 **自动去除浅色背景** 与 **自动裁切透明边距**，选择目标 `skinOf` 或手动点击标定端口，保存或打包为 `.chempack` 即可一键启用。

## 四、本地用户器材库路径

- 默认位置：`%APPDATA%/ChemStudio/library/`（`items/*.chemapp.json` 与 `packs/*.chempack`）
- 环境变量覆盖：`CHEM_USER_LIBRARY_DIR`
