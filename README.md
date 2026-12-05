# AIDA

AIDA 是一款 C++17 / Qt 6 桌面图像标注工具。首版支持中英文标注指令、候选框审核和 YOLO、COCO 检测标注导出。

## 使用

1. 点击 **视觉 API 设置**，填写阿里云百炼北京地域的业务空间 ID 和 API Key。也可以在启动应用前设置环境变量 `DASHSCOPE_WORKSPACE_ID` 和 `DASHSCOPE_API_KEY`。界面输入的密钥仅保存在当前进程内存。
2. 打开图片。点击 **识别图中对象** 查看类别建议，或输入“框出图中所有人” / `Annotate all people in this image`，点击 **生成候选框**。这两项操作会把当前图片发送给百炼的 `qwen3-vl-plus`。
3. 选框后可以拖动框或角点、改类别、删除误检。点击 **补画框** 后可拖出新框并输入类别。逐个接受候选框，也可以检查后一次确认全部。空图需要点击 **确认图中无目标**。
4. 选择 YOLO 或 COCO，指定导出位置。AIDA 新建子目录，写入 PNG 图像与对应标注。YOLO 导出还包含 `classes.txt`，按行号记录从 0 开始的类别编号。类别顺序保存在当前用户的 AIDA 设置中。

## 构建

安装 C++17 编译器、CMake 3.21 或更高版本，以及配套的 Qt 6.5+ Widgets 和 Network 模块。

```powershell
cmake -S . -B build -DCMAKE_PREFIX_PATH="你的 Qt 套件目录"
cmake --build build --config Release
```

使用 Visual Studio 生成器时，产物位于 `build/Release/AIDA.exe`。从资源管理器直接运行前，使用 Qt 套件中的 `windeployqt.exe` 部署运行库。

[阿里云百炼视觉 API 文档](https://help.aliyun.com/zh/model-studio/qwen-vl-compatible-with-openai)
