<h1 align="center">
  <img src="assets/aida-wordmark.png" width="280" alt="AIDA">
</h1>

<p align="center"><strong>Artificial Intelligence Data Annotation</strong></p>
<p align="center">目标检测与实例分割数据集桌面标注工具，支持 YOLO 和 COCO。</p>

<p align="center">
  <a href="README.md">English</a> · 简体中文
</p>
<p align="center">
  <a href="#aida-quick-start">快速开始</a> | <a href="#aida-build">从源码构建</a> | <a href="#aida-ai-config">AI 配置</a>
</p>

## 功能

- **AI 辅助标注** — 用中英文指令查找目标，或为整个文件夹指定一份英文类别清单。
- **人工审核** — 在画布上拖动、缩放、补画候选框。右键框或列表条目可接受标注、改类别或删除。
- **文件夹逐张标注** — 优先识别当前图，只预识别下一张。审核保存后自动前进，已保存的图可返回修改。
- **断点续标** — 重新打开原图片目录和输出目录，恢复类别顺序、已保存的框和确认过的空图，从第一张未保存的图继续。
- **YOLO 与 COCO** — 写入标准检测框标注，使用稳定的类别编号。再次保存更新当前图片对应的记录。

<a name="aida-quick-start"></a>

## 快速开始

1. 如需 AI 识别，打开 **AI 配置**，通过 **＋ 新建** 保存配置，再点击 **启用**。识别时，待识别图片会发送到使用中的接口。通过 **AI 配置** 旁边的语言菜单可切换 English 或简体中文。
2. 从 **打开** 菜单选择单张图片或图片文件夹，再选择输出目录、YOLO 或 COCO，以及 **目标检测（画框）** 或 **实例分割（画轮廓）**。新建文件夹任务时，每行输入一个英文类别，例如 `person` 或 `traffic light`。
3. 审核候选框。单图模式也可输入「框出所有人」后点击 **生成框**。识别失败可重试，等待时也可选择 **转为手工审核**。零候选框的图片仍需明确 **确认空图**。
4. 点击 **保存** 或按 `Ctrl+S`。文件夹模式会在保存成功后进入下一张。重新打开同一任务，AIDA 会读取输出目录已有的进度。

| 操作 | 快捷键或入口 |
| --- | --- |
| 保存当前图片 | `Ctrl+S` |
| 上一张 / 下一张 | `←` / `→` |
| 画框 | 在图片空白处左键拖动。按 `W` 后可在图内任意位置左键拖动，画完一框后返回编辑 |
| 取消画框 | 拖动时按 `Esc` |
| 移动框 | 从框内按住左键拖动。多个框重叠时优先选中小框 |
| 调整框大小 | 选中框后拖动任一角点 |
| 编辑当前框 | 右键画布中的框，或右键标注列表条目 |

返回已保存的图片后，加框或删框会直接更新原标注。删掉最后一框时，确认空图后才写入。类别筛选只影响画布和列表的显示，保存时会检查整张图是否仍有待审框。

## 实例轮廓

1. 打开图片和输出目录，选择 **实例分割（画轮廓）**。云端视觉接口负责识别框，本地 SAM 根据这些框自动生成候选轮廓。旧检测项目里的框可以直接交给本地 SAM。文件夹任务会在后台识别下一张的目标类别并生成轮廓，处理完才前进。也可以选中已有框，点击 **生成轮廓** 由本地 SAM 重试。
2. 点击 **画轮廓** 逐点描边。从已有实例内起笔可为该实例补画，从图中空白处起笔可新增实例。点击 **完成轮廓**、点击起点或按 `Enter` 闭合，按 `Backspace` 或 `Ctrl+Z` 撤回上一点。任何时候都可点 **取消绘制** 或按 `Esc` 退出。滚轮缩放后可以拖动顶点，`Ctrl`+点击边缘插点，右键点击顶点可删除顶点或移除误分出的独立边界。
3. 框与轮廓分别审核。点击 **确认轮廓** 后按 `Ctrl+S`，确认的轮廓直接写入输出目录下的 `segmentation/yolo/` 或 `segmentation/coco/`。待审核轮廓保存在 `.aida/` 供续标。空图由用户明确确认。
4. 有孔洞或分离区域的实例在 COCO 中使用 RLE 掩码，YOLO 会列出这些实例供用户选择跳过或取消保存。通过 **导出分割** 可以另外生成一份独立副本。

### 本地分割模型

在 CMake 配置时添加 `-DAIDA_ONNXRUNTIME_ROOT=<SDK目录>`。可以使用 ONNX Runtime C/C++ SDK 或解压后的 Windows CPU NuGet 包。Windows 构建会复制运行库到可执行文件旁。省略此参数仍可手绘、审核和导出。

