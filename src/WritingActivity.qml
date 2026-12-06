pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    objectName: "writingActivity"

    required property var library
    required property color accent
    required property color surface
    required property color outline
    required property color muted
    required property real corner
    property var activity: ({ weeks: 53, days: [], months: [] })

    anchors.centerIn: parent
    width: Math.min(744, parent.width - 44)
    padding: 22
    title: qsTr("Writing activity")
    modal: true
    standardButtons: Dialog.Close
    onAboutToShow: activity = library.writingActivity()

    Connections {
        target: dialog.library
        enabled: dialog.visible
        function onWritingDaysChanged() { dialog.activity = dialog.library.writingActivity() }
    }

    background: Rectangle {
        color: dialog.surface
        border.color: dialog.outline
        radius: dialog.corner
    }
    Overlay.modal: Rectangle { color: "#99000000" }

    header: Label {
        text: dialog.title
        topPadding: dialog.padding
        leftPadding: dialog.padding
        font.pixelSize: 22
        font.weight: Font.DemiBold
    }
    footer: DialogButtonBox {
        standardButtons: dialog.standardButtons
        background: Item {}
    }

    contentItem: ColumnLayout {
        spacing: 18

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            uniformCellWidths: true
            rowSpacing: 12
            columnSpacing: 12

            Repeater {
                model: [
                    { label: qsTr("Writing days"), value: dialog.activity.writingDays },
                    { label: qsTr("Current streak (days)"), value: dialog.activity.currentStreak },
                    { label: qsTr("Longest streak (days)"), value: dialog.activity.longestStreak },
                    { label: qsTr("Drafts"), value: dialog.activity.drafts },
                    { label: qsTr("Words"), value: dialog.activity.words },
                    { label: qsTr("Characters"), value: dialog.activity.characters }
                ]

                delegate: ColumnLayout {
                    id: metric
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        text: Number(metric.modelData.value ?? 0).toLocaleString(Qt.locale(), "f", 0)
                        font.pixelSize: 24
                        font.weight: Font.DemiBold
                    }
                    Label {
                        text: metric.modelData.label
                        color: dialog.muted
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 7

            Label {
                text: qsTr("Last 12 months")
                font.weight: Font.DemiBold
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Column {
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: monthHeader.height
                    spacing: calendar.cellSize + 2 * calendar.spacing

                    Repeater {
                        model: [qsTr("Mon"), qsTr("Wed"), qsTr("Fri")]
                        delegate: Label {
                            required property string modelData
                            height: calendar.cellSize
                            verticalAlignment: Text.AlignVCenter
                            font.pixelSize: 10
                            color: dialog.muted
                            text: modelData
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Item {
                        id: monthHeader
                        Layout.fillWidth: true
                        Layout.preferredHeight: 18

                        Repeater {
                            model: dialog.activity.months
                            delegate: Label {
                                required property var modelData
                                x: Math.min(modelData.week * (calendar.cellSize + calendar.spacing),
                                            monthHeader.width - implicitWidth)
                                font.pixelSize: 10
                                text: modelData.name
                                color: dialog.muted
                            }
                        }
                    }

                    Grid {
                        id: calendar
                        objectName: "writingCalendar"
                        Layout.fillWidth: true
                        rows: 7
                        columns: dialog.activity.weeks
                        flow: Grid.TopToBottom
                        spacing: 3
                        readonly property real cellSize: (width + spacing) / columns - spacing

                        Repeater {
                            model: dialog.activity.days
                            delegate: Rectangle {
                                id: day
                                required property var modelData
                                readonly property bool inRange: !!modelData.date
                                readonly property bool active: !!modelData.active
                                width: calendar.cellSize
                                height: width
                                radius: 2
                                color: !inRange ? "transparent" : active ? dialog.accent : dialog.outline

                                Accessible.ignored: !inRange
                                Accessible.role: Accessible.StaticText
                                Accessible.name: inRange ? (active
                                    ? qsTr("%1 · Writing day") : qsTr("%1 · No writing")).arg(modelData.date) : ""
                                HoverHandler { id: hover; enabled: day.inRange }
                                ToolTip.visible: hover.hovered
                                ToolTip.delay: 200
                                ToolTip.text: Accessible.name
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 6

                Rectangle { implicitWidth: 10; implicitHeight: 10; radius: 2; color: dialog.outline }
                Label { text: qsTr("No writing"); color: dialog.muted }
                Item { implicitWidth: 5 }
                Rectangle { implicitWidth: 10; implicitHeight: 10; radius: 2; color: dialog.accent }
                Label { text: qsTr("Writing day"); color: dialog.muted }
            }
        }
    }
}
