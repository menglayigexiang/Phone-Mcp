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
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            visible: page.permissions.entries.length > 0
            Label {
                Layout.fillWidth: true
                text: qsTr("已授权 %1 / %2").arg(page.permissions.grantedCount)
                                            .arg(page.permissions.entries.length)
            }
            Button {
                readonly property bool allGranted: page.permissions.grantedCount === page.permissions.entries.length
                text: page.permissions.requesting ? qsTr("申请中…")
                      : allGranted ? qsTr("已全部授权") : qsTr("一键授权")
                enabled: !page.permissions.requesting && !allGranted
                onClicked: page.permissions.requestAllMissing()
            }
        }
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            visible: text.length > 0
            wrapMode: Text.Wrap
            text: page.permissions.feedback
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
                        enabled: !page.permissions.requesting
                        text: qsTr("授权")
                        onClicked: page.permissions.request(permissionRow.modelData.key)
                    }
                }
            }
        }
    }
}
