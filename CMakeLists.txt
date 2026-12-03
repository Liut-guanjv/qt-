cmake_minimum_required(VERSION 3.21)
project(BulletinBoard VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql Network Multimedia MultimediaWidgets)

file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h)

qt_add_executable(BulletinBoard WIN32 ${APP_SOURCES})

target_include_directories(BulletinBoard PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(BulletinBoard PRIVATE
    Qt6::Widgets Qt6::Sql Qt6::Network Qt6::Multimedia Qt6::MultimediaWidgets)

# 样式与示例素材随程序一起输出
add_custom_command(TARGET BulletinBoard POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/assets
        $<TARGET_FILE_DIR:BulletinBoard>/assets
    COMMENT "copy assets")

if(WIN32)
    find_program(WINDEPLOYQT windeployqt HINTS "${QT6_INSTALL_PREFIX}/bin" "${Qt6_DIR}/../../../bin")
    if(WINDEPLOYQT)
        add_custom_command(TARGET BulletinBoard POST_BUILD
            COMMAND "${WINDEPLOYQT}" --no-translations --no-system-d3d-compiler
                    "$<TARGET_FILE:BulletinBoard>"
            COMMENT "windeployqt")
    endif()
endif()
