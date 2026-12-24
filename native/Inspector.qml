import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Baigong.Fang
import Baigong.Jian

Panel {
    id: inspector
    required property var info
    readonly property var clip: info.selection
    readonly property var track: info.tracks[info.track] || null
    readonly property Preview player: backend.preview
    readonly property string clipId: clip.id || ""
    readonly property var params: info.selected ? backend.parameters(player.position) : ({})
    readonly property bool inside: info.selected > 0 && player.position >= clip.start && player.position <= clip.end
    property bool tracks: false
    onClipIdChanged: {
        if (clipId)
            tracks = false;
    }

    component ValueRow: RowLayout {
        id: row
        required property string code
        required property string label
        property real multiplier: 1
        readonly property var param: inspector.params[code] || ({})
        readonly property string pretty: String(Number(((param.value || 0) * multiplier).toFixed(4)))
        Layout.fillWidth: true
        spacing: 2
        Label {
            text: row.label
            font.pixelSize: 12
            Layout.preferredWidth: 63
            color: Theme.ink
        }
        Field {
            id: input
            objectName: "field-" + row.code
            Layout.fillWidth: true
            Layout.minimumWidth: 60
            Layout.preferredWidth: 70
            horizontalAlignment: Text.AlignRight
            enabled: !inspector.clip.locked && (!row.param.animated || inspector.inside)
            Accessible.name: row.label
            selectByMouse: true
            text: row.pretty
            validator: DoubleValidator {
                locale: "C"
                decimals: 6
                notation: DoubleValidator.StandardNotation
            }
            onActiveFocusChanged: if (activeFocus) {
                inspector.player.pause();
                selectAll();
            }
            onEditingFinished: {
                if (text.trim() && Number(text) !== Number(row.pretty) && acceptableInput)
                    backend.setValue(row.code, Number(text) / row.multiplier);
                text = Qt.binding(() => row.pretty);
            }
            onAccepted: inspector.forceActiveFocus()
            Keys.onEscapePressed: {
                text = Qt.binding(() => row.pretty);
                inspector.forceActiveFocus();
            }
        }
        Command {
            implicitWidth: 25
            leftPadding: 2
            rightPadding: 2
            text: "‹"
            font.pixelSize: 19
            hint: "上一个关键帧"
            enabled: row.param.previous >= 0
            onClicked: inspector.player.seek(row.param.previous)
        }
        Command {
            objectName: "key-" + row.code
            implicitWidth: 26
            leftPadding: 2
            rightPadding: 2
            text: row.param.exact ? "◆" : "◇"
            checked: !!row.param.animated
            hint: (row.param.exact ? "删除" : "添加") + row.label + "关键帧   ·   " + (row.param.count || 0) + " 个"
            enabled: !inspector.clip.locked && inspector.inside
            onClicked: backend.toggleKey(row.code)
        }
        Command {
            implicitWidth: 25
            leftPadding: 2
            rightPadding: 2
            text: "›"
            font.pixelSize: 19
            hint: "下一个关键帧"
            enabled: row.param.next >= 0
            onClicked: inspector.player.seek(row.param.next)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            Command {
                text: "属性"
                objectName: "showClip"
                checked: !inspector.tracks
                onClicked: inspector.tracks = false
            }
            Command {
                text: "轨道"
                objectName: "showTracks"
                checked: inspector.tracks
                onClicked: inspector.tracks = true
            }
            Item {
                Layout.fillWidth: true
            }
            Caption {
                text: inspector.tracks ? inspector.info.tracks.length + " 条" : inspector.info.selected > 1 ? "已选 " + inspector.info.selected : ""
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.line
        }
        ScrollView {
            id: properties
            visible: !inspector.tracks
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                width: properties.availableWidth - 8
                spacing: 9
                Label {
                    Layout.fillWidth: true
                    font.weight: Font.DemiBold
                    elide: Text.ElideMiddle
                    textFormat: Text.PlainText
                    text: inspector.clip.name || inspector.info.sequenceName
                }
                Caption {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: inspector.info.selected ? (inspector.track?.name || "") + "    " + inspector.clip.duration + (inspector.clip.locked ? "    已锁定" : "") : inspector.info.width + " × " + inspector.info.height + "    " + Number(inspector.info.fps.toFixed(3)) + " fps"
                }
                Caption {
                    visible: !inspector.info.selected
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: "选择时间线上的片段，可在这里精确调整属性。"
                }
                ValueRow {
                    code: "x"
                    label: "水平 px"
                    visible: !!inspector.clip.video
                }
                ValueRow {
                    code: "y"
                    label: "垂直 px"
                    visible: !!inspector.clip.video
                }
                ValueRow {
                    code: "scale"
                    label: "缩放 %"
                    multiplier: 100
                    visible: !!inspector.clip.video
                }
                ValueRow {
                    code: "rotation"
                    label: "旋转 °"
                    visible: !!inspector.clip.video
                }
                ValueRow {
                    code: "opacity"
                    label: "不透明 %"
                    multiplier: 100
                    visible: !!inspector.clip.video
                }
                ValueRow {
                    code: "gain"
                    label: "音量 %"
                    multiplier: 100
                    visible: !!inspector.clip.audio
                }
                ValueRow {
                    code: "pan"
                    label: "声像 %"
                    multiplier: 100
                    visible: !!inspector.clip.audio
                }
                Caption {
                    visible: !!inspector.info.selected
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: inspector.inside ? "菱形切换当前关键帧，左右箭头定位到相邻关键帧。" : "将播放头移入片段后，可编辑关键帧。"
                }
                Command {
                    visible: !!inspector.info.selected && !inspector.inside
                    text: "定位到片段开头"
                    onClicked: inspector.player.seek(Math.round(inspector.clip.start))
                }
            }
        }
        ColumnLayout {
            visible: inspector.tracks
            Layout.fillWidth: true
            Layout.fillHeight: true
            ListView {
                id: rows
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: inspector.info.tracks
                ScrollBar.vertical: ScrollBar {}
                delegate: Command {
                    required property int index
                    required property var modelData
                    width: rows.width - 10
                    implicitHeight: 36
                    checked: inspector.info.track === index
                    text: (modelData.video ? "视频  " : "音频  ") + modelData.name + "   ·   " + modelData.count + " 段" + (modelData.locked ? "   锁定" : "") + (modelData.muted ? "   M" : "") + (modelData.solo ? "   S" : "")
                    onClicked: backend.selectTrack(index)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                enabled: !!inspector.track
                Field {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 104
                    text: inspector.track?.name || ""
                    maximumLength: 128
                    placeholderText: "轨道名"
                    onEditingFinished: {
                        if (inspector.track && text.trim() && text !== inspector.track.name)
                            backend.editTrack(inspector.info.track, text, inspector.track.height);
                        text = Qt.binding(() => inspector.track?.name || "");
                    }
                }
                Caption {
                    text: "高度"
                }
                SpinBox {
                    id: heightBox
                    Layout.preferredWidth: 126
                    from: 44
                    to: 240
                    stepSize: 8
                    value: Math.round(inspector.track?.height || 60)
                    onValueModified: backend.editTrack(inspector.info.track, inspector.track.name, value)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 0
                enabled: !!inspector.track
                Command {
                    text: inspector.track?.video ? "隐藏" : "静音"
                    checked: !!inspector.track?.muted
                    onClicked: backend.trackAction(inspector.info.track, "mute")
                }
                Command {
                    visible: !inspector.track?.video
                    text: "独奏"
                    checked: !!inspector.track?.solo
                    onClicked: backend.trackAction(inspector.info.track, "solo")
                }
                Command {
                    text: "锁定"
                    checked: !!inspector.track?.locked
                    onClicked: backend.trackAction(inspector.info.track, "lock")
                }
                Item {
                    Layout.fillWidth: true
                }
                Command {
                    text: "删除"
                    destructive: true
                    enabled: !inspector.track?.locked
                    onClicked: removeTrack.open()
                }
            }
        }
    }
    Dialog {
        id: removeTrack
        implicitWidth: 365
        parent: Overlay.overlay
        anchors.centerIn: parent
        title: "删除轨道"
        modal: true
        Label {
            text: "同时移除这条轨道中的 " + (inspector.track?.count || 0) + " 个片段？"
        }
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: backend.trackAction(inspector.info.track, "remove")
    }
}
