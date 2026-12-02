import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 680
    height: 520
    minimumWidth: 360
    minimumHeight: 280
    visible: true
    title: "Jot"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    function statusText() {
        if (backend.error === "read")
            return qsTr("Could not open your note")
        if (backend.error === "write")
            return qsTr("Could not save your note")
        return backend.saved ? qsTr("Saved") : qsTr("Saving…")
    }

    // The app is typed into, so bare keys belong to the editor and every
    // action takes Ctrl (or F1) instead.
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+S"; onActivated: backend.saveNow() }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 8

            // A quiet paper surface for the note, rounded like the window.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.04)
                border.color: theme.colors.selection
                radius: theme.radius
                clip: true

                Flickable {
                    id: flick
                    anchors.fill: parent
                    anchors.margins: 4
                    clip: true

                    TextArea.flickable: TextArea {
                        id: editor
                        objectName: "editor"
                        text: backend.noteText
                        placeholderText: qsTr("Write a note…")
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        selectionColor: theme.colors.selection
                        selectedTextColor: theme.foreground
                        font.pixelSize: theme.textSize + 2
                        leftPadding: 8
                        rightPadding: 8
                        topPadding: 6
                        bottomPadding: 6
                        background: null
                        // The binding above fills the editor on start; only a
                        // user's edit is written back to the note.
                        onTextChanged: if (text !== backend.noteText) backend.setNoteText(text)
                        Component.onCompleted: {
                            cursorPosition = text.length
                            forceActiveFocus()
                        }
                    }

                    ScrollBar.vertical: ScrollBar { }
                }
            }

            Label {
                objectName: "status"
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                font.pixelSize: Math.max(10, theme.textSize)
                color: backend.error !== "" ? theme.colors.red : (theme.colors.muted || theme.foreground)
                text: win.statusText()
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Notes save automatically as you type")
                color: theme.colors.muted || theme.foreground
            }

            Repeater {
                model: [
                    { keys: "F1", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Ctrl+S", action: qsTr("Save the note now") },
                    { keys: "Ctrl+W", action: qsTr("Close the window") },
                    { keys: "Ctrl+Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 72
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