将 [SAM 2.1 Hiera Tiny 的 ONNX 导出](https://huggingface.co/cstr/sam2.1-hiera-tiny-ONNX)中的 `encoder.onnx` 和 `decoder.onnx` 放入可执行文件旁的 `models/sam2.1-tiny/`。也可在启动前将 `AIDA_SEGMENTATION_MODEL_DIR` 指向包含这两个文件的目录。分割使用本机 CPU。

<a name="aida-build"></a>

## 从源码构建

Windows 构建需要 Visual Studio 的 **使用 C++ 的桌面开发** 工作负载、CMake 3.21+，以及包含 `Widgets`、`Network`、`Concurrent`、`LinguistTools` 和 Qt 翻译包的 Qt 6.5+ MSVC 套件。

在仓库根目录运行以下 PowerShell 命令，将 `$aidaQt` 改为本机的 Qt 套件目录。

```powershell
$aidaQt = 'C:\Qt\6.8.3\msvc2022_64'
cmake -S . -B build "-DCMAKE_PREFIX_PATH=$aidaQt"
cmake --build build --config Release
& "$aidaQt\bin\windeployqt.exe" .\build\Release\AIDA.exe
& .\build\Release\AIDA.exe
```

### 回归测试

测试需要 Qt Test。`aida_core_check` 可脱离窗口检查审核规则、数据格式和写入回滚。`aida_folder_check` 使用本地模拟接口覆盖配置切换和迁移、延迟回包、识别失败、逐张保存和 YOLO / COCO 续标。

```powershell
cmake -S . -B build "-DCMAKE_PREFIX_PATH=$aidaQt" -DAIDA_BUILD_TESTS=ON
cmake --build build --config Release
$env:PATH = "$aidaQt\bin;$env:PATH"
ctest --test-dir build -C Release --output-on-failure
```

<a name="aida-ai-config"></a>

## AI 配置

| 提供商 | 默认模型 | 环境变量 |
| --- | --- | --- |
| 阿里云百炼 | `qwen3-vl-plus` | `DASHSCOPE_API_KEY`、`DASHSCOPE_WORKSPACE_ID` |
| OpenAI | `gpt-4.1-mini` | `OPENAI_API_KEY` |
| Google Gemini | `gemini-3.6-flash` | `GEMINI_API_KEY` |
| Anthropic | `claude-haiku-4-5-20251001` | `ANTHROPIC_API_KEY` |
| OpenRouter | `qwen/qwen3-vl-32b-instruct` | `OPENROUTER_API_KEY` |
| 硅基流动 | `Qwen/Qwen3-VL-32B-Instruct` | `SILICONFLOW_API_KEY` |
| 自定义 | 在配置中填写 | 在配置中填写 API Key |

新建自定义配置时，先选择 **接口协议**，再填写 URL 和支持图片输入的 **模型 ID**。URL 可填写带版本的根地址（例如 `https://example.com/v1`）或完整接口地址。云端地址使用 HTTPS，本机回环地址也支持 HTTP。

| 接口协议 | 接口路径 | 图片数据 |
| --- | --- | --- |
| OpenAI Chat Completions | `/v1/chat/completions` | Base64 数据 URL 放在 `image_url` 中 |
| Anthropic Messages | `/v1/messages` | Base64 图片放在 `image` 内容块的 `source` 中 |

两种协议都可以在响应文本中返回如下标注 JSON。`bbox_2d` 的坐标顺序为 `[x_min, y_min, x_max, y_max]`，相对于整张图归一化到 0–1000。

```json
{"objects":[{"label":"person","bbox_2d":[140,90,440,780]}]}
```

AIDA 将配置列表和当前选择写入 `AIDA.exe` 同级的 UTF-8 文件 `aida-config.json`。可以用文本编辑器修改 `name`、`url`、`modelId` 等普通字段，重启 AIDA 后生效。启动时如果该文件缺失，AIDA 会导入旧版配置和当前选择。

Windows 使用当前用户的 DPAPI 加密 API Key。请通过配置列表中的 **编辑** 修改密钥。提供商、URL 和接口协议相同时，留空会沿用原密钥。更换其中任一项后需重新填写密钥。其他平台的密钥保留在当前进程。

## 输出结构

| 格式 | 输出内容 | 类别编号 |
| --- | --- | --- |
| YOLO | `images/`、`labels/`、`classes.txt` | 按类别清单顺序从 0 开始 |
| COCO | `images/`、`annotations.json` | 按类别清单顺序从 1 开始 |

## 项目结构

[标注术语与架构图](CONTEXT.md) 说明了单图和文件夹审核、异步推理、保存与导出的关系。

- `src/` — C++17 和 Qt Widgets 应用源码
- `tests/` — Qt Test 回归测试和模拟视觉 API
- `assets/` — AIDA 图标与界面资源

## 贡献

报告问题、运行测试或提交 PR，请参阅 [贡献指南](CONTRIBUTING.md)。

## 许可证

AIDA 使用 [MIT 许可证](LICENSE)。

[阿里云百炼视觉 API 文档](https://help.aliyun.com/zh/model-studio/qwen-vl-compatible-with-openai)
