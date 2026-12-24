import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Baigong.Fang
import Baigong.Pictures
import Baigong.Jian

Panel {
    id: monitor
    required property var info
    readonly property Preview player: backend.preview
    readonly property var selected: info.selection
    readonly property bool modifiable: !!selected.video && !selected.locked && player.position >= selected.start && player.position < selected.end
    readonly property var tools: [
        {
            name: "移动",
            id: "move",
            key: "V"
        },
        {
            name: "缩放",
            id: "scale",
            key: "T"
        },
        {
            name: "旋转",
            id: "rotate",
            key: "R"
        },
        {
            name: "抓手",
            id: "pan",
            key: "H"
        },
        {
            name: "放大",
            id: "zoom",
            key: "Z"
        }
    ]
    property string tool: "move"
    property real zoom: 1
    property point offset: Qt.point(0, 0)
    function reset() {
        zoom = 1;
        offset = Qt.point(0, 0);
    }
    function magnify(x, y, factor) {
        const next = Math.min(8, Math.max(.1, zoom * factor));
        const dx = x - canvas.width / 2, dy = y - canvas.height / 2;
        offset = Qt.point(dx - (dx - offset.x) * next / zoom, dy - (dy - offset.y) * next / zoom);
        zoom = next;
    }
    function toggle() {
        if (player.playing)
            player.pause();
        else if (player.ready)
            player.play();
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 9
            Layout.rightMargin: 9
            Layout.preferredHeight: 44
            spacing: 1
            Label {
                visible: monitor.width > 504
                text: "节目"
                font.weight: Font.DemiBold
                color: Theme.ink
                Layout.rightMargin: 10
            }
            Repeater {
                model: monitor.tools
                Command {
                    required property var modelData
                    objectName: "tool-" + modelData.id
                    implicitWidth: monitor.width < 460 ? 43 : 54
                    leftPadding: 4
                    rightPadding: 4
                    text: modelData.name
                    hint: modelData.name + "  (" + modelData.key + ")" + (modelData.id === "zoom" ? " · 按住 Alt 缩小" : "")
                    checked: monitor.tool === modelData.id
                    onClicked: monitor.tool = modelData.id
                }
            }
            Item {
                Layout.fillWidth: true
            }
            Command {
                text: Math.round(monitor.zoom * 100) + "%"
                hint: "恢复适应窗口"
                onClicked: monitor.reset()
            }
        }
        Rectangle {
            id: canvas
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 100
            color: "#151b1e"
            clip: true
            readonly property real factor: Math.max(.001, Math.min((width - 20) / monitor.info.width, (height - 20) / monitor.info.height)) * monitor.zoom
            Rectangle {
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: monitor.offset.x
                anchors.verticalCenterOffset: monitor.offset.y
                width: monitor.info.width * canvas.factor
                height: monitor.info.height * canvas.factor
                color: "black"
                visible: monitor.player.duration > 0
                Picture {
                    id: output
                    objectName: "program"
                    anchors.fill: parent
                    image: monitor.player.frame
                }
            }
            Caption {
                anchors.centerIn: parent
                width: parent.width - 36
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                maximumLineCount: 6
                elide: Text.ElideRight
                text: monitor.player.error || (!monitor.player.duration ? "在时间线中添加片段以预览画面" : output.empty ? "正在读取画面…" : "")
                color: monitor.player.error ? "#ffcbc5" : "#d3dfe3"
            }
            MouseArea {
                id: drag
                objectName: "canvas"
                anchors.fill: parent
                property string mode: ""
                property point origin
                property point start
                property real scaleAtPress
                cursorShape: monitor.tool === "pan" ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : monitor.tool === "zoom" ? Qt.CrossCursor : monitor.modifiable ? Qt.SizeAllCursor : Qt.ArrowCursor
                onPressed: mouse => {
                    forceActiveFocus();
                    origin = Qt.point(mouse.x, mouse.y);
                    start = monitor.offset;
                    scaleAtPress = canvas.factor;
                    mode = monitor.tool;
                    if (mode === "zoom") {
                        monitor.magnify(mouse.x, mouse.y, mouse.modifiers & Qt.AltModifier ? 0.8 : 1.25);
                    } else if (mode !== "pan") {
                        if (!monitor.modifiable) {
                            mode = "";
                            return;
                        }
                        if (mouse.modifiers & Qt.ShiftModifier)
                            mode = "scale";
                        else if (mouse.modifiers & Qt.AltModifier)
                            mode = "rotate";
                        backend.beginDrag(mode);
                    }
                }
                onPositionChanged: mouse => {
                    if (!pressed || !mode || mode === "zoom")
                        return;
                    const dx = mouse.x - origin.x, dy = mouse.y - origin.y;
                    if (mode === "pan")
                        monitor.offset = Qt.point(start.x + dx, start.y + dy);
                    else
                        backend.drag(dx / scaleAtPress, dy / scaleAtPress);
                }
                onReleased: {
                    backend.endDrag();
                    mode = "";
                }
                onCanceled: {
                    backend.endDrag(false);
                    mode = "";
                }
                onWheel: event => {
                    if (!pressed)
                        monitor.magnify(event.x, event.y, Math.pow(1.15, event.angleDelta.y / 120));
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 45
            Layout.leftMargin: 10
            Layout.rightMargin: 8
            spacing: 1
            Caption {
                text: monitor.player.clock
                font.family: "monospace"
                color: Theme.accent
                font.weight: Font.DemiBold
            }
            Item {
                Layout.fillWidth: true
            }
            Command {
                text: "‹"
                font.pixelSize: 22
                hint: "上一帧  (←)"
                enabled: monitor.player.duration > 0
                onClicked: monitor.player.step(-1)
            }
            Command {
                objectName: "play"
                text: monitor.player.playing ? "暂停" : "播放"
                checked: monitor.player.playing
                hint: "播放或暂停  (空格)"
                enabled: monitor.player.ready
                onClicked: monitor.toggle()
            }
            Command {
                text: "›"
                font.pixelSize: 22
                hint: "下一帧  (→)"
                enabled: monitor.player.duration > 0
                onClicked: monitor.player.step(1)
            }
            Item {
                Layout.fillWidth: true
            }
            Caption {
                visible: monitor.width > 470
                text: monitor.player.total
                font.family: "monospace"
                Layout.rightMargin: 10
            }
            Command {
                objectName: "mutePreview"
                text: monitor.player.muted ? "已静音" : "静音"
                checked: monitor.player.muted
                hint: "只切换预览声音，保留导出设置"
                onClicked: monitor.player.muted = !monitor.player.muted
            }
        }
    }
}
