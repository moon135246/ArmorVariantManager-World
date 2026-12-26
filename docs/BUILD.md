# 编译与测试

## 环境

Windows x64；Visual Studio 2022／Build Tools 的“使用 C++ 的桌面开发”和 Windows SDK。脚本使用 vswhere 查找最新可用 MSVC x64 工具链。

在仓库根目录运行：

```bat
build.cmd
```

生成 `build/WorldDiff.dll` 并复制到 `发布/nativePC/plugins/WorldDiff.dll`。编译不会自动安装到真实游戏。项目已包含实际需要的 ImGui、SafetyHook 和 Zydis 源码，不需要下载第三方二进制或运行重复的 Zydis 目录。

1.4.9 独立启动提示更新使用 MSVC 19.43.34810 构建。`build.cmd` 已将编译路径映射为相对路径并启用可复现链接。按 `.gitattributes` 保留着色器文件的 LF 换行，它们会作为原始资源嵌入 DLL。使用相同工具链和源码时，可按 `发布/SHA256.txt` 核对生成文件。

## 不需要游戏资源的检查

在仓库根目录用 PowerShell 运行以下命令。输出目录请换成尚不存在的绝对路径。

    .\tools\test-offline.ps1 -OutputRoot (Join-Path $env:TEMP ('WorldDiff-' + [guid]::NewGuid()))

脚本会复制源码、依赖和测试到独立目录，按顺序编译并执行 22 组离线测试。每组日志和汇总保存在 log 下，任何一组失败都会返回失败状态。加上 `-IncludeDesktop` 还会运行原生输入与 Hub 子窗口两组测试，共 24 组。用 `-Only shapes,parts,multiplayer` 可指定分组。测试不安装 DLL，不读取个人预设。需要历史资料或游戏资源的测试仍需另行提供夹具。

单独验证猎人装备物理可用 `-Only physics`。测试会在独立构建目录生成一个无版本信息、只导出空函数的测试 DLL，模拟外置模块的先后加载。请勿将测试目录复制到游戏。可另行给 `build/test_physics.exe` 传入一个或多个含 `MHWI-PartPhysics.dll` 的目录，仅检查外置文件存在性，传入的文件不会被加载。

`-Only updates` 使用内存中的上传缓冲配置测试七个选项、1024 MiB 二次确认与取消、写入失败、切换语言、重启提示及未核实状态。直接包含面板源码的夹具使用 `tools/mock_upload_heap.h`，避免访问玩家的共享文件。正式构建由 `build.cmd` 编译 `src/WorldUploadHeap/WorldUploadHeap.cpp`。共享源码以 LF 换行保留，便于两个项目直接核对 SHA-256。游戏资源容量和双插件的实际执行者需另行实测确认。

进阶变身使用 `-Only advanced,transforms,hotkey-ui,multiplayer`。也可在编译后给 `build/test_advanced.exe` 传入 1.4.0 原版 INI 的绝对路径，逐字段核对内置表。测试中的读取、变身、装备、备份及渲染输入全部来自独立夹具。需要界面检查时，将 `WORLDDIFF_QA_ADVANCED` 设为本轮预览的绝对目录，`test_hotkey_ui.exe` 会输出四套主题的 ImGui 绘制数据。

下列脚本先编译测试程序，成功后再运行相应 EXE。例如：

```bat
call tools\test-hotkeys.cmd
if errorlevel 1 exit /b 1
build\test_hotkeys.exe
```

