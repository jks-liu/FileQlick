# 码递 FileQlick

码递让 Windows 电脑通过二维码向同一局域网内的设备共享文件。扫文件二维码直接下载。扫文件夹二维码可浏览子目录、下载单个文件，或把当前文件夹打包成 ZIP 或 7z。

## 安装与使用

1. 在 Windows 11 x64 上双击 `FileQlick-Setup-vX.Y.Z-win-x64.exe`，选择简体中文或 English 并完成安装。安装可离线完成，无需安装 .NET、VC++ 运行库或 7-Zip。桌面界面、右键菜单和卸载界面使用安装时选择的语言。直接运行未安装的程序时，界面跟随 Windows 显示语言，其他语言回退为英文。
2. 在资源管理器中右键单个文件、文件夹或文件夹内的空白处，选择「显示更多选项」，再点「生成二维码链接」或「Generate QR Link」。也可以从开始菜单打开「FileQlick」选择文件或文件夹。
3. 用接收设备扫描对应网卡的二维码，也可以复制链接到浏览器。更换网络后点「刷新地址」。关闭共享窗口会断开对应的下载，其余窗口可以继续使用。

点击卡片上的「隐藏二维码」，刷新或下次共享时该网络仍会默认隐藏。点击窗口右上角的「恢复二维码」，按网卡名称和地址选择要重新显示的网络。列表只显示当前已连接的隐藏网络。隐藏只影响窗口显示，已发出的链接仍可下载。

手机下载页面优先使用浏览器的语言，可在页面顶部切换「中文」或「English」。切换后进入子目录、返回上级或发起下载时会沿用所选语言。

在 Windows「设置 → 应用 → 已安装的应用」中卸载「FileQlick」时，右键菜单也会移除。要修改桌面界面和右键菜单的语言，可以重新运行安装程序并选择另一种语言。

从旧的 .NET 版换到原生版时，先在 Windows 设置中卸载旧版，清理其内置运行时。

## 手机打不开链接

- 确认手机和所扫二维码对应的电脑网卡处于同一 IPv4 子网。访客 Wi-Fi 或启用了设备隔离的网络可能禁止设备互访。
- 若 Windows 防火墙提示是否允许访问，选择专用网络。也可以由管理员为 `FileQlick.exe` 添加专用网络的 TCP 入站规则，将远程地址限定为「本地子网」。应用每次运行使用系统分配的端口。
- 共享链接使用 HTTP。持有链接且处于相应局域网的设备可以下载，关闭窗口后链接失效。

## 构建与验证

构建需要 Visual Studio 2022 或 2026 的「使用 C++ 的桌面开发」工作负载、CMake 3.25 或更新版本和 vcpkg。发布还需要 [Inno Setup 6.7](https://jrsoftware.org/inno-setup/downloads)。如果使用独立的 vcpkg，可设置 `VCPKG_ROOT`。如果 Inno Setup 位于自定义目录，可传入 `-CompilerPath <ISCC.exe 的完整路径>`。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\Build-FileQlick.ps1 -Test
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\Publish-FileQlick.ps1
```

构建目录为 `artifacts/native-build`。发布前会运行 HTTP 集成测试，安装了 7-Zip 时还会用它独立验证 ZIP 和 7z。安装包输出到 `artifacts/FileQlick-Setup-vX.Y.Z-win-x64.exe`，其中 `X.Y.Z` 由 `VERSION` 决定。

## 版本和 GitHub 发布

`VERSION` 同时用于应用和安装向导。版本脚本默认递增补丁号，只在传入 `--build` 时构建安装包。

```powershell
# 0.1.0 -> 0.1.1
.\tools\Version-Bump.ps1

# 修改版本并生成 EXE
.\tools\Version-Bump.ps1 patch --build

.\tools\Version-Bump.ps1 minor
.\tools\Version-Bump.ps1 major
.\tools\Version-Bump.ps1 1.0.0
.\tools\Version-Bump.ps1 patch --no-build
.\tools\Version-Bump.ps1 current
```

提交版本变更后推送对应的 `releases/vX.Y.Z` 标签。下面以项目版本 `1.0.0` 为例。

```powershell
git add VERSION
git commit -m "Release 1.0.0"
git tag releases/v1.0.0
git push origin HEAD
git push origin releases/v1.0.0
```

GitHub Actions 会核对标签与项目版本，然后在 Windows 上构建带版本号的安装包，并上传到对应的 GitHub Release。
