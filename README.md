# Edge Island

Windows 11 x64 的桌面灵动岛。鼠标移入胶囊就展开时钟、媒体控制、计时器和电脑状态，移出整个面板就收起。默认固定在显示器上方正中，也可沿四边摆放。界面默认使用英文，可切换到简体中文。项目以 MIT License 免费开放源代码。

**v0.4.3** 改进全屏判断，并在窗口被异常隐藏、系统唤醒或显示器变化后恢复灵动岛。 [GitHub 更新、MSIX 安装与商店送审](docs/Store-MSIX-Guide.md)

Microsoft store app link: https://apps.microsoft.com/detail/9P2KJXR0W7SP?hl=en-us&gl=MY&ocid=pdpshare

## 安装与卸载

1. 在 Windows 11 x64 运行 **EdgeIsland-0.4.3-x64-UNSIGNED-Setup.exe**。欢迎页可选 English 或简体中文，软件会沿用该选择。首次安装默认使用英文。
2. 点击 **Next（下一步）** 查看当前用户的安装位置 **%LOCALAPPDATA%\Programs\EdgeIsland**，再点击 **Install（安装）**。可直接覆盖安装旧版，原有摆放位置、计时器和其他偏好会保留。
3. 安装完成时可勾选 **Open Edge Island（打开 Edge Island）**，再点击 **Finish（完成）**。也可以从开始菜单打开。
4. 从 **设置 → 应用 → 已安装的应用 → Edge Island → 卸载** 清理程序和偏好，也可使用 ZIP 中的独立卸载工具。

如果你的 Windows 安全策略要求受信任的发布者，请使用通过签名验证的后续版本。项目不要求修改系统安全设置。

## 使用