可同样运行 `test-variant-profiles`、`test-state`、`test-storage`、`test-transforms`、`test-multiplayer`、`test-scene`、`test-mesh-display`、`test-reorder`、`test-hotkey-ui`、`test-layout`、`test-updates`、`test-appearance` 对应脚本和下划线名称的 EXE。各脚本共用 build/*.obj，必须顺序编译，避免同时运行。

ImGui／原生输入检查需要可交互 Windows 桌面。原生输入检查会创建临时测试窗口。离线预览渲染脚本另外需要 Python、NumPy 和 Pillow；普通 DLL 编译不依赖 Python。

独立启动提示的计时、旧设置兼容、四套主题和开关交互由 `-Only updates` 覆盖。预览时运行 `build/test_updates.exe <更新日志路径> <日志预览目录> <启动提示预览目录>`，传入绝对路径，再用 `tools/render_imgui_preview.py` 渲染各目录里的绘制数据。

单独测试 Hub 时，在上述 PowerShell 命令后加 `-IncludeDesktop -Only hub`。也可用 `tools\test-hub.cmd` 编译后运行 `build\test_hub.exe`，可选参数为已有预览目录的绝对路径。测试使用模拟的 ABI v1 接口、真实的 Win32 子窗口和 DX11 绘制，不需要安装 Hub。测试会在临时目录模拟 0.4.0 双键、旧版单键与连续改键。紧急恢复检查只对测试线程设置修饰键并向测试子窗口发送消息，不发送系统级按键。编译 DLL 及这组测试时，所有 ImGui 源文件和后端均使用 `IMGUI_USER_CONFIG="ImGuiConfig.h"`，保证游戏和页面线程各有独立的当前上下文。

`tools\test-profile-mismatch.cmd` 编译后运行 `build\test_profile_mismatch.exe [preview-directory]`，在临时目录模拟同装备更换材质／模型、旧 WDP 不匹配、真实面板编辑和新预设保存。检查旧文件备份、失败重试、外部修改冲突、模板导入、备份恢复、四套主题及窄窗口；可选目录输出 ImGui 绘制数据，供 `render_imgui_preview.py` 渲染。不访问游戏或个人预设。

标准 DLL 和安装 ZIP 不携带中文字体。资源 311/312 与版本信息仍由 Windows SDK 资源编译器嵌入。正常路径优先使用系统微软雅黑的两种字重。缺少该字体时，优先读取可选补充包，再尝试等线、微软正黑体、黑体、宋体等本机字体。用实际图集检查内置汉字，缺少的数学减号从本机西文字体补齐。自定义分组、预设、备注和输入中的缺字会按需尝试合并本机符号、韩文或汉字字形，每个图集每类至多一次。当前 ImGui 使用 16 位字符，无法保证补充平面、彩色表情或所有自定义字符都可用。

可选包只需 Python 3 标准库，执行 `python tools/pack-fonts.py <新的绝对路径.zip>`。它使用源码中的完整原始 OTF 和 OFL 许可。安装位置见 [补充包说明](OPTIONAL_FONTS.md)。插件使用 Windows BCrypt 验证两份文件，只对本进程提供字体。没有可用中文字体时临时显示英文，保留本地和平台语言设置。更改字体后请重启游戏。

`-Only fonts` 只在新临时目录使用字体副本，检查两种字重、缺少粗体、替代字体、纯西文、损坏或缺件、独立图集和 GDI 选字。可选的原生输入测试在测试程序旁解压补充包中的 `WorldDiff/Fonts` 后，运行 `test_appearance.exe --missing-font`，验证实际原生输入框。

DX12 代理对象兼容性可运行 `tools\test-render-compat.cmd`，脚本编译后自动执行。它使用 WARP 和隐藏测试窗口，不读取游戏文件或个人配置。覆盖范围见 [MHWSS 兼容性说明](MHWSS_COMPATIBILITY.md)。

变身插件优先级可运行 `tools\test-visibility-compat.cmd`，脚本编译后自动执行三种加载顺序。测试使用自行构造的可执行函数和真实 SafetyHook，覆盖直接／虚函数两条路径、只读表页保护恢复、自定义 ID、显隐双向覆盖、未命中与暂停透传、调用者淡出、嵌套查询和并发；不读取游戏或第三方 DLL。设置迁移、实际勾选框和策略发布分别由 `test-storage`、`test-updates`、`test-multiplayer` 覆盖。

## 形态键联动

`tools/test-offline.ps1` 包含 `shapes` 套件，使用合成角色和 ABI 测试实现，覆盖 WDP、组合、单键、归还、换装重扫及分人规则。形态键页面的主题与操作见 `hotkey-ui` 和 `hub`。源码包含 ABI 1 声明，构建不需要安装 World ShapeKeySystem。打包时不包含其 DLL。

## 需要自备夹具的检查

- `test_profiles.exe <isolated-root>`：历史跨装备测试，需要符合其模型／材质约束的隔离夹具；省略参数时旧测试会使用开发期默认游戏路径，不建议这样运行。
- `test_mesh_order.exe <isolated-root>`：真实 MOD3／MRL3 顺序与回退检查。
- `tools\test-dissolve-native-link.cmd <vs.cso> <ps.cso> <root.cso> <layout.txt> hardware|warp [concurrent-rounds]`：使用已有 DX12 管线夹具检查溶解管线链接。末尾提供轮数时，以 12 个线程对同一颜色或深度管线并发建管线，检查三种风格的通用及 UV 管线就绪状态。夹具取自本地捕获，运行时无需游戏进程。
- `test_variant_profiles.exe [isolated-model-root legacy-mei-wdp]`：不传参数运行合成材质映射检查；可选参数使用本地 Mei 夹具核对全部规则。
- `test_storage.exe [isolated-model-root legacy-cfg]`：可选的真实旧数据迁移分支。
- `test_hotkeys.exe [legacy-wdp [chat-fixture-directory]]`：可选旧 WDP 和聊天开闭字段回放；不传参数使用合成数据。
- `test_layout.exe [isolated-model-root]`：可选真实网格页面交互分支。
- `test_scene.exe --pid ...` 为手动只读诊断入口，普通无参数检查不需要游戏进程。

这些真实模型、个人预设、内存快照及原始采集文件不随仓库分发。不要把隔离夹具写到真实游戏的配置目录，也不能将公开可重跑的合成检查数直接当作原交付的全部 1541 项。

## 发布

源码使用 `src/`，发布支持文件使用 `发布/`。安装 ZIP 仅包含 `nativePC/`；项目许可证为 GPL-3.0-only，全文位于 `nativePC/plugins/WorldDiff/LICENSE.txt`。第三方说明位于 `nativePC/plugins/WorldDiff/THIRD_PARTY_NOTICES.md`，许可原文位于同目录的 `licenses/`，排除 build、测试、个人 CFG／WDP、运行日志和备份。`发布/SHA256.txt` 记录当前安装文件的校验值，重新编译 DLL 或更新包内文档后必须重新计算；旧记录可从对应 Git 提交获取。

每个发布标签对应一份源码快照；安装包及其 SHA256 校验文件见同版本的 GitHub Release。
