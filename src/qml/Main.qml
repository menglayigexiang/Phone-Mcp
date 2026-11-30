import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 400
    height: 680
    visible: true
    title: "Phone MCP"

    McpServer { id: server }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 12

            Label {
                Layout.topMargin: 24
                Layout.leftMargin: 24
                text: window.title
                font.pixelSize: 28
                font.bold: true
            }

            Label {
                Layout.leftMargin: 24
                text: server.running ? qsTr("服务运行中") : qsTr("服务已停止")
            }

            Button {
                Layout.leftMargin: 24
                text: server.running ? qsTr("停止服务") : qsTr("启动服务")
                onClicked: {
                    if (server.running)
                        server.stop()
                    else
                        server.start()
                }
            }

            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                visible: server.error.length > 0 || (server.running && server.addresses.length === 0)
                wrapMode: Text.Wrap
                text: server.error || qsTr("未找到局域网 IPv4 地址，请连接 Wi-Fi 后重新启动服务。")
            }

            McpAccessPanel {
                Layout.fillWidth: true
                Layout.leftMargin: 24
                Layout.rightMargin: 24
                mcpServer: server
            }

            Repeater {
                model: server.addresses
                delegate: TextField {
                    required property string modelData
                    Layout.fillWidth: true
                    Layout.leftMargin: 24
                    Layout.rightMargin: 24
                    readOnly: true
                    selectByMouse: true
                    text: modelData
                    Accessible.name: qsTr("MCP 连接地址")
                }
            }
        }
    }
}
