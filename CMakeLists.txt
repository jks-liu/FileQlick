cmake_minimum_required(VERSION 3.25)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" FILEQLICK_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
string(STRIP "${FILEQLICK_VERSION}" FILEQLICK_VERSION)
project(FileQlick VERSION "${FILEQLICK_VERSION}" LANGUAGES CXX RC)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

find_package(httplib CONFIG REQUIRED)
find_package(LibArchive REQUIRED)
# FindLibArchive reports one library even for multi-configuration generators.
set(archive_prefix "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}")
set_target_properties(LibArchive::LibArchive PROPERTIES
    IMPORTED_LOCATION "${archive_prefix}/lib/archive.lib"
    IMPORTED_LOCATION_DEBUG "${archive_prefix}/debug/lib/archive.lib")
include(FetchContent)
FetchContent_Declare(qrcodegen
    URL https://codeload.github.com/nayuki/QR-Code-generator/tar.gz/7ad95cedd8464a87f82221283612732ae4f3f305
    URL_HASH SHA256=4cc496832f58c531c1a322b92350559e9f64207116cfd3db541334fe86049735
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(qrcodegen)

configure_file(src/native/version.rc.in generated/version.rc @ONLY)
add_library(fileqlick_core STATIC
    src/native/text.cpp src/native/files.cpp src/native/network.cpp
    src/native/server.cpp src/native/page.cpp src/native/archive.cpp)
target_compile_definitions(fileqlick_core PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
target_compile_options(fileqlick_core PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/permissive->")
target_include_directories(fileqlick_core PUBLIC src/native)
target_link_libraries(fileqlick_core PRIVATE httplib::httplib LibArchive::LibArchive ws2_32 iphlpapi bcrypt ole32 advapi32)

add_executable(FileQlick WIN32 src/native/main.cpp src/native/window.cpp "${qrcodegen_SOURCE_DIR}/cpp/qrcodegen.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/version.rc" src/native/FileQlick.manifest)
target_include_directories(FileQlick PRIVATE "${qrcodegen_SOURCE_DIR}/cpp")
target_link_libraries(FileQlick PRIVATE fileqlick_core comctl32 comdlg32 shell32 ole32 shlwapi advapi32)

install(TARGETS FileQlick RUNTIME DESTINATION .)
install(FILES README.md DESTINATION .)
install(FILES "${qrcodegen_SOURCE_DIR}/Readme.markdown" DESTINATION licenses RENAME qrcodegen.txt)
foreach(dependency IN ITEMS cpp-httplib libarchive liblzma zlib)
    install(FILES "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/${dependency}/copyright"
        DESTINATION licenses RENAME "${dependency}.txt")
endforeach()

include(CTest)
if(BUILD_TESTING)
    add_executable(FileQlickTests tests/native/integration.cpp)
    target_link_libraries(FileQlickTests PRIVATE fileqlick_core httplib::httplib LibArchive::LibArchive)
    add_test(NAME FileQlick.HTTP COMMAND FileQlickTests)
endif()
