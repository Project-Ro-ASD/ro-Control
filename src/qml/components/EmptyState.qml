import QtQuick
import QtQuick.Controls

Label {
    required property var theme
    verticalAlignment: Text.AlignVCenter
    wrapMode: Text.Wrap
    textFormat: Text.PlainText
    color: theme.textMuted
    topPadding: theme.tokens.spaceSm
    bottomPadding: theme.tokens.spaceSm
}
