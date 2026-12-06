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
    property bool findOpen: false
    property bool replaceOpen: false

    function loadDraft() {
        loadingDraft = true
        headline.text = drafts.title
        editor.text = drafts.body
        loadingDraft = false
        review.loadDraft()
        reviewOpen = review.assessment.length > 0 || review.busy
        if (findOpen)
            searchFromCursor()
    }

    function reviewDraft() {
        reviewOpen = true
        review.start(editor.selectionStart, editor.selectionEnd)
    }

    function openFind(withReplace) {
        replaceOpen = withReplace
        if (!findOpen) {
            findOpen = true
            searchFromCursor()
        }
        const field = withReplace && findField.length > 0 ? replaceField : findField
        field.forceActiveFocus()
        field.selectAll()
    }

    function closeFind() {
        const position = editorDocument.matchPosition
        findOpen = false
        replaceOpen = false
        editorDocument.findText("", 0)
        if (position >= 0)
            editor.cursorPosition = position
        editor.forceActiveFocus()
    }

    function searchFromCursor() {
        editorDocument.findText(findField.text, editor.cursorPosition)
        Qt.callLater(window.scrollToMatch)
    }

    function refreshFind() {
        if (findOpen && findField.length > 0) {
            const previous = editorDocument.matchPosition
            editorDocument.findText(findField.text, previous >= 0 ? previous : editor.cursorPosition)
        }
    }

    function stepFind(direction) {
        editorDocument.stepMatch(direction)
        scrollToMatch()
    }

    function replaceFound(all) {
        if (!replaceOpen || !drafts.editable)
            return
        const editedPosition = editorDocument.replaceMatches(replaceField.text, all)
        if (editedPosition < 0)
            return

        const nextMatch = editorDocument.matchPosition
        editor.cursorPosition = !all && nextMatch >= 0 ? nextMatch : editedPosition
        editor.forceActiveFocus()
        if (!all)
            scrollToMatch()
    }

    function scrollToMatch() {
        const position = editorDocument.matchPosition
        if (!findOpen || position < 0)
            return

        const viewport = editorScroll.contentItem
        const rect = editor.positionToRectangle(position)
        const top = rect.y + editor.y
        const bottom = top + rect.height
        if (top < viewport.contentY)
            viewport.contentY = Math.max(0, top - 12)
        else if (bottom > viewport.contentY + viewport.height)
            viewport.contentY = Math.min(viewport.contentHeight - viewport.height, bottom - viewport.height + 12)
    }

    Component.onCompleted: {
        editorDocument.attach(editor.textDocument)
        loadDraft()
        editor.forceActiveFocus()
    }
    onClosing: function(event) { event.accepted = drafts.save() }

    Connections {
        target: drafts
        function onActiveChanged() { window.loadDraft() }
    }

    ToolTip {
        id: findingTooltip
        objectName: "findingTooltip"
        parent: Overlay.overlay

        readonly property point pointer: editorScroll.mapToItem(parent, findingHover.point.position)
        readonly property var finding: {
            if (!findingHover.hovered || review.findings.length === 0 || editor.length === 0)
                return null

            const viewport = editorScroll.contentItem
            const point = findingHover.point.position
            const x = point.x - viewport.x + viewport.contentX - editor.x - editor.leftPadding
            const y = point.y - viewport.y + viewport.contentY - editor.y - editor.topPadding
            const index = review.findingAtPoint(x, y)
            return index >= 0 ? review.findings[index] : null
        }

        visible: finding !== null
        delay: 300
        timeout: -1
        text: finding ? finding.explanation : ""
        width: parent ? Math.min(340, parent.width - 24) : 340
        x: parent ? Math.max(12, Math.min(pointer.x + 14, parent.width - width - 12)) : 0
        y: parent && pointer.y + height + 30 > parent.height
            ? Math.max(12, pointer.y - height - 14) : pointer.y + 18
        enter: Transition {}
        exit: Transition {}

        contentItem: ColumnLayout {
            spacing: 6
            Label {
                objectName: "hoverExplanation"
                Layout.fillWidth: true
                text: findingTooltip.text
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
            Label {
                objectName: "hoverHint"
                Layout.fillWidth: true
                text: findingTooltip.finding ? findingTooltip.finding.hint : ""
                visible: text.length > 0
                color: window.muted
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
        }
        background: Rectangle {
            color: "#23252a"
            border.color: window.outline
            radius: theme.radius
        }
    }

    WritingActivity {
        id: writingActivity
        parent: Overlay.overlay
        library: drafts
        accent: theme.accent
        surface: window.surface
        outline: window.outline
        muted: window.muted
        corner: theme.radius
    }

    Shortcut {
        sequences: [StandardKey.New]
        enabled: !writingActivity.visible
        onActivated: drafts.newDraft()
    }
    Shortcut { sequences: [StandardKey.Save]; onActivated: drafts.save() }
    Shortcut { sequences: [StandardKey.Quit]; onActivated: window.close() }
    Shortcut {
        sequences: [StandardKey.Find]
        enabled: !writingActivity.visible
        onActivated: window.openFind(false)
    }
    Shortcut {
        sequence: "Ctrl+H"
        enabled: drafts.editable && !writingActivity.visible
        onActivated: window.openFind(true)
    }
    Shortcut {
        sequence: "Escape"
        enabled: window.findOpen && !writingActivity.visible
        onActivated: window.closeFind()
    }
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: reviewButton.enabled && !writingActivity.visible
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
            Button {
                objectName: "activityButton"
                text: qsTr("Activity")
                enabled: drafts.editable
                onClicked: writingActivity.open()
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
                    RowLayout {
                        visible: window.findOpen
                        Layout.fillWidth: true
                        Layout.leftMargin: 26
                        Layout.rightMargin: 26
                        Layout.topMargin: 4
                        spacing: 6

                        TextField {
                            id: findField
                            objectName: "findField"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Find in draft")
                            Accessible.name: placeholderText
                            Material.containerStyle: Material.Filled
                            onTextChanged: {
                                if (window.findOpen)
                                    window.searchFromCursor()
                            }
                            Keys.onPressed: function(event) {
                                if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                                    && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
                                    window.stepFind(event.modifiers & Qt.ShiftModifier ? -1 : 1)
                                    event.accepted = true
                                }
                            }
                        }
                        Label {
                            objectName: "findCount"
                            visible: findField.length > 0
                            color: window.muted
                            text: editorDocument.matchCount > 0
                                ? qsTr("%1 of %2").arg(editorDocument.matchNumber).arg(editorDocument.matchCount)
                                : qsTr("No matches")
                        }
                        ToolButton {
                            text: "↑"
                            font.pixelSize: 18
                            enabled: editorDocument.matchCount > 0
                            Accessible.name: qsTr("Previous match")
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Previous match (Shift+Enter)")
                            onClicked: {
                                window.stepFind(-1)
                                findField.forceActiveFocus()
                            }
                        }
                        ToolButton {
                            text: "↓"
                            font.pixelSize: 18
                            enabled: editorDocument.matchCount > 0
                            Accessible.name: qsTr("Next match")
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Next match (Enter)")
                            onClicked: {
                                window.stepFind(1)
                                findField.forceActiveFocus()
                            }
                        }
                        ToolButton {
                            text: "×"
                            font.pixelSize: 20
                            Accessible.name: qsTr("Close search")
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Close search (Esc)")
                            onClicked: window.closeFind()
                        }
                    }
                    RowLayout {
                        visible: window.findOpen && window.replaceOpen
                        Layout.fillWidth: true
                        Layout.leftMargin: 26
                        Layout.rightMargin: 26
                        Layout.topMargin: 6
                        spacing: 6

                        TextField {
                            id: replaceField
                            objectName: "replaceField"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Replace with")
                            Accessible.name: placeholderText
                            Material.containerStyle: Material.Filled
                            onAccepted: window.replaceFound(false)
                        }
                        Button {
                            text: qsTr("Replace")
                            enabled: drafts.editable && editorDocument.matchCount > 0
                            onClicked: window.replaceFound(false)
                        }
                        Button {
                            objectName: "replaceAllButton"
                            text: qsTr("Replace all")
                            enabled: drafts.editable && editorDocument.matchCount > 0
                            onClicked: window.replaceFound(true)
                        }
                    }
                    ScrollView {
                        id: editorScroll
                        objectName: "editorScroll"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.topMargin: 14
                        contentWidth: availableWidth

                        HoverHandler {
                            id: findingHover
                            parent: editorScroll
                        }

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
                                if (!window.loadingDraft) {
                                    drafts.setBody(text)
                                    if (window.findOpen)
                                        Qt.callLater(window.refreshFind)
                                }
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

                    Label {
                        objectName: "draftTextCounts"
                        Layout.alignment: Qt.AlignRight
                        Layout.rightMargin: 24
                        Layout.topMargin: 4
                        Layout.bottomMargin: 12
                        color: window.muted
                        font.pixelSize: 12
                        readonly property string words: Number(drafts.wordCount).toLocaleString(Qt.locale(), "f", 0)
                        readonly property string characters: Number(drafts.characterCount).toLocaleString(Qt.locale(), "f", 0)
                        text: qsTr("%1 · %2")
                            .arg((drafts.wordCount === 1 ? qsTr("%1 word") : qsTr("%1 words")).arg(words))
                            .arg((drafts.characterCount === 1 ? qsTr("%1 character") : qsTr("%1 characters")).arg(characters))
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
