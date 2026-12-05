import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: panel
    required property QtObject coach
    required property color surface
    required property color outline
    required property color muted
    required property color accent
    required property int corner

    signal locate(int index)
    signal dismiss()
    property int activeFinding: 0

    color: surface
    border.color: outline
    radius: corner
    Material.roundedScale: corner

    function showFinding(index) {
        activeFinding = index
        Qt.callLater(function() {
            const card = findings.itemAt(index)
            const viewport = scroll.contentItem
            if (card && viewport)
                viewport.contentY = Math.max(0, Math.min(card.y, scroll.contentHeight - scroll.availableHeight))
        })
    }

    function categoryName(category) {
        switch (category) {
        case "grammar": return qsTr("Grammar")
        case "usage": return qsTr("Word choice")
        case "clarity": return qsTr("Clarity")
        default: return qsTr("Style")
        }
    }

    Connections {
        target: panel.coach
        function onRoundChanged() { panel.showFinding(0) }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Label {
                text: qsTr("Codex feedback")
                font.pixelSize: 19
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }
            ToolButton {
                text: "×"
                font.pixelSize: 22
                Accessible.name: qsTr("Close feedback")
                onClicked: panel.dismiss()
            }
        }

        RowLayout {
            visible: panel.coach.busy
            Layout.fillWidth: true
            ProgressBar { Layout.fillWidth: true; indeterminate: panel.coach.busy }
            Button { text: qsTr("Cancel"); onClicked: panel.coach.cancel() }
        }

        Label {
            Layout.fillWidth: true
            visible: panel.coach.status.length > 0
            text: panel.coach.status
            color: panel.muted
            wrapMode: Text.Wrap
        }

        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            Column {
                width: scroll.availableWidth
                spacing: 12

                Label {
                    objectName: "reviewScope"
                    width: parent.width
                    visible: panel.coach.assessment.length > 0
                    text: {
                        if (panel.coach.score > 0) {
                            const label = panel.coach.selectionReview
                                ? qsTr("Selection score %1/100") : qsTr("Overall score %1/100")
                            return label.arg(panel.coach.score)
                        }
                        return panel.coach.selectionReview ? qsTr("Selected text") : qsTr("Full draft")
                    }
                    color: panel.coach.score > 0 ? panel.accent : panel.muted
                    font.pixelSize: panel.coach.score > 0 ? 15 : 13
                    font.weight: panel.coach.score > 0 ? Font.DemiBold : Font.Normal
                }
                Label {
                    width: parent.width
                    visible: panel.coach.assessment.length > 0
                    text: panel.coach.assessment
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: 15
                }
                Label {
                    width: parent.width
                    visible: panel.coach.progress.length > 0
                    text: panel.coach.progress
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: panel.muted
                }
                Repeater {
                    id: findings
                    model: panel.coach.findings
                    delegate: Rectangle {
                        id: card
                        required property int index
                        required property var modelData
                        width: parent.width
                        implicitHeight: contents.implicitHeight + 24
                        radius: panel.corner
                        color: "#23252a"
                        border.color: panel.activeFinding === index ? panel.accent : panel.outline

                        ColumnLayout {
                            id: contents
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8

                            Label {
                                Layout.fillWidth: true
                                text: panel.categoryName(card.modelData.category)
                                color: card.modelData.category === "style" || card.modelData.category === "clarity"
                                    ? "#9ad2c2" : "#ffab93"
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                            Button {
                                Layout.fillWidth: true
                                text: card.modelData.excerpt
                                flat: true
                                enabled: card.modelData.located
                                contentItem: Label {
                                    text: card.modelData.excerpt
                                    textFormat: Text.PlainText
                                    wrapMode: Text.Wrap
                                    color: "#f4f3f0"
                                    font.family: "Noto Serif"
                                    font.pixelSize: 16
                                }
                                onClicked: {
                                    panel.activeFinding = card.index
                                    panel.locate(card.index)
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: card.modelData.explanation
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                            }
                            Label {
                                Layout.fillWidth: true
                                text: card.modelData.hint
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                color: panel.muted
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: card.modelData.located && card.modelData.hasExample
                                text: qsTr("Try editing this passage to unlock an example.")
                                wrapMode: Text.Wrap
                                color: panel.muted
                                font.pixelSize: 12
                            }
                            Button {
                                visible: !card.modelData.located && card.modelData.hasExample && !card.modelData.example
                                text: qsTr("Show example")
                                flat: true
                                onClicked: panel.coach.reveal(card.index)
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: !!card.modelData.example
                                text: card.modelData.example
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                color: panel.accent
                            }
                        }
                    }
                }
            }
        }
    }
}
