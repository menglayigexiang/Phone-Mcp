pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var entry
    signal backRequested()
    contentWidth: availableWidth

    ColumnLayout {
        width: page.availableWidth
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            Button { text: qsTr("‹ 返回"); onClicked: page.backRequested() }
            Label { text: qsTr("调用详情"); font.pixelSize: 24; font.bold: true }
        }
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            wrapMode: Text.Wrap
            text: qsTr("时间  %1\n来源  %2\n接口  %3")
                .arg(Qt.formatDateTime(new Date(page.entry.time), "yyyy-MM-dd HH:mm:ss.zzz"))
                .arg(page.entry.source)
                .arg(page.entry.method + (page.entry.tool ? " · " + page.entry.tool : ""))
        }
        Repeater {
            model: [
                {label: qsTr("请求"), payload: page.entry.request},
                {label: qsTr("响应"), payload: page.entry.response}
            ]
            delegate: Pane {
                id: section
                required property var modelData
                Layout.fillWidth: true
                padding: 20
                ColumnLayout {
                    width: parent.width
                    Label { text: section.modelData.label; font.bold: true }
                    TextEdit {
                        Layout.fillWidth: true
                        text: JSON.stringify(section.modelData.payload, null, 2)
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        readOnly: true
                        selectByMouse: true
                        color: section.palette.text
                    }
                }
            }
        }
    }
}
