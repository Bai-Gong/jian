import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Baigong.Fang
import Baigong.Jian

Workspace {
    id: root
    readonly property var info: backend.info
    readonly property Preview player: backend.preview
    readonly property bool available: !reporting && !backend.busy && !discard.visible && !saveDialog.visible && !setup.visible && !publishDialog.visible && !mediaDialog.visible
    readonly property bool ready: backend.opened && available
    readonly property bool editing: activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit
    readonly property bool commands: ready && !editing
    property bool forceQuit: false
    property var incoming: []
    property string message: ""
    minimumWidth: 1010
    minimumHeight: 660
    title: (backend.busy ? backend.job + " " + Math.round(backend.progress * 100) + "%   " : "") + (backend.opened ? (backend.modified ? "● " : "") + info.file + "   —   " : "") + "百工·剪"
    openTitle: "打开项目"
    openFilters: ["剪项目 (*.jian)", "所有文件 (*)"]
    statusText: backend.busy ? backend.job + "…" : message || (backend.opened ? info.path || "未保存的项目" : "打开或新建项目")
    detailText: backend.opened ? info.width + " × " + info.height + "    " + Number(info.fps.toFixed(3)) + " fps   ·   " + player.total : ""
    acceptDrops: available

    function finishEdit() {
        if (editing && backend.opened)
            monitor.forceActiveFocus();
        backend.endDrag();
    }
    function check(kind, file) {
        if (!available)
            return;
        finishEdit();
        player.pause();
        if (backend.modified) {
            discard.next = kind;
            discard.file = file || "";
            discard.open();
        } else
            proceed(kind, file);
    }
    function proceed(kind, file) {
        if (kind === "open")
            backend.openProject(file);
        else if (kind === "new")
            backend.create();
        else if (kind === "home")
            backend.closeProject();
        else if (kind === "quit") {
            forceQuit = true;
            root.close();
        }
    }
    function save(copy) {
        finishEdit();
        if (copy || !info.path)
            saveDialog.open();
        else
            backend.save();
    }
    function openExternal(url: url) {
        incoming = incoming.concat([url]);
        route.restart();
    }
    function adjustInspector(delta) {
        inspector.SplitView.preferredWidth = Math.min(inspector.SplitView.maximumWidth, Math.max(inspector.SplitView.minimumWidth, inspector.width + delta));
    }
    function adjustTimeline(delta) {
        timeline.SplitView.preferredHeight = Math.min(editor.height - 252, Math.max(timeline.SplitView.minimumHeight, timeline.height + delta));
    }
    function resetLayout() {
        bin.SplitView.preferredWidth = 254;
        inspector.SplitView.preferredWidth = 290;
        timeline.SplitView.preferredHeight = 282;
        monitor.reset();
        timeline.view.resetView();
    }
    onClosing: event => {
        if (forceQuit)
            return;
        if (available)
            finishEdit();
        if (!available) {
            event.accepted = false;
            if (backend.busy)
                root.report("请先取消当前操作，或等待处理完成。");
        } else if (backend.modified) {
            event.accepted = false;
            check("quit");
        }
    }
    Timer {
        id: route
        interval: 30
        onTriggered: {
            const files = root.incoming;
            root.incoming = [];
            root.filesChosen(files);
        }
    }
    onFilesChosen: files => {
        if (!files.length || reporting)
            return;
        if (!available) {
            root.report("请在当前操作结束后打开文件。");
            return;
        }
        if (Array.from(files).some(f => String(f).toLowerCase().endsWith(".jian"))) {
            if (files.length !== 1)
                root.report("请单独打开一个 .jian 项目文件。");
            else
                check("open", files[0]);
        } else {
            if (!backend.opened)
                backend.create();
            backend.importFiles(files);
        }
    }
    Connections {
        target: backend
        function onInstalled() {
            monitor.reset();
            monitor.tool = "move";
            inspector.tracks = false;
            timeline.view.resetView();
            root.message = "";
        }
        function onSaved() {
            root.message = "已保存   " + root.info.file;
            hideMessage.restart();
            if (discard.waiting) {
                discard.waiting = false;
                root.proceed(discard.next, discard.file);
            }
        }
        function onNotice(message) {
            root.message = message;
            hideMessage.restart();
        }
        function onFailed(message) {
            discard.waiting = false;
            root.report(message);
        }
    }
    Timer {
        id: hideMessage
        interval: 6500
        onTriggered: root.message = ""
    }
    Dialog {
        id: discard
        focus: true
        objectName: "unsaved"
        property string next
        property url file
        property bool waiting: false
        anchors.centerIn: parent
        modal: true
        title: "当前项目有未保存的更改"
        contentItem: Label {
            text: "是否先保存“" + root.info.file + "”？"
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        width: 410
        footer: DialogButtonBox {
            Command {
                objectName: "discard"
                text: "不保存"
                destructive: true
                DialogButtonBox.buttonRole: DialogButtonBox.DestructiveRole
            }
            Command {
                objectName: "cancelSwitch"
                text: "取消"
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
            Command {
                objectName: "saveSwitch"
                text: "保存"
                primary: true
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }
        onAccepted: {
            waiting = true;
            root.save(false);
        }
        onRejected: waiting = false
        onDiscarded: {
            waiting = false;
            close();
            root.proceed(next, file);
        }
    }
    FileDialog {
        id: saveDialog
        objectName: "saveDialog"
        title: "保存项目"
        fileMode: FileDialog.SaveFile
        nameFilters: ["剪项目 (*.jian)"]
        defaultSuffix: "jian"
        onAccepted: backend.save(selectedFile)
        onRejected: discard.waiting = false
    }
    FileDialog {
        id: mediaDialog
        fileMode: FileDialog.OpenFiles
        title: "导入素材"
        nameFilters: ["媒体文件 (*.mp4 *.m4v *.mov *.m4a *.wav *.wave *.mp3 *.flac *.aac *.latm *.jpg *.jpeg *.png *.bmp *.webp)", "所有文件 (*)"]
        onAccepted: backend.importFiles(selectedFiles)
    }
    FileDialog {
        id: publishDialog
        title: "导出 MP4 到新文件"
        fileMode: FileDialog.SaveFile
        nameFilters: ["H.264 视频 (*.mp4)"]
        defaultSuffix: "mp4"
        onAccepted: backend.exportVideo(selectedFile)
    }
    Setup {
        id: setup
    }
    Action {
        id: createProject
        text: "新建项目"
        shortcut: StandardKey.New
        enabled: root.available
        onTriggered: root.check("new")
    }
    Action {
        id: openProject
        text: "打开项目…"
        shortcut: StandardKey.Open
        enabled: root.available
        onTriggered: root.chooseFiles()
    }
    Action {
        id: saveProject
        text: "保存项目"
        shortcut: StandardKey.Save
        enabled: root.ready
        onTriggered: root.save(false)
    }
    Action {
        id: saveCopy
        text: "项目另存为…"
        shortcut: StandardKey.SaveAs
        enabled: root.ready
        onTriggered: root.save(true)
    }
    Action {
        id: goHome
        text: "返回项目选择"
        enabled: root.ready
        onTriggered: root.check("home")
    }
    Action {
        id: importMedia
        text: "导入素材…"
        shortcut: "Ctrl+I"
        enabled: root.ready
        onTriggered: mediaDialog.open()
    }
    Action {
        id: publish
        text: "导出 MP4…"
        shortcut: "Ctrl+M"
        enabled: root.ready && root.player.duration > 0
        onTriggered: publishDialog.open()
    }
    Action {
        id: interrupt
        text: "取消" + backend.job
        enabled: backend.canCancel
        onTriggered: backend.cancel()
    }
    Action {
        id: undo
        text: "撤销"
        shortcut: StandardKey.Undo
        enabled: root.commands && root.info.undo
        onTriggered: backend.undo()
    }
    Action {
        id: redo
        text: "重做"
        shortcut: StandardKey.Redo
        enabled: root.commands && root.info.redo
        onTriggered: backend.redo()
    }
    Action {
        id: split
        text: "切分片段"
        shortcut: "Ctrl+K"
        enabled: root.commands && root.player.duration > 0
        onTriggered: backend.split(false)
    }
    Action {
        id: remove
        text: "删除片段"
        shortcut: "Delete"
        enabled: root.commands && root.info.selected > 0
        onTriggered: backend.erase()
    }
    Action {
        id: configure
        text: "项目与序列设置…"
        enabled: root.ready
        onTriggered: setup.open()
    }
    Action {
        id: reset
        text: "重置工作区"
        enabled: root.ready
        onTriggered: root.resetLayout()
    }
    Shortcut {
        sequence: "Backspace"
        enabled: remove.enabled
        onActivated: backend.erase()
    }
    Shortcut {
        sequence: "Space"
        enabled: root.commands
        onActivated: monitor.toggle()
    }
    Shortcut {
        sequence: "Left"
        enabled: root.commands
        onActivated: root.player.step(-1)
    }
    Shortcut {
        sequence: "Right"
        enabled: root.commands
        onActivated: root.player.step(1)
    }
    Shortcut {
        sequence: "Home"
        enabled: root.commands
        onActivated: {
            root.player.seek(0);
            timeline.view.reveal();
        }
    }
    Shortcut {
        sequence: "End"
        enabled: root.commands
        onActivated: {
            root.player.seek(root.player.duration);
            timeline.view.reveal();
        }
    }
    Instantiator {
        model: monitor.tools
        delegate: Shortcut {
            required property var modelData
            enabled: root.commands
            sequence: modelData.key
            onActivated: monitor.tool = modelData.id
        }
    }
    menuBar: MenuBar {
        Menu {
            title: "文件"
            MenuItem {
                action: createProject
            }
            MenuItem {
                action: openProject
            }
            MenuItem {
                action: goHome
            }
            MenuSeparator {}
            MenuItem {
                action: saveProject
            }
            MenuItem {
                action: saveCopy
            }
            MenuSeparator {}
            MenuItem {
                action: importMedia
            }
            MenuItem {
                action: publish
            }
            MenuItem {
                action: interrupt
            }
        }
        Menu {
            title: "编辑"
            MenuItem {
                action: undo
            }
            MenuItem {
                action: redo
            }
            MenuSeparator {}
            MenuItem {
                text: "全选片段"
                action: Action {
                    text: "全选片段"
                    shortcut: StandardKey.SelectAll
                    enabled: root.commands
                    onTriggered: backend.selectAll()
                }
            }
            MenuItem {
                action: split
            }
            MenuItem {
                action: Action {
                    text: "切分所有轨道"
                    shortcut: "Ctrl+Shift+K"
                    enabled: split.enabled
                    onTriggered: backend.split(true)
                }
            }
            MenuItem {
                action: remove
            }
        }
        Menu {
            title: "序列"
            MenuItem {
                action: configure
            }
            MenuItem {
                text: "新建序列"
                enabled: root.ready
                onTriggered: backend.addSequence("")
            }
            MenuItem {
                text: "添加视频轨道"
                enabled: root.ready
                onTriggered: backend.addTrack(true)
            }
            MenuItem {
                text: "添加音频轨道"
                enabled: root.ready
                onTriggered: backend.addTrack(false)
            }
        }
        Menu {
            title: "窗口"
            MenuItem {
                action: Action {
                    text: "加宽属性面板"
                    enabled: root.commands
                    shortcut: "Ctrl+Alt+Left"
                    onTriggered: root.adjustInspector(16)
                }
            }
            MenuItem {
                action: Action {
                    text: "缩窄属性面板"
                    enabled: root.commands
                    shortcut: "Ctrl+Alt+Right"
                    onTriggered: root.adjustInspector(-16)
                }
            }
            MenuItem {
                action: Action {
                    text: "加高时间线"
                    enabled: root.commands
                    shortcut: "Ctrl+Alt+Up"
                    onTriggered: root.adjustTimeline(16)
                }
            }
            MenuItem {
                action: Action {
                    text: "降低时间线"
                    enabled: root.commands
                    shortcut: "Ctrl+Alt+Down"
                    onTriggered: root.adjustTimeline(-16)
                }
            }
            MenuSeparator {}
            MenuItem {
                action: reset
            }
            MenuItem {
                text: "显示完整时间线"
                enabled: root.ready
                onTriggered: timeline.view.fit()
            }
            MenuItem {
                text: "定位播放头"
                enabled: root.ready
                onTriggered: timeline.view.reveal()
            }
        }
    }
    header: Strip {
        visible: backend.opened || backend.busy
        Command {
            objectName: "home"
            text: "‹   项目"
            hint: "返回项目选择"
            action: goHome
        }
        Label {
            text: (backend.modified ? "●   " : "") + root.info.file
            textFormat: Text.PlainText
            font.weight: Font.DemiBold
            elide: Text.ElideMiddle
            Layout.fillWidth: true
        }
        Command {
            action: configure
            text: "设置"
        }
        Command {
            objectName: "undo"
            action: undo
        }
        Command {
            objectName: "redo"
            action: redo
        }
        Command {
            objectName: "save"
            action: saveProject
            text: "保存"
        }
        ProgressBar {
            visible: backend.busy
            value: backend.progress
            indeterminate: backend.progress === 0
            Layout.preferredWidth: 120
        }
        Command {
            visible: backend.canCancel
            action: interrupt
        }
        Command {
            objectName: "publish"
            visible: !backend.busy
            action: publish
            primary: true
        }
    }
    Home {
        anchors.fill: parent
        visible: !backend.opened
        enabled: root.available
        create: createProject
        open: openProject
        onPicked: project => root.check("open", project)
    }
    component Divider: Rectangle {
        implicitWidth: 6
        implicitHeight: 6
        color: SplitHandle.hovered || SplitHandle.pressed ? Theme.accent : Theme.canvas
    }
    SplitView {
        id: editor
        anchors.fill: parent
        anchors.margins: 7
        visible: backend.opened
        enabled: !backend.busy
        orientation: Qt.Vertical
        handle: Divider {}
        SplitView {
            orientation: Qt.Horizontal
            SplitView.fillHeight: true
            SplitView.minimumHeight: 246
            handle: Divider {}
            MediaBin {
                id: bin
                info: root.info
                addMedia: importMedia
                SplitView.preferredWidth: 254
                SplitView.minimumWidth: 198
                SplitView.maximumWidth: Math.max(198, Math.min(460, root.width - 685))
            }
            Monitor {
                id: monitor
                objectName: "monitor"
                info: root.info
                SplitView.fillWidth: true
                SplitView.minimumWidth: 338
            }
            Inspector {
                id: inspector
                objectName: "inspector"
                info: root.info
                SplitView.preferredWidth: 290
                SplitView.minimumWidth: 258
                SplitView.maximumWidth: Math.max(258, Math.min(460, root.width - bin.width - 380))
            }
        }
        Timeline {
            id: timeline
            objectName: "timelinePane"
            info: root.info
            cut: split
            erase: remove
            SplitView.preferredHeight: 282
            SplitView.minimumHeight: 174
        }
    }
}
