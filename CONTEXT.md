# AIDA 标注工作区

一张原图可以同时保留检测框、实例轮廓和各自的审核结果。理解这些状态的区别，可以避免把未完成的工作写入训练集。

## 标注术语

**审核任务（ReviewTask）** 是用户打开的一张图片或一组按顺序审核的图片。文件夹任务使用固定的类别清单，优先处理当前图片，最多预取下一张。

**单图会话（Session）** 保存一张图的实例、选中项、筛选条件、编辑和审核进度。切换筛选条件只改变可见范围，保存时仍检查整张图。

**实例（Annotation）** 是原图中的一个独立目标。它有像素坐标的检测框、类别和可选的轮廓。相邻的两个同类目标各有独立的标注。

**已保存** 表示当前内容与保存时一致。旧项目可以已有检测框，仍需首次生成轮廓。

**已审核** 表示用户已确认对应标注。检测框与轮廓分别审核，修改轮廓或更换类别后，轮廓须再次确认。

**空图** 是用户明确确认没有目标的图片。零候选、识别失败和正在等待结果都不能代替确认。

**轮廓草稿** 是保存在项目中、尚未确认的轮廓。正在逐点绘制且尚未闭合的线条仍在画布中，须先完成或取消绘制。

**训练标签** 仅包括对应任务中已确认且能由目标格式表示的实例，另允许显式确认的空图。YOLO 遇到孔洞或分离区域时提示跳过或取消，COCO 可用 RLE 掩码表示。

## 模块与依赖

三个静态库由桌面程序和回归测试共享。源码沿用原来的文件名分组，构建关系见 [CMakeLists.txt](CMakeLists.txt)。

~~~mermaid
flowchart TD
    Desktop[AIDA] --> Widgets[aida_widgets]
    GuiCheck[aida_folder_check] --> Widgets
    Widgets --> Inference[aida_inference]
    Inference --> Core[aida_core]
    CoreCheck[aida_core_check] --> Core
    Widgets --> QtWidgets[Qt Widgets]
    Inference --> Net[Qt Network 和 Qt Concurrent]
    Inference -.可选.-> ORT[ONNX Runtime]
    Core --> Gui[Qt Core 和 Qt Gui]
~~~

| 模块 | 入口文件 | 维护职责 |
| --- | --- | --- |
| 审核 | [review_task.cpp](src/review_task.cpp)、[session.cpp](src/session.cpp) | 当前图片、预取次序、保存资格、实例匹配、导出筛选 |
| 推理 | [inference.cpp](src/inference.cpp)、[background_job.h](src/background_job.h) | 调度图像准备、云端检测、本地分割，取消和隔离过期结果 |
| 视觉协议 | [vision.cpp](src/vision.cpp)、[protocol.cpp](src/protocol.cpp)、[vision_profiles.cpp](src/vision_profiles.cpp) | 网络传输、请求构建、响应解析、类别与端点校验 |
| 本地分割 | [segmentation.cpp](src/segmentation.cpp)、[contour.cpp](src/contour.cpp) | 缓存同图特征、按框解码、轮廓追踪与几何校验 |
| 保存与恢复 | [dataset_output.cpp](src/dataset_output.cpp)、[dataset_write.cpp](src/dataset_write.cpp)、[dataset_resume.cpp](src/dataset_resume.cpp) | 来源匹配、分类映射、暂存与回滚、旧项目恢复 |
| 导出 | [dataset.cpp](src/dataset.cpp)、[segmentation_rows.cpp](src/segmentation_rows.cpp) | 复核原图指纹、序列化检测和分割标签、发布独立目录 |
| 界面 | [window.cpp](src/window.cpp)、[window_actions.cpp](src/window_actions.cpp)、[canvas.cpp](src/canvas.cpp) | 菜单与快捷键、控件同步、图像坐标变换、手势与绘制 |

## 从旧框到分割训练集

~~~mermaid
flowchart TD
    A[打开图片与输出目录] --> B{恢复结果}
    B -->|已有检测框| C[分割模式下用旧框提示 SAM]
    B -->|已有轮廓| E[恢复审核与草稿]
    B -->|新图片| D[按指令或类别检测]
    D -->|分割模式且找到目标| C
    C --> E
    D -->|无候选或识别失败| F[手工标注或明确确认空图]
    E --> G[人工审核与修边]
    F --> G
    G --> H[Ctrl+S]
    H --> I[按源路径和图像指纹定位记录]
    I --> J[暂存项目状态和相应的训练数据]
    J -->|提交成功| K[更新已保存状态并检查能否前进]
    J -->|写入失败| L[尝试回滚并保留本次编辑]
    L --> G
~~~

### 维护要点

1. 后台线程只处理自己持有的数据。任务取消后，旧结果无法通过当前任务的身份检查。选中实例生成轮廓还要检查图片、编辑版本、实例索引和框的位置。
2. 推理、审核、保存是独立的进度。当前图保存成功后，分割任务还要等待下一张准备好。手绘过程中两个方向都不能切图。
3. 保存持有项目锁，需要同步分割数据时再获取训练目录锁。文件由 QSaveFile 分别提交。后续文件提交失败时按相反顺序恢复前面的文件。进程被强制终止或断电时，多文件仍可能处于不同版本，应检查项目内残留的 .aida-recovery-* 目录及原始标签。
4. 新的审核规则优先在 [核心测试](tests/core_check.cpp) 中验证。涉及 GUI、模型请求顺序和快捷键时，再用 [窗口测试](tests/workflow_check.cpp) 和 [轮廓测试](tests/contour_check.cpp) 覆盖。构建命令见 [中文说明](README.zh-CN.md)。
