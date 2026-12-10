import QtQuick
import QtQuick.Controls

ActionButton {
    property string caption
    checkable: true
    compact: true
    tone: "tertiary"
    text: (checked ? "▾  " : "▸  ") + caption
    Accessible.name: caption
    Accessible.description: checked ? qsTr("Expanded") : qsTr("Collapsed")
}
