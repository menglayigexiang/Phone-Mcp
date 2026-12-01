import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 400
    height: 680
    visible: true
    title: "Phone MCP"

    required property McpServer server
    required property AppPermissions permissions
    required property InteractionHistory history
    required property FeatureStatus featureStatus

    footer: TabBar {
        id: navigation
        TabButton { text: qsTr("服务") }
        TabButton { text: qsTr("功能") }
        TabButton { text: qsTr("App 授权") }
        TabButton { text: qsTr("交互记录") }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: navigation.currentIndex
        ServicePage {
            server: window.server
            permissions: window.permissions
            onAuthorizationRequested: navigation.currentIndex = 2
        }
        FeatureStatusPage {
            featureStatus: window.featureStatus
            onAuthorizationRequested: navigation.currentIndex = 2
        }
        AppAuthorizationPage { permissions: window.permissions }
        InteractionHistoryPage { history: window.history }
    }
}
