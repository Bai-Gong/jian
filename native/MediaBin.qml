import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Baigong.Fang
import Baigong.Pictures

Panel {
    id: bin
    required property var info
    required property Action addMedia
    readonly property var source: info.assets[info.asset] || null

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: "素材"
                font.weight: Font.DemiBold
                color: Theme.ink
            }
            Caption {
                text: bin.info.assets.length
            }
            Item {
                Layout.fillWidth: true
            }
            Command {
                action: bin.addMedia
                text: "导入…"
                checked: true
            }
        }
        Field {
            id: query
            Layout.fillWidth: true
            placeholderText: "按文件名筛选"
            onAccepted: files.forceActiveFocus()
        }
        ListView {
            id: files
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: bin.info.assets
            clip: true
            ScrollBar.vertical: ScrollBar {}
            delegate: AbstractButton {
                id: row
                required property int index
                required property var modelData
                width: files.width - 9
                visible: modelData.name.toLowerCase().includes(query.text.trim().toLowerCase())
                height: visible ? 66 : 0
                padding: 6
                objectName: "asset" + index
                Accessible.name: modelData.name
                onClicked: backend.selectAsset(index)
                onDoubleClicked: if (!modelData.issue)
                    backend.insert(index)
                ToolTip.visible: hovered
                ToolTip.delay: 450
                ToolTip.text: modelData.issue || modelData.path
                background: Rectangle {
                    color: bin.info.asset === row.index ? Theme.soft : row.hovered ? Theme.canvas : "transparent"
                    radius: 6
                    border.color: row.visualFocus ? Theme.accent : "transparent"
                }
                contentItem: RowLayout {
                    spacing: 8
                    Rectangle {
                        Layout.preferredWidth: Math.max(42, Math.min(76, bin.width * .28))
                        Layout.preferredHeight: 44
                        color: row.modelData.kind === "audio" ? Theme.raised : "#11171a"
                        radius: 3
                        Picture {
                            id: poster
                            anchors.fill: parent
                            image: backend.poster(row.modelData.id)
                        }
                        Caption {
                            visible: poster.empty
                            anchors.centerIn: parent
                            color: row.modelData.kind === "audio" ? Theme.accent : "white"
                            text: row.modelData.issue ? "缺失" : "音频"
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Label {
                            text: row.modelData.name
                            Layout.fillWidth: true
                            elide: Text.ElideMiddle
                            textFormat: Text.PlainText
                            color: row.modelData.issue ? Theme.danger : Theme.ink
                        }
                        Caption {
                            text: row.modelData.duration
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }
                }
            }
            Caption {
                anchors.centerIn: parent
                width: parent.width - 20
                visible: !files.count
                text: "拖入视频、音频或图片\n双击素材插入时间线"
                horizontalAlignment: Text.AlignHCenter
                lineHeight: 1.6
            }
        }
        Caption {
            Layout.fillWidth: true
            elide: Text.ElideRight
            color: bin.source?.issue ? Theme.danger : Theme.dim
            text: bin.source ? bin.source.issue || bin.source.resolution + (bin.source.streams ? "   ·   " + bin.source.streams + " 条音轨" : "") : ""
        }
        RowLayout {
            Layout.fillWidth: true
            enabled: !!bin.source
            Command {
                text: "移除"
                hint: "从项目移除，保留原文件"
                onClicked: backend.removeAsset(bin.info.asset)
            }
            Item {
                Layout.fillWidth: true
            }
            Command {
                objectName: "insert"
                primary: true
                text: "插入时间线"
                enabled: !bin.source?.issue
                onClicked: backend.insert(bin.info.asset)
            }
        }
    }
    Connections {
        target: backend
        function onInstalled() {
            query.clear();
            files.positionViewAtBeginning();
        }
    }
}
