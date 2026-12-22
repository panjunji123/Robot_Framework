set(MODULE_NAME "Motor_transport")

message(STATUS "Add Module ${MODULE_NAME}")

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE Inc)

file(GLOB_RECURSE MODULE_SRC CONFIGURE_DEPENDS "Src/*.c" "Src/*.cpp")

target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${MODULE_SRC})