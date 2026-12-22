# Template 新建模块的模板

这是一个空模板，用来快速创建新的模块目录。它本身不参与编译，`User/BSP/CMakeLists.txt` 里没有 `add_subdirectory(Template)`，所以 `Inc/dummy.h` 不在头文件搜索路径里，`Src/dummy.c` 的 include 报错是预期现象。

## 目录结构

一个模块的固定结构是：

```
模块名/
├── CMakeLists.txt   构建描述，需要改第一行的模块名
├── README.md        模块说明
├── Inc/             头文件目录，会被加入头文件搜索路径
│   └── dummy.h
└── Src/             源文件目录，下面的 c 与 cpp 会被自动收集
    └── dummy.c
```

`Inc` 下面可以再分多层子目录。多层的头文件引用时带上相对 `Inc` 的路径即可，例如 `Inc/foo/foo.h` 写成 `#include "foo/foo.h"`。CMake 只把 `Inc` 本身加进搜索路径，不会递归加子目录。

## CMakeLists.txt

模板里的内容：

```cmake
set(MODULE_NAME "Template")

message(STATUS "Add Module ${MODULE_NAME}")

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE Inc)

file(GLOB_RECURSE MODULE_SRC CONFIGURE_DEPENDS "Src/*.c" "Src/*.cpp")

target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${MODULE_SRC})
```

四句话分别做四件事：

1. 声明模块名，只用于构建时的提示输出。
2. 把 `Inc` 加入全局头文件搜索路径，所以同一目录下的头文件可以直接 include，不需要写相对路径。
3. 递归收集 `Src` 下的所有 c 与 cpp 文件。`CONFIGURE_DEPENDS` 让新增文件时不需要重新运行 CMake 配置。
4. 把收集到的源文件加进主目标。

## 新建一个模块的步骤

1. 复制整个 `Template` 目录，放到目标分组下，例如 `User/BSP/BSP_FOO`，重命名目录。
2. 改目录里的 `CMakeLists.txt`，把第一行双引号里的内容换成新目录名。
3. 删掉 `Inc/dummy.h` 与 `Src/dummy.c`，换成自己的文件。
4. 在上级分组的 `CMakeLists.txt` 里加一行 `add_subdirectory(BSP_FOO)`，目录名两侧不带引号，不要有中文和空格。
5. 补一份 `README.md`，说明模块提供的接口、初始化顺序和注意事项。

## 注意事项

1. 目录名不要用 `Library`，这是一个已废弃的旧称呼。
2. 目录名要与 `MODULE_NAME` 保持一致，方便排查构建日志。
3. 模块之间的依赖只通过头文件建立，CMake 里没有显式的链接关系，全部编进同一个目标。因此不要在模块 `CMakeLists.txt` 里写 `target_link_libraries`。
4. 每个模块都应当自己包含所需的头文件，不要依赖其他模块偶然引入。
