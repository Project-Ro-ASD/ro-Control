import QtQuick
import QtQuick.Controls

ActionButton {
    property string caption
    checkable: true
    compact: true
    text: (checked ? "▾  " : "▸  ") + caption
    Accessible.name: caption
    Accessible.description: checked ? qsTr("Expanded") : qsTr("Collapsed")
}
