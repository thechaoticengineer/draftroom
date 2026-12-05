import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 1080
    height: 760
    minimumWidth: 720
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
    property bool loadingDraft: true

    function loadDraft() {
        loadingDraft = true
        headline.text = drafts.title
        editor.text = drafts.body
        loadingDraft = false
    }

    Component.onCompleted: {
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
        }

        Label {
            Layout.fillWidth: true
            visible: !!drafts.error
            text: drafts.error
            color: "#ffb4a9"
            wrapMode: Text.Wrap
        }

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
                    placeholderText: qsTr("Draft title")
                    Accessible.name: placeholderText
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
                        placeholderText: qsTr("Start writing in English…")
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
                    }
                }
            }
        }
    }
}
