cmake_minimum_required(VERSION 3.21)
project(PhoneMcp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Network HttpServer Concurrent)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(PhoneMcp
    main.cpp
    features/Tool.cpp
    camera/CameraTools.cpp
    sms/SmsTools.cpp
    audio/AudioTools.cpp
    audio/AudioCaptureTools.cpp
    camera/CameraControlTools.cpp
    location/LocationTools.cpp
    telephony/TelephonyTools.cpp
    sensors/SensorTools.cpp
    device-capabilities/DeviceCapabilities.cpp
)
target_include_directories(PhoneMcp PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/permissions"
    "${CMAKE_CURRENT_SOURCE_DIR}/history"
    "${CMAKE_CURRENT_SOURCE_DIR}/feature-status"
)
set(phone_mcp_qml_files
    qml/Main.qml
    qml/ExitConfirmationDialog.qml
    qml/McpAccessPanel.qml
    qml/ServicePage.qml
    feature-status/FeatureStatusPage.qml
    qml/AppAuthorizationPage.qml
    qml/InteractionHistoryPage.qml
    qml/InteractionDetail.qml
)
foreach(qml_file IN LISTS phone_mcp_qml_files)
    get_filename_component(qml_name "${qml_file}" NAME)
    set_source_files_properties("${qml_file}" PROPERTIES QT_RESOURCE_ALIAS "${qml_name}")
endforeach()
qt_add_qml_module(PhoneMcp
    URI PhoneMcp
    QML_FILES ${phone_mcp_qml_files}
    SOURCES
        McpServer.h McpServer.cpp
        device-settings/DeviceSettings.h device-settings/DeviceSettings.cpp
        config-export/CcSwitchConfig.h config-export/CcSwitchConfig.cpp
        permissions/AppPermissions.h permissions/AppPermissions.cpp
        history/InteractionHistory.h history/InteractionHistory.cpp
        feature-status/FeatureStatus.h feature-status/FeatureStatus.cpp
)
target_link_libraries(PhoneMcp PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Network Qt6::HttpServer Qt6::Concurrent)

if(ANDROID)
    find_package(Qt6 6.8 REQUIRED COMPONENTS CorePrivate Multimedia)
    target_sources(PhoneMcp PRIVATE
        audio/AudioClient.cpp
        camera/CameraChannel.cpp
        sms/SmsService.cpp
        background/AndroidTools.cpp
        background/AndroidServiceLink.h
        background/AndroidServiceLink.cpp
        audio/AudioService.h
        audio/AudioService.cpp
        camera/CameraService.h
        camera/CameraService.cpp
    )
    target_link_libraries(PhoneMcp PRIVATE Qt6::CorePrivate Qt6::Multimedia)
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
