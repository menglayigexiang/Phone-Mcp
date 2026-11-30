cmake_minimum_required(VERSION 3.21)
project(PhoneMcp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Network HttpServer Concurrent)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(PhoneMcp main.cpp sms/SmsService.h sms/SmsService.cpp)
target_include_directories(PhoneMcp PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
set_source_files_properties(qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
set_source_files_properties(qml/McpAccessPanel.qml PROPERTIES QT_RESOURCE_ALIAS McpAccessPanel.qml)
qt_add_qml_module(PhoneMcp
    URI PhoneMcp
    QML_FILES qml/Main.qml qml/McpAccessPanel.qml
    SOURCES McpServer.h McpServer.cpp
)
target_link_libraries(PhoneMcp PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Network Qt6::HttpServer Qt6::Concurrent)

if(ANDROID)
    target_link_options(PhoneMcp PRIVATE "LINKER:-z,max-page-size=16384" "LINKER:-z,common-page-size=16384")
    set_target_properties(PhoneMcp PROPERTIES QT_ANDROID_PACKAGE_NAME com.phonemcp.app)
    set_target_properties(PhoneMcp PROPERTIES QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
elseif(IOS)
    set_target_properties(PhoneMcp PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_GUI_IDENTIFIER com.phonemcp.app
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist"
    )
endif()
