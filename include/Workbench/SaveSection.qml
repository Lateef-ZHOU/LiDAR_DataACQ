// SaveSection —— 采集任务页右栏的「落盘」分区：存到本机目录。
//
// 单独成文件只因为任务页那份 .qml 已经不短，值与动作全归 `TaskPage`——落盘设置是这个任务的事（用户定）。
// 远程上传（SFTP 预上传）那一半本版删了（2026-10-14 用户定：总体方不要求、机制未定型，没有业务层，删了界面就干净），
// 后续版本加回来，已定的做法记在 CLAUDE.md 待办里。
//
// 契约（C++ 侧见 include/Workbench/TaskPage.h）：save（读写）、saveDir（读写，url）/ saveDirText（只读，显示用）。
// 保存位置是本机路径，只能选（PathField）：手敲或粘贴的串没法判断是不是合法路径。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var task
    title: qsTr("落盘")

    BoolField { text: qsTr("保存数据到本地"); value: root.task.save
                onCommitted: function (v) { root.task.save = v } }
    PathField { title: qsTr("选择保存目录")
                value: root.task.saveDir; text: root.task.saveDirText
                onCommitted: function (dir) { root.task.saveDir = dir } }

    Label {
        Layout.fillWidth: true
        text: qsTr("会话目录下还会按设备标识再分一层，多台设备同时采集不撞名。")
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
        color: palette.placeholderText
    }
}
