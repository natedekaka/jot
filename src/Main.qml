import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 760
    height: 560
    minimumWidth: 480
    minimumHeight: 360
    visible: true
    title: backend.currentTitle === "" ? "Jot" : backend.currentTitle + " — Jot"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    function statusText() {
        if (backend.error === "read")
            return backend.errorDetail !== "" ? qsTr("Could not open %1").arg(backend.errorDetail)
                                              : qsTr("Could not open your note")
        if (backend.error === "write")
            return backend.errorDetail !== "" ? qsTr("Could not save %1").arg(backend.errorDetail)
                                              : qsTr("Could not save your note")
        if (backend.error === "picker")
            return backend.errorDetail !== "" ? qsTr("The file dialog failed: %1").arg(backend.errorDetail)
                                              : qsTr("The file dialog failed")
        return backend.saved ? qsTr("Saved") : qsTr("Saving…")
    }

    // The app is typed into, so bare keys belong to the editor and every
    // action takes Ctrl (or F1) instead.
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+N"; onActivated: backend.addNote() }
    Shortcut { sequence: "Ctrl+Tab"; onActivated: backend.setCurrentNote((backend.currentNote + 1) % backend.notes.length) }
    Shortcut {
        sequence: "Ctrl+Shift+Tab"
        onActivated: backend.setCurrentNote((backend.currentNote - 1 + backend.notes.length) % backend.notes.length)
    }
    Shortcut { sequence: "Ctrl+O"; onActivated: backend.openFile() }
    Shortcut { sequence: "Ctrl+S"; onActivated: backend.saveNow() }
    Shortcut { sequence: "Ctrl+Shift+S"; onActivated: backend.saveFileAs() }
    Shortcut { sequence: "Ctrl+W"; onActivated: closeNoteDialog.openFor(backend.currentNote) }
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

            // A strip of notes, the way a browser shows tabs. The selected
            // note is the one in the editor below.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.03)
                border.color: theme.colors.selection
                radius: theme.radius
                clip: true

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 3
                    spacing: 3

                    ListView {
                        id: tabs
                        objectName: "tabs"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        orientation: ListView.Horizontal
                        clip: true
                        spacing: 2
                        model: backend.notes
                        currentIndex: backend.currentNote
                        boundsBehavior: Flickable.StopAtBounds

                        delegate: Rectangle {
                            id: tab
                            required property int index
                            required property var modelData
                            width: Math.min(210, Math.max(110, tabLabel.implicitWidth + 52))
                            height: ListView.view.height
                            radius: Math.min(4, theme.radius)
                            color: ListView.isCurrentItem ? theme.colors.selection : "transparent"

                            Label {
                                id: tabLabel
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 30
                                verticalAlignment: Text.AlignVCenter
                                text: modelData.title || qsTr("Untitled note")
                                elide: Text.ElideRight
                                font.pixelSize: Math.max(10, theme.textSize)
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: backend.setCurrentNote(index)
                            }

                            ToolButton {
                                objectName: "closeTab"
                                anchors.right: parent.right
                                anchors.rightMargin: 2
                                anchors.verticalCenter: parent.verticalCenter
                                text: "×"
                                flat: true
                                Material.roundedScale: theme.radius
                                font.pixelSize: theme.textSize + 2
                                onClicked: closeNoteDialog.openFor(index)
                            }
                        }
                    }

                    ToolButton {
                        objectName: "newNote"
                        text: "+"
                        Material.roundedScale: theme.radius
                        font.pixelSize: theme.textSize + 4
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("New note")
                        onClicked: backend.addNote()
                    }
                }
            }

            // The note's name. An empty title falls back to "Untitled note",
            // and typing here still leaves every bare key to the editor.
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                TextField {
                    id: titleField
                    objectName: "titleField"
                    Layout.fillWidth: true
                    text: backend.currentTitle
                    placeholderText: qsTr("Note title")
                    selectByMouse: true
                    Material.roundedScale: theme.radius
                    font.pixelSize: theme.textSize + 2
                    onTextEdited: backend.setCurrentTitle(text)
                    onAccepted: editor.forceActiveFocus()
                    background: Rectangle {
                        color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.04)
                        border.color: theme.colors.selection
                        radius: Math.min(4, theme.radius)
                    }
                }

                Button {
                    text: qsTr("Open…")
                    Material.roundedScale: theme.radius
                    onClicked: backend.openFile()
                }

                Button {
                    text: qsTr("Save as…")
                    Material.roundedScale: theme.radius
                    onClicked: backend.saveFileAs()
                }
            }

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
                        text: backend.currentText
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
                        // The binding above fills the editor on start and when
                        // another note is picked; only a user's edit is written
                        // back to that note.
                        onTextChanged: if (text !== backend.currentText) backend.setCurrentText(text)
                        Component.onCompleted: {
                            cursorPosition = text.length
                            forceActiveFocus()
                        }
                    }

                    ScrollBar.vertical: ScrollBar { }
                }

                // A note switch replaces the text; put the cursor after it and
                // hand the keyboard back to the editor.
                Connections {
                    target: backend
                    function onCurrentNoteChanged() {
                        Qt.callLater(function() {
                            editor.cursorPosition = editor.text.length
                            editor.forceActiveFocus()
                        })
                    }
                }
            }

            Label {
                objectName: "status"
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideLeft
                font.pixelSize: Math.max(10, theme.textSize)
                color: backend.error !== "" ? theme.colors.red : (theme.colors.muted || theme.foreground)
                text: win.statusText()
            }
        }
    }

    // Closing a note removes it for good, so it asks first. Escape and Cancel
    // both keep the note and its text.
    Dialog {
        id: closeNoteDialog
        objectName: "closeNoteDialog"
        property int noteIndex: -1
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        implicitWidth: 420
        title: qsTr("Close this note?")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        function openFor(index) {
            noteIndex = index
            open()
        }
        onAccepted: if (noteIndex >= 0 && noteIndex < backend.notes.length) backend.closeNote(noteIndex)
        onClosed: noteIndex = -1

        contentItem: ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("The note is removed from Jot.")
            }
        }

        footer: RowLayout {
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Item { Layout.fillWidth: true }

            Button {
                text: qsTr("Cancel")
                Material.roundedScale: theme.radius
                onClicked: closeNoteDialog.reject()
            }

            Button {
                text: qsTr("Close note")
                Material.roundedScale: theme.radius
                onClicked: closeNoteDialog.accept()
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

        // A short window or a large text size can make the shortcuts taller
        // than the screen allows; the list scrolls instead of clipping.
        contentItem: Flickable {
            id: helpFlick
            implicitWidth: Math.min(520, win.width - 80)
            implicitHeight: Math.min(helpColumn.implicitHeight, win.height - 96)
            contentWidth: width
            contentHeight: helpColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { }

            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            ColumnLayout {
                id: helpColumn
                width: helpFlick.width
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Notes save automatically as you type")
                    color: theme.colors.muted || theme.foreground
                }

                Repeater {
                    model: [
                        { keys: "F1", action: qsTr("Show or hide the shortcuts") },
                        { keys: "Ctrl+N", action: qsTr("New note") },
                        { keys: "Ctrl+Tab", action: qsTr("Next note") },
                        { keys: "Ctrl+Shift+Tab", action: qsTr("Previous note") },
                        { keys: "Ctrl+O", action: qsTr("Open a text file") },
                        { keys: "Ctrl+S", action: qsTr("Save the note now") },
                        { keys: "Ctrl+Shift+S", action: qsTr("Save as a text file") },
                        { keys: "Ctrl+W", action: qsTr("Close this note") },
                        { keys: "Ctrl+Q", action: qsTr("Quit") }
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        width: helpColumn.width
                        spacing: 24

                        Label {
                            Layout.preferredWidth: 104
                            text: modelData.keys
                            color: theme.accent
                            font.bold: true
                        }
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: modelData.action
                        }
                    }
                }
            }
        }
    }
}
