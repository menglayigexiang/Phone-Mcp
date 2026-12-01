pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property FeatureStatus featureStatus
    signal authorizationRequested()
    contentWidth: availableWidth

    ColumnLayout {
        width: page.availableWidth
        spacing: 8

        Pane {
            Layout.fillWidth: true
            padding: 20
            ColumnLayout {
                width: parent.width
                Label {
                    text: qsTr("功能状态")
                    font.pixelSize: 28
                    font.bold: true
                }
                Label { text: page.featureStatus.serviceStatus }
            }
        }

        Repeater {
            model: page.featureStatus.entries
            delegate: Pane {
                id: row
                required property var modelData
                Layout.fillWidth: true
                padding: 16
                ColumnLayout {
                    width: parent.width
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: row.modelData.title
                            wrapMode: Text.Wrap
                        }
                        Label { text: row.modelData.status }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: row.modelData.reason
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }
                    Button {
                        Layout.alignment: Qt.AlignRight
                        visible: row.modelData.needsPermission
                        text: qsTr("去授权")
                        onClicked: page.authorizationRequested()
                    }
                }
            }
        }
    }
}
