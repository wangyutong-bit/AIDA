<h1 align="center">
  <img src="assets/aida-wordmark.png" width="280" alt="AIDA">
</h1>

<p align="center"><strong>Artificial Intelligence Data Annotation</strong></p>
<p align="center">A desktop annotation tool for object detection and instance segmentation datasets in YOLO and COCO formats.</p>

<p align="center">
  English · <a href="README.zh-CN.md">简体中文</a>
</p>
<p align="center">
  <a href="#aida-quick-start">Quick Start</a> | <a href="#aida-build">Build from Source</a> | <a href="#aida-ai-config">AI Configuration</a>
</p>

## Features

- **AI-Assisted Annotation** — Locate targets using Chinese or English prompts, or specify a list of English class names for an entire image folder.
- **Human-in-the-Loop Review** — Drag, resize, and draw bounding boxes directly on the canvas. Right-click a box or list entry to accept, change class, or delete.
- **Image-by-Image Folder Workflow** — Prioritizes detecting the current image while prefetching only the next image. Advances automatically on save, and lets you revisit saved images for edits.
- **Resume Progress** — Reopen the same source image folder and output directory to restore class order, saved bounding boxes, and confirmed empty images, resuming from the first unsaved image.
- **YOLO & COCO Export** — Writes standard bounding box annotations with stable class IDs. Re-saving updates the records for the current image.

<a name="aida-quick-start"></a>

## Quick Start

1. To use AI detection, open **AI Settings**, save a profile with **＋ New**, and click **Enable**. Detection sends images to the active profile's endpoint. Use the language menu beside **AI Settings** to switch between English and 简体中文.
2. From the **Open** menu, choose a single image or an image folder, then select an output directory, a format (YOLO or COCO), and a mode (**Object Detection (Boxes)** or **Instance Segmentation (Contours)**). When starting a new folder task, enter one English class name per line, such as `person` or `traffic light`.
3. Review the candidate boxes. In single-image mode, you can also enter a prompt (e.g., `"annotate all people"` or a Chinese instruction) and click **Generate Boxes**. Failed requests can be retried, and while waiting you can choose **Switch to Manual Review**. Images with zero candidate boxes still require clicking **Confirm Empty Image**.
4. Click **Save** or press `Ctrl+S`. Folder mode automatically advances to the next image after saving. Reopening the same task loads existing progress from the output directory.

| Action | Shortcut or Entry |
| --- | --- |
| Save current image | `Ctrl+S` |
| Previous / Next image | `←` / `→` |
| Draw a box | Left-drag from an unmarked area, or press `W` and left-drag to draw one box anywhere on the image |
| Cancel drawing | Press `Esc` during the drag |
| Move a box | Left-drag from inside the box. Where boxes overlap, the smaller box takes priority |
| Resize a box | Select the box and drag one of its corners |
| Edit selected box | Right-click a box on the canvas or an entry in the annotation list |

When returning to a previously saved image, adding or deleting boxes updates the saved annotation directly. If you delete the last remaining box, you must confirm it as an empty image before the update is written. Class filtering affects only what is shown on the canvas and list; saving checks whether any pending boxes remain across the entire image.

## Instance Contours

1. Open the image and output folder in **Instance Segmentation (Contours)** mode. The vision endpoint detects boxes and local SAM traces their contours. Local SAM can also use saved boxes from detection projects. Folder tasks prepare the next image's boxes and contours in the background before advancing. To regenerate an outline, select its box and click **Generate Contour**.
2. Use **Draw Contour** to trace an instance. Start inside its box to trace it, or start in a blank part of the image to add an instance. Click **Finish Contour**, click the first point, or press `Enter` to close the outline. Use `Backspace` or `Ctrl+Z` to undo the last point. Click **Cancel Drawing** or press `Esc` to leave drawing mode at any time. Zoom in with the wheel, drag a vertex to refine it, Ctrl-click an edge to add a point, or right-click a vertex to remove it.
3. Use **Confirm Contour** and press `Ctrl+S` to write confirmed contours directly to `segmentation/yolo/` or `segmentation/coco/` in the output folder. Keep `.aida/` to resume editing pending and confirmed contours. Confirm empty images explicitly.
4. COCO saves complex contours as RLE masks. YOLO lists instances with holes or separate regions and lets you skip them or cancel the save. **Export Segmentation** can write a separate copy in either format.

### Local segmentation model

Pass `-DAIDA_ONNXRUNTIME_ROOT=<SDK-directory>` when configuring CMake for local inference. Use the ONNX Runtime C/C++ SDK or an extracted Windows CPU NuGet package. The Windows build copies the runtime beside the executable. A build without the SDK still supports manual drawing, review, and export.

