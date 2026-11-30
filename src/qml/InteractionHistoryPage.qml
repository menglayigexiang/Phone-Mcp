pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

StackView {
    id: page
    required property InteractionHistory history

    property Dialog clearConfirmation: Dialog {
        id: confirm
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: qsTr("清空交互记录")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: page.history.clear()
        Label { text: qsTr("确认删除手机上保存的全部交互记录？") }
    }

    initialItem: Component {
        ColumnLayout {
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 20
                Label {
                    Layout.fillWidth: true
                    text: qsTr("交互记录")
                    font.pixelSize: 28
                    font.bold: true
                }
                Button {
                    enabled: records.count > 0
                    text: qsTr("清空记录")
                    onClicked: confirm.open()
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                visible: page.history.error.length > 0
                wrapMode: Text.Wrap
                text: page.history.error
            }
            ListView {
                id: records
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: page.history
                ScrollBar.vertical: ScrollBar {}
                Label {
                    parent: records
                    anchors.centerIn: parent
                    visible: records.count === 0
                    text: qsTr("暂无交互记录")
                }
                delegate: ItemDelegate {
                    id: record
                    required property var entry
                    width: records.width
                    leftPadding: 20
                    rightPadding: 20
                    onClicked: page.push(detail, {entry: record.entry})
                    contentItem: ColumnLayout {
                        spacing: 4
                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: Qt.formatDateTime(new Date(record.entry.time), "MM-dd HH:mm:ss")
                                      + " · " + record.entry.source
                            }
                            Label {
                                text: (record.entry.outcome === "success" ? qsTr("成功")
                                     : record.entry.outcome === "denied" ? qsTr("拒绝") : qsTr("失败")) + "  ›"
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            font.bold: true
                            text: record.entry.method + (record.entry.tool ? " · " + record.entry.tool : "")
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            elide: Text.ElideRight
                            text: record.entry.summary || ""
                        }
                    }
                }
            }
        }
    }

    Component {
        id: detail
        InteractionDetail { onBackRequested: page.pop() }
    }
}
