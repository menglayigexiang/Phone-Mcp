pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property AppPermissions permissions
    contentWidth: availableWidth

    ColumnLayout {
        width: page.availableWidth
        spacing: 8
        Label {
            Layout.margins: 20
            text: qsTr("App 授权")
            font.pixelSize: 28
            font.bold: true
        }
        Label {
            visible: page.permissions.entries.length === 0
            Layout.leftMargin: 20
            text: qsTr("当前平台没有待配置的权限。")
        }
        Repeater {
            model: page.permissions.entries
            delegate: Pane {
                id: permissionRow
                required property var modelData
                Layout.fillWidth: true
                leftPadding: 20
                rightPadding: 20
                RowLayout {
                    width: parent.width
                    Label {
                        Layout.fillWidth: true
                        text: permissionRow.modelData.label
                        font.bold: true
                    }
                    Label {
                        text: permissionRow.modelData.granted ? qsTr("✓ 已授权") : qsTr("○ 未授权")
                    }
                    Button {
                        visible: !permissionRow.modelData.granted
                        text: qsTr("授权")
                        onClicked: page.permissions.request(permissionRow.modelData.key)
                    }
                }
            }
        }
    }
}
