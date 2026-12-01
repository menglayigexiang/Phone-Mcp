pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property McpServer server
    required property AppPermissions permissions
    signal authorizationRequested()
    contentWidth: availableWidth

    ColumnLayout {
        width: page.availableWidth
        spacing: 16

        Pane {
            Layout.fillWidth: true
            padding: 20
            ColumnLayout {
                width: parent.width
                spacing: 12
                Label { text: "Phone MCP"; font.pixelSize: 28; font.bold: true }
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: page.server.running ? qsTr("● 服务运行中") : qsTr("○ 服务已停止")
                    }
                    Button {
                        text: page.server.running ? qsTr("停止服务") : qsTr("启动服务")
                        onClicked: page.server.running ? page.server.stop() : page.server.start()
                    }
                }
                Label {
                    Layout.fillWidth: true
                    visible: page.server.error.length > 0 || (page.server.running && page.server.addresses.length === 0)
                    wrapMode: Text.Wrap
                    text: page.server.error || qsTr("未找到局域网 IPv4 地址，请连接 Wi-Fi 后重新启动服务。")
                }
            }
        }

        Pane {
            Layout.fillWidth: true
            padding: 20
            ColumnLayout {
                width: parent.width
                spacing: 8
                Label { text: qsTr("手机名称") }
                RowLayout {
                    Layout.fillWidth: true
                    TextField {
                        id: deviceName
                        Layout.fillWidth: true
                        Accessible.name: qsTr("手机名称")
                        maximumLength: 48
                        text: page.server.deviceName
                    }
                    Button {
                        text: qsTr("保存")
                        onClicked: {
                            const saved = page.server.saveDeviceName(deviceName.text)
                            nameFeedback.text = saved ? qsTr("名称已保存，重新连接后可看到新名称。")
                                                      : qsTr("请输入有效名称；若仍无法保存，请重试。")
                            if (saved)
                                deviceName.text = Qt.binding(() => page.server.deviceName)
                        }
                    }
                }
                Label {
                    id: nameFeedback
                    Layout.fillWidth: true
                    visible: text.length > 0
                    wrapMode: Text.Wrap
                }
                Label { text: qsTr("访问令牌") }
                McpAccessPanel { Layout.fillWidth: true; mcpServer: page.server }
            }
        }

        Pane {
            Layout.fillWidth: true
            padding: 20
            ColumnLayout {
                width: parent.width
                spacing: 8
                Label { text: qsTr("客户端连接"); font.pixelSize: 18; font.bold: true }
                Label { visible: page.server.addresses.length > 0; text: qsTr("连接地址") }
                Repeater {
                    model: page.server.addresses
                    delegate: ColumnLayout {
                        id: connection
                        required property string modelData
                        Layout.fillWidth: true

                        TextField {
                            Layout.fillWidth: true
                            readOnly: true
                            selectByMouse: true
                            text: connection.modelData
                            Accessible.name: qsTr("MCP 连接地址")
                        }
                        Button {
                            text: qsTr("复制 CC Switch 配置")
                            enabled: page.server.running
                            onClicked: {
                                copyFeedback.text = page.server.copyCcSwitchConfig(connection.modelData)
                                    ? qsTr("已复制，请在电脑端导入并填写令牌")
                                    : qsTr("复制失败，请检查服务状态")
                                feedbackTimer.restart()
                            }
                        }
                        Label {
                            id: copyFeedback
                            Layout.fillWidth: true
                            visible: feedbackTimer.running
                            wrapMode: Text.Wrap
                        }
                        Timer {
                            id: feedbackTimer
                            interval: 4000
                        }
                    }
                }
            }
        }

        Repeater {
            model: page.permissions.entries
            delegate: Pane {
                id: warning
                required property var modelData
                visible: !modelData.granted
                Layout.fillWidth: true
                padding: 20
                ColumnLayout {
                    width: parent.width
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: qsTr("%1 · 缺少%2权限").arg(warning.modelData.feature).arg(warning.modelData.label)
                    }
                    Button {
                        Layout.alignment: Qt.AlignRight
                        text: qsTr("前往 App 授权")
                        onClicked: page.authorizationRequested()
                    }
                }
            }
        }
    }
}
