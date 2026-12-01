pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: panel
    required property McpServer mcpServer

    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: token
            Layout.fillWidth: true
            Accessible.name: qsTr("MCP 访问令牌")
            echoMode: reveal.checked ? TextInput.Normal : TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            maximumLength: 256
            text: panel.mcpServer.accessToken
        }
        Button {
            text: qsTr("保存")
            onClicked: {
                const saved = panel.mcpServer.saveAccessToken(token.text)
                feedback.text = saved ? qsTr("令牌已保存，请在电脑端填入相同令牌。")
                                      : qsTr("请输入非空的英文字母、数字或符号，不含空格；若仍无法保存，请重试。")
            }
        }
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
            onClicked: dialogLoader.active = true
        }
    }

    Label {
        id: feedback
        Layout.fillWidth: true
        visible: text.length > 0
        wrapMode: Text.Wrap
    }

    Loader {
        id: dialogLoader
        active: false
        sourceComponent: Component {
            Dialog {
                parent: Overlay.overlay
                anchors.centerIn: parent
                title: qsTr("重置访问令牌")
                modal: true
                standardButtons: Dialog.Ok | Dialog.Cancel
                Component.onCompleted: open()
                onClosed: dialogLoader.active = false
                onAccepted: {
                    if (panel.mcpServer.resetAccessToken()) {
                        token.text = Qt.binding(() => panel.mcpServer.accessToken)
                        feedback.text = qsTr("已恢复默认令牌，请更新电脑端配置。")
                    } else {
                        feedback.text = qsTr("无法重置令牌，请重试。")
                    }
                }
                Label { text: qsTr("恢复为 123456，电脑端也需要填写相同令牌。") }
            }
        }
    }
}
