import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: panel
    required property McpServer mcpServer

    implicitWidth: controls.implicitWidth
    implicitHeight: controls.implicitHeight

    ColumnLayout {
        id: controls
        width: panel.width

        TextField {
            Layout.fillWidth: true
            Accessible.name: qsTr("MCP 访问令牌")
            readOnly: true
            echoMode: reveal.checked ? TextInput.Normal : TextInput.Password
            text: panel.mcpServer.accessToken
        }

        Flow {
            Layout.fillWidth: true
            spacing: 8

            CheckBox {
                id: reveal
                text: qsTr("显示令牌")
            }
            Button {
                text: qsTr("复制令牌")
                onClicked: panel.mcpServer.copyAccessToken()
            }
            Button {
                text: qsTr("重置令牌")
                onClicked: resetDialog.open()
            }
        }
    }

    property Dialog resetConfirmation: Dialog {
        id: resetDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        title: qsTr("重置访问令牌")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: panel.mcpServer.resetAccessToken()
        Label { text: qsTr("重置后，已配置的客户端需要更新令牌。") }
    }
}