Place `encoder.onnx` and `decoder.onnx` from the [SAM 2.1 Hiera Tiny ONNX export](https://huggingface.co/cstr/sam2.1-hiera-tiny-ONNX) in `models/sam2.1-tiny/` beside the executable. Set `AIDA_SEGMENTATION_MODEL_DIR` before launch to use another directory. Inference runs locally on the CPU.

<a name="aida-build"></a>

## Build from Source

Building on Windows requires Visual Studio with the **Desktop development with C++** workload, CMake 3.21+, and a Qt 6.5+ MSVC kit with `Widgets`, `Network`, `Concurrent`, `LinguistTools`, and the Qt translations package.

Run the following PowerShell commands from the repository root, replacing `$aidaQt` with your local Qt kit path:

```powershell
$aidaQt = 'C:\Qt\6.8.3\msvc2022_64'
cmake -S . -B build "-DCMAKE_PREFIX_PATH=$aidaQt"
cmake --build build --config Release
& "$aidaQt\bin\windeployqt.exe" .\build\Release\AIDA.exe
& .\build\Release\AIDA.exe
```

### Regression Tests

Tests require the Qt `Test` module. Local mock servers cover profile switching and migration, delayed responses, detection failures, image-by-image saving, and resuming YOLO / COCO tasks.

```powershell
cmake -S . -B build "-DCMAKE_PREFIX_PATH=$aidaQt" -DAIDA_BUILD_TESTS=ON
cmake --build build --config Release
$env:PATH = "$aidaQt\bin;$env:PATH"
ctest --test-dir build -C Release --output-on-failure
```

<a name="aida-ai-config"></a>

## AI Configuration

| Provider | Default Model | Environment Variables |
| --- | --- | --- |
| Alibaba Cloud Bailian (DashScope) | `qwen3-vl-plus` | `DASHSCOPE_API_KEY`, `DASHSCOPE_WORKSPACE_ID` |
| OpenAI | `gpt-4.1-mini` | `OPENAI_API_KEY` |
| Google Gemini | `gemini-3.6-flash` | `GEMINI_API_KEY` |
| Anthropic | `claude-haiku-4-5-20251001` | `ANTHROPIC_API_KEY` |
| OpenRouter | `qwen/qwen3-vl-32b-instruct` | `OPENROUTER_API_KEY` |
| SiliconFlow | `Qwen/Qwen3-VL-32B-Instruct` | `SILICONFLOW_API_KEY` |
| Custom | Configured in profile | Configured in profile |

For a custom endpoint, select its **API Format**, then enter its URL and **Model ID**. A versioned base URL such as `https://example.com/v1` or a full endpoint URL is accepted. Choose a model with image input. Cloud endpoints use HTTPS. Loopback endpoints also support HTTP.

| API Format | Endpoint | Image content |
| --- | --- | --- |
| OpenAI Chat Completions | `/v1/chat/completions` | `image_url` with a Base64 data URL |
| Anthropic Messages | `/v1/messages` | `image` with a Base64 `source` |

Both formats can return the following box JSON as response text. `bbox_2d` follows `[x_min, y_min, x_max, y_max]` normalized to `0–1000` relative to the full image.

```json
{"objects":[{"label":"person","bbox_2d":[140,90,440,780]}]}
```

AIDA saves profiles and the active selection in the UTF-8 file `aida-config.json` beside `AIDA.exe`. Edit ordinary fields such as `name`, `url` or `modelId` in a text editor and restart AIDA to reload them. If the file is absent at startup, AIDA imports the previous local profiles and selection.

On Windows, DPAPI encrypts API keys for the current user. Use **Edit** to change a key. Leaving the field blank keeps the existing key when the provider, URL, and API format match. Enter the key again after changing any of those fields. On other platforms, keys are held in memory for the current process.

## Output Structure

| Format | Output Files | Class IDs |
| --- | --- | --- |
| YOLO | `images/`, `labels/`, `classes.txt` | 0-based, matching class list order |
| COCO | `images/`, `annotations.json` | 1-based, matching class list order |

## Project Structure

See the [annotation glossary and architecture diagrams](CONTEXT.md) (in Chinese) for the review, inference and export workflows.

- `src/` — C++17 and Qt Widgets application source code
- `tests/` — Qt Test regression tests and mock Vision API server
- `assets/` — AIDA icons and UI assets

## Contributing

To report issues, run tests, or submit pull requests, see the [Contributing Guide](CONTRIBUTING.md).

## License

AIDA is licensed under the [MIT License](LICENSE).

[Alibaba Cloud Bailian Vision API Documentation](https://help.aliyun.com/zh/model-studio/qwen-vl-compatible-with-openai)