| 想做什么 | 操作 |
| --- | --- |
| 切换界面语言 | 打开 **Settings / 设置 → Language / 语言**，选择 **English** 或 **简体中文**。界面即时切换，重启后保留。 |
| 鼠标移入展开 | 默认使用 **设置 → 展开方式 → 鼠标悬停**。指针碰到胶囊就开始展开，移到面板内的按钮上可以继续操作，离开整个面板就会收起。悬停时键盘焦点留在原来的窗口。 |
| 使用原来的展开方式 | 选择 **设置 → 展开方式 → 点击或拖动**，之后移开鼠标会保持面板打开。单击、向下滚一格或按住胶囊向屏内拉动约 42 个逻辑像素后松手即可展开。向上滚、点右上箭头或按 Esc 收起。 |
| 选择摆放位置 | 展开 **设置**，选 **固定上方正中** 或 **拖动到屏幕边缘**，也可右键胶囊并选择 **Dock left / 停靠左边** 或 **Dock right / 停靠右边**。在边缘模式下，按住 Alt 拖胶囊或拖动已展开面板的空白处，松手后吸附到最近的一边。 |
| 使用左右竖排 | 左右边缘收起时，正在使用的小图标上下排列，圆圈之间可点击下方桌面。音乐胶囊显示 **Music / 音乐**、封面和音柱。展开 **Media / 媒体** 可以查看曲名。 |
| 移到另一台显示器 | 点 **设置 → 切换显示器**，或在边缘模式下直接拖到另一台显示器。程序记住显示器、边缘和沿边位置。 |
| 看 YouTube 或听音乐 | 在支持 Windows 系统媒体会话的浏览器或播放器开始播放。横向收起时显示歌名、封面和音柱。**Media / 媒体** 可播放、暂停、切歌、跳转、静音和调音量。暂停时继续显示曲目与封面，开启专注后中央显示专注计时。 |
| 调整播放器音量 | **Media / 媒体** 显示当前音量条的控制范围。Windows 能明确匹配到播放器的音频会话时显示 **App volume / 应用音量**，否则显示 **System volume / 系统音量**。同一个应用内共享音频会话的内容会一起调整。 |
| 边听歌边看时间 | 媒体胶囊和展开的 **媒体** 页默认显示本地时间。**设置 → 播放音乐时显示时钟** 可关闭它。概览页的时钟始终显示。音柱在播放时起伏，暂停时静止；它反映播放器状态，应用不录音。 |
| 设置专注时间 | 打开 **Focus / 专注 → Focus / 专注**，直接点分钟或秒数输入，按 Enter 或点击保存。支持 1 秒至 3 小时、暂停、继续和加 5 分钟。收起后，中央显示剩余时间，正在播放的曲目有封面时会显示独立圆形封面。点击封面进入媒体页。 |
| 使用倒计时、闹钟和秒表 | 从顶部的 **Focus / 专注** 打开对应子页。点击倒计时或闹钟的数字可直接输入。Tab 切换数字，Enter 保存，Esc 取消。闹钟支持单次或每天重复，秒表支持开始、暂停、继续和重置。 |
| 查看通知 | 有未读时，独立铃铛显示未读数。打开列表后用滚轮浏览，点一条可查看详细文字并标为已读。历史记录可从 **Settings / 设置 → Notifications / 通知** 或托盘菜单打开。倒计时、专注和闹钟提醒自动进列表。MSIX 版可点 **Enable Windows alerts / 开启 Windows 通知** 并请 Windows 授权，读取系统通知中心当前保留的应用通知。 |
| 查看电脑数据 | **Home / 概览** 显示 CPU、RAM、磁盘实时活动率、电源和前台应用使用时长。**Stats / 性能** 还有 CPU 趋势及已用／总物理内存。 |
| 显示性能圆圈 | 打开 **Settings / 设置 → Stats badge / 性能圆圈**，选择 **CPU、RAM、Disk / 磁盘** 或 **Off / 关闭**。圆圈一次显示一项，默认关闭。横排在左侧，竖排在上方。点击圆圈打开性能页。 |
| 从胶囊调整音量 | 使用系统音量键后，胶囊显示可点击或拖动的音量条。松手后音量条短暂停留，并淡回当前的活动。胶囊闲置时也可显示供电或电量状态提示。 |
| 游戏时隐藏 | 默认启用 **全屏时自动隐藏**。仅当非浏览器／媒体播放器／演示应用的前台窗口覆盖当前显示器时隐藏（包括常见无边框全屏游戏）；Chrome、Edge、Firefox、VLC、MPV、PotPlayer 等全屏仍显示。进入隐藏前会短暂确认，退出全屏后立即恢复。需要时可从托盘打开。 |
| 登录后自动打开 | **设置 → 登录 Windows 时自动启动**，默认关闭。打开后在当前用户下次登录时启动。可随时关闭，卸载时也会清除这项注册。Windows 自身的“启动应用”设置和管理员策略也会影响是否执行。 |
| 键盘与退出 | Tab／Shift+Tab 移动焦点，Enter 或空格操作，方向键切换页面。时间轴获得焦点时，左右键跳转。右键胶囊或托盘图标可打开菜单或退出。 |

首次运行默认以胶囊显示。便携运行主程序也可使用桌面功能。倒计时、专注状态和闹钟会保存，应用重开时会处理已经到期的项目。秒表和通知记录保存在本次运行的内存。提示音沿用设置里的计时提示音开关。专注计时由 Edge Island 管理。

媒体控制来自 Windows 的公开接口。系统媒体会话未提供封面、时长或切歌权限时，面板会显示对应的空状态。

## 资源开销

应用是原生 Win32 x64 程序，使用 GDI/GDI+ 和系统字体。窗口按像素合成圆角和独立圆圈，透明间隙可点击下方桌面。侧边收起宽度为 48 个设备无关像素。窗口过渡以原尺寸绘制文字，并复用过渡图像及绘制缓冲。鼠标提前离开最终面板区域时，悬停展开会从当前尺寸收回。音量胶囊与当前内容之间的淡入淡出约为 180 毫秒。音柱每次只重绘五条柱子所在的小区域，标准模式的目标间隔为 16 毫秒，节能模式接电约 33 毫秒、使用电池约 50 毫秒。音柱暂停、不可见或 Windows 关闭动画效果时，音柱动画定时器停止。实际帧率取决于设备、桌面合成和系统调度。

音量、前台应用和媒体变化使用 Windows 事件。媒体提供程序不支持事件时保留低频补查。系统采样使用 `GetSystemTimes`、`GlobalMemoryStatusEx` 和 `GetSystemPowerStatus`。Windows PDH 磁盘计数器在后台采样。

