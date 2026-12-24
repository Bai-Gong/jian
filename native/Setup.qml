import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Baigong.Fang

Dialog {
    id: setup
    anchors.centerIn: parent
    modal: true
    title: "项目与序列设置"
    width: 410
    standardButtons: Dialog.Ok | Dialog.Cancel
    onAboutToShow: {
        const s = backend.info;
        project.text = s.name;
        name.text = s.sequenceName;
        w.text = s.width;
        h.text = s.height;
        rate.text = s.fps;
    }
    onAccepted: backend.configure(project.text, name.text, Number(w.text), Number(h.text), Number(rate.text))
    GridLayout {
        anchors.fill: parent
        columns: 2
        rowSpacing: 12
        columnSpacing: 24
        Label {
            text: "项目名称"
        }
        Field {
            id: project
            Layout.fillWidth: true
            maximumLength: 128
        }
        Label {
            text: "当前序列"
        }
        Field {
            id: name
            Layout.fillWidth: true
            maximumLength: 128
        }
        Label {
            text: "画面大小"
        }
        RowLayout {
            Layout.fillWidth: true
            Field {
                id: w
                Layout.fillWidth: true
                Layout.preferredWidth: 85
                validator: IntValidator {
                    bottom: 2
                    top: 8192
                }
            }
            Caption {
                text: "×"
            }
            Field {
                id: h
                Layout.fillWidth: true
                Layout.preferredWidth: 85
                validator: IntValidator {
                    bottom: 2
                    top: 8192
                }
            }
            Caption {
                text: "px"
            }
        }
        Label {
            text: "帧率"
        }
        Field {
            id: rate
            Layout.fillWidth: true
            validator: DoubleValidator {
                locale: "C"
                bottom: 1
                top: 240
            }
        }
        Caption {
            Layout.columnSpan: 2
            text: "宽高使用 2 至 8192 的偶数，帧率范围为 1 至 240。"
        }
    }
}
