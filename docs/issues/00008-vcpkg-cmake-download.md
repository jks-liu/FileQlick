# vcpkg 下载 CMake 时 TLS 连接失败

本机更新工具链后，vcpkg 尝试下载 CMake 4.4.3，连接 GitHub 时返回 curl 35。后续 CMake 报告找不到编译器，实际失败发生在依赖安装阶段。

本次依赖清单未变，构建目录中已有完整的静态依赖。使用本地 CMake 配置同一构建目录并设置 `-DVCPKG_MANIFEST_INSTALL=OFF`，复用已安装的依赖。全新构建或依赖变动时需恢复自动安装并确认下载网络可用。
