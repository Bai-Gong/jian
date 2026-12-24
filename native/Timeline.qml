import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Baigong.Fang
import Baigong.Jian

Panel {
    id: timeline
    required property var info
    required property Action cut
    required property Action erase
    property alias view: surface
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 1
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            Layout.leftMargin: 10
            Layout.rightMargin: 9
            spacing: 3
            Label {
                text: "时间线"
                font.weight: Font.DemiBold
                color: Theme.ink
                Layout.rightMargin: 8
            }
            ComboBox {
                id: sequences
                Layout.preferredWidth: Math.min(180, timeline.width * .15)
                model: timeline.info.sequences
                currentIndex: timeline.info.sequence
                onActivated: index => backend.chooseSequence(index)
            }
            Command {
                objectName: "newSequence"
                text: "+"
                hint: "新增序列"
                onClicked: backend.addSequence("")
            }
            Rectangle {
                implicitHeight: 20
                implicitWidth: 1
                color: Theme.line
            }
            Command {
                action: timeline.cut
                text: "切分"
                hint: "在播放头处切分所选片段"
                objectName: "split"
            }
            Command {
                action: timeline.erase
                text: "删除"
                objectName: "erase"
            }
            Command {
                text: "＋视频轨"
                objectName: "addVideo"
                onClicked: backend.addTrack(true)
            }
            Command {
                text: "＋音频轨"
                objectName: "addAudio"
                onClicked: backend.addTrack(false)
            }
            Item {
                Layout.fillWidth: true
            }
            Caption {
                text: Number(surface.zoom.toFixed(2)) + " px/s"
            }
            Command {
                text: "−"
                hint: "缩小时间线"
                onClicked: surface.magnify(.8)
            }
            Command {
                text: "＋"
                hint: "放大时间线"
                onClicked: surface.magnify(1.25)
            }
            Command {
                text: "适应"
                objectName: "fit"
                hint: "显示整个序列"
                onClicked: surface.fit()
            }
        }
        TimelineView {
            id: surface
            objectName: "timeline"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.rightMargin: vertical.visible ? 10 : 0
            studio: backend
            dark: Theme.dark
            contrast: Theme.contrast
        }
        ScrollBar {
            id: horizontal
            Layout.fillWidth: true
            Layout.leftMargin: 158
            Layout.preferredHeight: 11
            orientation: Qt.Horizontal
            active: true
            size: surface.visibleWidth
            position: surface.scrollX
            onPositionChanged: if (pressed)
                surface.scrollX = position
        }
    }
    ScrollBar {
        id: vertical
        width: 11
        y: surface.y + 30
        height: Math.max(0, surface.height - 30)
        anchors.right: parent.right
        visible: size < 1
        active: true
        size: surface.visibleHeight
        position: surface.scrollY
        onPositionChanged: if (pressed)
            surface.scrollY = position
    }
}
