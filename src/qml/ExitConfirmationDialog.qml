import QtQuick
import QtQuick.Controls

Dialog {
    id: dialog
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    focus: true
    title: qsTr("是否退出？")
    closePolicy: Popup.CloseOnEscape

    footer: DialogButtonBox {
        Button {
            text: qsTr("取消")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
        Button {
            text: qsTr("确认退出")
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
    }
}
