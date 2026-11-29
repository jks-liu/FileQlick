# Release 构建误链接 libarchive 调试库

Visual Studio 生成器同时定义多种构建配置，CMake 的 FindLibArchive 在本机把同一个 Debug 库返回给所有配置。Release 链接时出现运行库冲突。

项目对 vcpkg 安装目录中的 Debug 和 Release 库分别指定导入位置，继续使用 vcpkg 提供的传递依赖配置。Release 使用静态的发布版 C++ 运行库。
