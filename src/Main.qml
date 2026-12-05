import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 1080
    height: 760
    minimumWidth: 820
    minimumHeight: 500
    visible: true
    title: qsTr("Draftroom")
    color: "#151619"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property color surface: "#1c1d21"
    readonly property color outline: "#33353c"
    readonly property color muted: "#aaadb7"
    readonly property color accentText: (0.299 * theme.accent.r + 0.587 * theme.accent.g
                                        + 0.114 * theme.accent.b) >= 0.5 ? "#111214" : "white"
    property bool loadingDraft: true
    property bool reviewOpen: false

    function loadDraft() {
        loadingDraft = true
        headline.text = drafts.title
        editor.text = drafts.body
        loadingDraft = false
        review.loadDraft()
        reviewOpen = review.assessment.length > 0 || review.busy
    }

    function reviewDraft() {
        reviewOpen = true
        review.start(editor.selectionStart, editor.selectionEnd)
    }

    Component.onCompleted: {
        review.attach(editor.textDocument)
        loadDraft()
        editor.forceActiveFocus()
    }
    onClosing: function(event) { event.accepted = drafts.save() }

    Connections {
        target: drafts
        function onActiveChanged() { window.loadDraft() }
    }

    Shortcut { sequences: [StandardKey.New]; onActivated: drafts.newDraft() }
    Shortcut { sequences: [StandardKey.Save]; onActivated: drafts.save() }
    Shortcut { sequences: [StandardKey.Quit]; onActivated: window.close() }
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: reviewButton.enabled
        onActivated: window.reviewDraft()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 22
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            ComboBox {
                id: draftPicker
                Layout.preferredWidth: 235
                model: drafts.titles
                enabled: drafts.editable
                Accessible.name: qsTr("Drafts")
                Binding on currentIndex { value: drafts.activeIndex }
                onActivated: function(index) {
                    if (!drafts.openDraft(index))
                        currentIndex = drafts.activeIndex
                }
            }
            Button {
                text: qsTr("New draft")
                enabled: drafts.editable
                onClicked: {
                    drafts.newDraft()
                    headline.forceActiveFocus()
                }
            }
            Item { Layout.fillWidth: true }
            Label {
                color: window.muted
                visible: drafts.editable && !drafts.error
                text: drafts.dirty ? qsTr("Saving…") : qsTr("Saved locally")
            }
            Button {
                visible: drafts.editable && !!drafts.error
                text: qsTr("Retry save")
                onClicked: drafts.save()
            }
            Button {
                id: reviewButton
                objectName: "reviewButton"
                text: editor.selectionStart === editor.selectionEnd
                    ? qsTr("Review with Codex") : qsTr("Review selection")
                enabled: drafts.editable && !review.busy && editor.length > 0
                leftPadding: 16
                rightPadding: 16
                background: Rectangle {
                    implicitHeight: 40
                    radius: theme.radius
                    color: !reviewButton.enabled ? "#25262c"
                        : reviewButton.down ? Qt.darker(theme.accent, 1.15) : theme.accent
                    border.color: reviewButton.activeFocus ? window.accentText : "transparent"
                }
                contentItem: Label {
                    text: reviewButton.text
                    color: reviewButton.enabled ? window.accentText : window.muted
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.weight: Font.DemiBold
                }
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Review with Codex (Ctrl+Enter)")
                onClicked: window.reviewDraft()
            }
        }

        Label {
            Layout.fillWidth: true
            visible: !!drafts.error
            text: drafts.error
            color: "#ffb4a9"
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 14

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: window.surface
                border.color: window.outline
                radius: theme.radius

                ColumnLayout {
                    anchors.fill: parent
                    anchors.topMargin: 20
                    spacing: 0

                    TextField {
                        id: headline
                        objectName: "headline"
                        Layout.fillWidth: true
                        Layout.leftMargin: 26
                        Layout.rightMargin: 26
                        readOnly: !drafts.editable
                        placeholderText: length === 0 ? qsTr("Draft title") : ""
                        Accessible.name: qsTr("Draft title")
                        font.family: "Noto Serif"
                        font.pixelSize: 28
                        font.weight: Font.DemiBold
                        background: Item {}
                        onTextEdited: drafts.setTitle(text)
                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.topMargin: 14
                        contentWidth: availableWidth

                        TextArea {
                            id: editor
                            objectName: "editor"
                            readOnly: !drafts.editable
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            selectByMouse: true
                            placeholderText: length === 0 ? qsTr("Start writing in English…") : ""
                            Accessible.name: qsTr("Draft text")
                            font.family: "Noto Serif"
                            font.pixelSize: 18
                            topPadding: 8
                            bottomPadding: 30
                            leftPadding: 30
                            rightPadding: 30
                            background: Item {}
                            onTextChanged: {
                                if (!window.loadingDraft)
                                    drafts.setBody(text)
                            }

                            TapHandler {
                                onTapped: function(point) {
                                    const position = editor.positionAt(point.position.x, point.position.y)
                                    const index = review.findingAt(position)
                                    if (index >= 0) {
                                        window.reviewOpen = true
                                        feedback.showFinding(index)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            ReviewPanel {
                id: feedback
                Layout.preferredWidth: Math.min(380, window.width * 0.41)
                Layout.fillHeight: true
                visible: window.reviewOpen
                coach: review
                surface: window.surface
                outline: window.outline
                muted: window.muted
                accent: theme.accent
                corner: theme.radius
                onLocate: function(index) {
                    const position = review.findingStart(index)
                    if (position >= 0) {
                        editor.cursorPosition = position
                        editor.forceActiveFocus()
                    }
                }
                onDismiss: window.reviewOpen = false
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Button {
                enabled: drafts.editable && !publishing.busy
                text: publishing.audioName ? qsTr("Replace audio") : qsTr("Attach audio")
                onClicked: publishing.attachAudio()
            }
            Label {
                Layout.fillWidth: true
                text: publishing.audioName
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: window.muted
            }
            Button {
                visible: !!publishing.audioName
                text: qsTr("Play")
                onClicked: publishing.playAudio()
            }
            Button {
                visible: !!publishing.audioName
                enabled: !publishing.busy
                text: qsTr("Save audio")
                onClicked: publishing.saveAudio()
            }
            Button {
                text: qsTr("Copy body")
                enabled: editor.length > 0
                onClicked: publishing.copyBody()
            }
        }

        Label {
            Layout.fillWidth: true
            visible: !!publishing.status
            text: publishing.status
            wrapMode: Text.Wrap
            color: window.muted
        }
    }
}
