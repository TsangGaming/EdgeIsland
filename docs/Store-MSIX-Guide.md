# Edge Island 0.4.3 发布与测试

## 更新 Microsoft Store

1. 解压发布 ZIP，从 [Partner Center](https://partner.microsoft.com/dashboard) 打开已发布的 **EdgeIsland**。进入 **Product release / 产品发布 → Start update / 开始更新**。如果已有本次更新的草稿，打开草稿继续。
2. 进入 **Packages / 程序包**，上传 **EdgeIsland-0.4.3.0-x64-STORE.msix** 并保存。发布 ZIP 内的商店包可以直接上传。若采用 GitHub Actions 的 Windows SDK 构建，使用该次运行输出的同名商店包。提交其中一份即可。
3. 在 **Store listing / 商店列表** 填写新版说明。若原简介仍列出播放器的循环、随机或 YouTube Music 连接，在这份提交里更新相应文字。
4. 回到 **App overview / 应用概览**，点击 **Submit for certification / 提交认证**。通过认证并发布后，已安装的商店用户可从 Microsoft Store 获取更新。

包版本为 `0.4.3.0`，应高于这个商品已发布的对应版本。包身份为 `TsangGaming.EdgeIsland`，Publisher 为 `CN=519D7D56-0B43-4900-B8E9-3537D891A7FF`。Microsoft Store 负责签名。 [Microsoft Store 官方更新步骤](https://learn.microsoft.com/en-us/windows/apps/publish/publish-your-app/msix/publish-update-to-your-app-on-store)

商店版使用完整信任桌面应用和系统媒体权限。用户可在设置中主动启用 Windows 通知，由系统请求通知中心访问授权。 [商店隐私说明](PRIVACY-STORE.md)

## 更新 GitHub 源码

1. 在 GitHub Desktop 打开本机的 **TsangGaming/EdgeIsland**，切到 `main`。点 **Fetch origin**，如果显示 **Pull origin** 就先点它。第一次使用时，从仓库网页点 **Code → Open with GitHub Desktop**。
2. 解压 **EdgeIsland-0.4.3-Source.zip**。打开内层 `EdgeIsland` 文件夹，把里面的文件和文件夹复制到 GitHub Desktop 的本机仓库根目录。确认 `src`、`tools`、`.github` 和 `README.md` 位于同一层。复制时应包含 `.github` 里的构建流程。
3. 如果仓库里仍有旧版的 `src/ytmusic.c`、`src/ytmusic.h` 或 `tests/ytmusic_test.c`，删除这几个文件，让 GitHub Desktop 记录删除。
4. 在 **Changes** 填写 `Update Edge Island to v0.4.3`，点 **Commit to main → Push origin**。打开仓库网页确认最新提交。 [GitHub 仓库](https://github.com/TsangGaming/EdgeIsland)
5. 若要下载 GitHub 构建的商店包，打开 **Actions → Windows Store MSIX**，进入这次提交的成功运行，从 **Artifacts** 下载并解压 **EdgeIsland-x64-STORE-MSIX**。 [下载构建产物](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/download-workflow-artifacts)

如果你也在 GitHub 提供下载，在 **Releases → Draft a new release** 创建 `v0.4.3`，将目标选为刚推送的 `main`，上传发布 ZIP 并填写更新说明。桌面 EXE 为未签名测试版，可在发布时标为 **Pre-release**。 [GitHub Release 官方步骤](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository)

## 在 Windows 11 x64 测试

先从托盘退出正在运行的 Edge Island。在管理员 PowerShell 中，从解压后的目录执行以下命令，再从开始菜单打开 **EdgeIsland Local Test**。

```powershell
Add-AppxPackage -Path ".\EdgeIsland-0.4.3.0-x64-LOCAL-TEST.msix" -AllowUnsigned
```

本机测试包有独立身份。测试后，可在 Windows 的「已安装的应用」卸载 **EdgeIsland Local Test**。

1. 右键胶囊选 **Dock left** 或 **Dock right**。来回移入和移出，观察展开和收起时的尺寸变化及内容淡入淡出。收起途中把鼠标移回正在收缩的面板，检查是否从当时的尺寸重新展开。打开普通的最大化窗口，再进入和退出无边框全屏，检查灵动岛能够按全屏设置恢复。缩小到左右边缘时，音乐显示 **Music** 和封面。用音量键呼出竖向音量条，再上下拖动。
2. 在支持 Windows 系统媒体的浏览器或播放器里播放歌曲，开启倒计时或闹钟后暂停歌曲。检查胶囊仍显示音乐。再开启专注，检查中央改为专注计时。播放时，专注胶囊旁可显示圆形封面。
3. 在 **Focus** 的 **Timer、Alarm、Focus** 子页直接点击数字输入。用 Tab 在两段数字间切换，按 Enter 保存或按 Esc 取消。对照保存后的数值和运行状态。
4. 用短倒计时产生一条通知，检查铃铛出现。标记最后一条为已读，铃铛应隐藏。要测试 Windows 通知，在 **Settings → Notifications → Enable Windows alerts** 允许访问后，让另一款应用产生一条系统通知。

## 构建

在 Windows x64 开发环境安装 Windows SDK，从项目根目录运行以下命令。加上 `--with-local-test` 会一并生成独立本机测试包。

```powershell
python tools/build_msix.py --with-local-test
```

Windows 构建使用 MakeAppx。这次附带的 MSIX 由 TinyCC 交叉编译并打包，已检查身份、版本、资源及完整性。实际安装与悬停手感需在 Windows 上验证。
