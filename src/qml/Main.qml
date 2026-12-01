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
    property bool exitConfirmed: false

    function handleBack() {
        if (exitConfirmation.visible)
            exitConfirmation.reject()
        else if (navigation.currentIndex === 3 && interactionHistory.depth > 1)
            interactionHistory.pop()
        else
            exitConfirmation.open()
    }

    onClosing: function(close) {
        if (Qt.platform.os === "android" && !exitConfirmed) {
            close.accepted = false
            handleBack()
        }
    }

    Shortcut {
        sequence: "Back"
        enabled: Qt.platform.os === "android"
        autoRepeat: false
        onActivated: window.handleBack()
    }

    ExitConfirmationDialog {
        id: exitConfirmation
        onAccepted: {
            window.exitConfirmed = true
            window.close()
        }
    }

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
        InteractionHistoryPage {
            id: interactionHistory
            history: window.history
        }
    }
}