节能模式默认开启。性能面板、概览或性能圆圈可见时，接电约每 2 秒采样一次，电池供电时约每 4 秒一次。显示磁盘活动率时才请求磁盘样本。当媒体订阅正常、曲目信息齐全且胶囊收起时，后备媒体检查间隔约为接电 45 秒、电池 60 秒。曲目信息暂缺或需要从多个已暂停的会话中识别新播放时，约每 2.5 秒补查一次。性能历史、媒体封面与前台应用名只在内存中保存。偏好及计时状态变化时才更新注册表。

## 从源代码构建

需要 Windows 11 x64、Python 3.9 或更新版本以及 Visual Studio 2022 或更新的 C++ Build Tools。安装 **使用 C++ 的桌面开发** 工作负载，包含 x64 编译工具和 Windows 10/11 SDK。打开源码根目录的 PowerShell，执行以下命令。

```powershell
python tools/build.py
python tools/verify.py --setup build/bin/EdgeIslandSetup.exe --payload-dir build/bin
python tools/bundle.py --setup build/bin/EdgeIslandSetup.exe --uninstaller build/bin/Uninstall.exe --out build/downloads
```

编译脚本会查找已安装的 x64 MSVC。程序、卸载器和安装包在 `build/bin`，带有 `UNSIGNED` 标识的下载文件和 SHA-256 清单在 `build/downloads`。安装包自带所有应用文件。

自动化部署可用 `/quiet /nolaunch` 执行无交互安装，卸载器支持 `/quiet`。退出码 0 表示成功，1 表示操作失败，2 表示用户取消，3 表示已有安装或卸载正在运行。

### 交叉构建这份测试包

本次交付使用 x86_64 Windows TinyCC 交叉编译器，来源为 TinyCC 的提交 `e9e9e7f6236895a32c5e905aada486bab6671e95`。可在 Linux 获取对应的完整源码，使用系统 GCC 构建编译器。以下示例从 Edge Island 源码根目录运行，两个项目放在相邻目录。

```bash
git clone https://github.com/TinyCC/tinycc.git ../tinycc
git -C ../tinycc checkout --detach e9e9e7f6236895a32c5e905aada486bab6671e95
(cd ../tinycc && ./configure --enable-cross && make x86_64-win32-tcc)
python3 tools/build.py --tcc ../tinycc/x86_64-win32-tcc --tcc-root ../tinycc
python3 tools/verify.py --setup build/bin/EdgeIslandSetup.exe --payload-dir build/bin
```

仓库提供所调用的 Windows 系统 DLL 导入名称及资源生成器。最终用户不需要安装编译器、Python 或开发工具。GitHub Actions 使用 MSVC，编译器不同会产生不同的文件哈希。

## 测试与自动打包

`.github/workflows/build.yml` 在 push、pull request 和手动运行时构建未签名版。Windows 作业检查系统 DLL 入口和三种 DPI 的横竖布局、点击区域及播放指示，并运行安装、计时、覆盖升级和卸载测试。通过后提供 `EdgeIsland-x64-UNSIGNED` 工件。Linux 作业验证布局、手势、计时器、CPU 算法和 128 种小圆圈组合。独立的 **Windows Store MSIX** 流程通过 Windows SDK 生成可用于提交的 MSIX。

本地运行原生 Windows 集成测试请使用没有安装本应用的测试账户。脚本会安装并卸载本产品。如果已有安装、快捷方式或设置，它会停止以保留现有数据。

```powershell
./tests/Windows-Smoke.ps1 -Setup build/bin/EdgeIslandSetup.exe -PayloadDir build/bin
```

需要实际硬件配合的检查包括电池插拔、播放／暂停外部媒体、主音量变化、不同缩放的双显示器和独占全屏游戏。对续航的判断应使用同一台电脑、相同亮度与相同负载进行比较。

## Code signing policy

当前发布渠道为未签名测试版。签名政策与负责人角色见 [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md)。从资格核对、申请、后台配置到验证正式安装包的中文教程见 [SignPath-Guide-zh-CN.md](docs/SignPath-Guide-zh-CN.md)。

## 许可与隐私

[MIT License](LICENSE) · [隐私政策](PRIVACY.md)

