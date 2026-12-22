set(MODULE_NAME "MW_SOCKET")

message(STATUS "Add Module ${MODULE_NAME}")

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE Inc)

file(GLOB_RECURSE MODULE_SRC CONFIGURE_DEPENDS "Src/*.c" "Src/*.cpp")

target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${MODULE_SRC})