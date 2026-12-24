import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Baigong.Fang

Item {
    id: home
    required property Action create
    required property Action open
    signal picked(url project)

    RowLayout {
        anchors.centerIn: parent
        width: Math.min(1040, parent.width - 100)
        height: Math.min(parent.height - 140, 480)
        spacing: 56
        ColumnLayout {
            Layout.preferredWidth: 250
            Layout.maximumWidth: 265
            Layout.minimumWidth: 250
            Layout.alignment: Qt.AlignVCenter
            spacing: 14
            Row {
                spacing: 4
                Repeater {
                    model: [37, 30, 9, 30, 16]
                    Rectangle {
                        required property int modelData
                        required property int index
                        width: modelData
                        height: 13
                        color: index === 2 ? Theme.accent : Qt.alpha(Theme.accent, index % 2 ? .28 : .52)
                        radius: 2
                    }
                }
            }
            Label {
                text: "百工·剪"
                font.pixelSize: 37
                font.weight: Font.DemiBold
                color: Theme.ink
            }
            Caption {
                text: "多轨视频剪辑"
                font.pixelSize: 16
                Layout.bottomMargin: 18
            }
            Command {
                objectName: "newProject"
                primary: true
                action: home.create
                Layout.fillWidth: true
                implicitHeight: 42
            }
            Command {
                objectName: "openProject"
                action: home.open
                Layout.fillWidth: true
                implicitHeight: 42
            }
            Caption {
                text: "也可以将 .jian 工程拖到窗口中"
                Layout.alignment: Qt.AlignHCenter
            }
        }
        Rectangle {
            Layout.fillHeight: true
            implicitWidth: 1
            color: Theme.line
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 16
            Label {
                text: "最近项目"
                font.pixelSize: 18
                color: Theme.ink
                font.weight: Font.DemiBold
            }
            ListView {
                id: recent
                Layout.fillHeight: true
                Layout.fillWidth: true
                spacing: 5
                clip: true
                model: backend.recent
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: project
                    required property int index
                    required property var modelData
                    width: recent.width - 12
                    height: 68
                    radius: 6
                    color: choose.hovered ? Theme.soft : Theme.panel
                    AbstractButton {
                        id: choose
                        objectName: "recent" + project.index
                        anchors.fill: parent
                        anchors.rightMargin: 80
                        Accessible.name: project.modelData.name
                        onClicked: home.picked(project.modelData.url)
                        contentItem: ColumnLayout {
                            spacing: 4
                            RowLayout {
                                Layout.leftMargin: 15
                                Layout.fillWidth: true
                                Label {
                                    text: project.modelData.name
                                    textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    elide: Text.ElideMiddle
                                    font.weight: Font.DemiBold
                                    color: Theme.ink
                                }
                                Caption {
                                    text: project.modelData.date
                                }
                            }
                            Caption {
                                Layout.leftMargin: 15
                                text: project.modelData.path
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                            }
                        }
                    }
                    Command {
                        text: "移除"
                        hint: "只移除最近记录，保留工程文件"
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.right: parent.right
                        anchors.rightMargin: 9
                        onClicked: backend.forget(project.index)
                    }
                }
                Column {
                    visible: !recent.count
                    anchors.centerIn: parent
                    spacing: 10
                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        color: Theme.ink
                        font.pixelSize: 16
                        text: "还没有最近项目"
                    }
                    Caption {
                        text: "保存或打开工程后，可在这里继续剪辑。"
                    }
                }
            }
        }
    }
}
