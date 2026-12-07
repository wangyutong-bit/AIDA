# 贡献指南

欢迎提交问题报告、修复、测试和文档改进。先检查已有 Issue，避免重复工作。报告问题时请注明 AIDA 的版本或提交、Windows 和 Qt 版本，并附上复现步骤、预期结果和实际结果。涉及图片或 API 响应时，请使用公开样例或脱敏数据。

## 构建和测试

Windows CI 使用 Visual Studio 2022、Qt 6.8.3 和 Release x64 配置。本地构建需要 Visual Studio 的 **使用 C++ 的桌面开发** 工作负载、CMake 3.21+，以及包含 Widgets、Network、Concurrent、LinguistTools、Test 和中文翻译文件（`qtbase_zh_CN.qm`）的 Qt MSVC 套件。

在仓库根目录运行 PowerShell，将 `$aidaQt` 改为本机的 Qt 套件目录。

```powershell
$aidaQt = 'C:\Qt\6.8.3\msvc2022_64'
cmake -S . -B build "-DCMAKE_PREFIX_PATH=$aidaQt" -DAIDA_BUILD_TESTS=ON
cmake --build build --config Release --parallel
$env:PATH = "$aidaQt\bin;$env:PATH"
ctest --test-dir build -C Release --output-on-failure --no-tests=error
```

测试使用本机模拟视觉 API，无需配置真实 API Key。失败时可查看 `build/aida-folder-results.txt`。运行桌面应用的说明见 [README](README.md)。

## 提交 Pull Request

1. 从 `main` 创建工作分支，完成独立、可审核的改动。
2. 提交前运行构建和测试。修复回归时，优先用现有 Qt Test 用例覆盖复现路径。
3. 使用简短的英文提交说明，例如 `Fix resuming empty annotations`。向 `main` 提交 PR，说明改动和测试结果，并在适用时关联 Issue。界面改动可附脱敏截图。

GitHub Actions 会在推送和 PR 时运行 Windows 构建与 CTest。

## 提交范围

仓库保留源码、构建配置、测试、必要的界面资源和项目文档。提交前用 `git status --short` 和 `git diff --cached --stat` 核对暂存内容。

- **构建产物**留在本机，包括 `build/`、`out/`、`dist/`、EXE、DLL、PDB 和打包压缩文件。
- **本机环境**留在本机，包括 `.deps/`、Qt SDK、`.vs/`、`CMakeUserPresets.json` 和工具日志。
- **模型与数据**使用仓库外的目录，包括模型权重、真实训练图片、标注导出和私人截图。用于测试的样例应为可公开的最小数据。
- **凭据和私有配置**保存在本机，包括 `.env`、API Key、访问令牌和带敏感信息的日志。
