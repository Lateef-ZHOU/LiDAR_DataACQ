// SaveSection —— 采集任务页右栏的「落盘」分区：**本地** 与 **预上传（SFTP）** 两个去向。
//
// 单独成文件只因为它长（任务页那份 .qml 已经不短），值与动作全归 `TaskPage`——
// **落盘设置是这个任务的事**（用户 2026-09-22：上传不另起一页，与采集任务里的落盘合并，
// 否则逻辑对不上：产出文件的是任务，决定它去哪儿的也该是任务）。
//
// ============================================================
// 契约（C++ 侧见 include/Workbench/TaskPage.h）
//   本地      save（参数对象，勾选族）/ saveDir（读写）
//   预上传    savePreUpload / host / userName / keyPath（都读写）、periodic（只读）
//   动作      testConnection() / syncNow() / startPeriodic() / stopPeriodic()
// ============================================================
//
// **预上传那一半本期只有界面**，业务层下一轮（见 TaskPage.h 头注里那份待办）。
// **不做交互门控**：凭据没填全时按钮照样能按，拒绝发生在 C++ 那头并记一条日志。
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Lidar

Section {
    id: root
    required property var task
    title: qsTr("落盘")

    // 一行「标签 + 输入框」，右边可挂一个浏览按钮。本分区就这一种形制，故就地写。
    component Field: RowLayout {
        id: field
        property alias label: name.text
        property alias placeholder: input.placeholderText
        property alias text: input.text
        property bool browsable: false
        signal browse
        signal edited(string value)

        Layout.fillWidth: true
        spacing: 8

        // 右栏只有 400 宽，**标签能短就短**：三个标签都是三个字（服务器 / 用户名 / 私钥），
        // 省下的宽度全给输入框——"该填什么"由占位字说，不必挤在标签里（用户 2026-09-22）。
        Label { id: name; Layout.preferredWidth: 70; elide: Text.ElideRight }
        TextField {
            id: input
            Layout.fillWidth: true
            // **必须给 preferredWidth**：TextField 的 implicitWidth 会跟着**里面的文字**长，
            // 而这里装的是完整目录路径 —— 不钉住，它就成了"一条长路径决定右栏该多宽"。
            Layout.preferredWidth: 120
            onEditingFinished: field.edited(text)
        }
        Button {
            visible: field.browsable
            text: qsTr("浏览…")
            onClicked: field.browse()
        }
    }

    // ── 本地 ──
    BoolField { text: qsTr("保存数据到本地"); value: root.task.save
                onCommitted: function (v) { root.task.save = v } }
    DirPicker { device: root.task } // 目录归任务（saveDir 属性），形制同各官邸

    Label {
        Layout.fillWidth: true
        text: qsTr("会话目录下还会按设备再分一层（hfnlDAQ / LidarQ450 / LidarQ640…），多台设备同时采集不撞名。")
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
        color: palette.placeholderText
    }

    // ── 预上传（SFTP）──
    Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; implicitHeight: 1; color: palette.mid }

    CheckBox {
        text: qsTr("保存数据到预上传")
        checked: root.task.savePreUpload
        onToggled: root.task.savePreUpload = checked
    }

    Field {
        label: qsTr("服务器")
        placeholder: qsTr("192.168.1.20 或 data.example.com")
        text: root.task.host
        onEdited: (value) => root.task.host = value
    }
    Field {
        // 「大小写敏感」挪进占位字而不留在标签里：标签列只有 118，写全会被省略号吃掉
        // ——而这句提醒放在**要输入的那个框里**本来就更该被看见。
        label: qsTr("用户名")
        placeholder: qsTr("大小写敏感")
        text: root.task.userName
        onEdited: (value) => root.task.userName = value
    }
    Field {
        label: qsTr("私钥")
        placeholder: qsTr("无口令私钥文件")
        text: root.task.keyPath
        browsable: true
        onEdited: (value) => root.task.keyPath = value
        onBrowse: keyDialog.open()
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("测试连接"); onClicked: root.task.testConnection() }
        Button { Layout.fillWidth: true; text: qsTr("立即同步"); onClicked: root.task.syncNow() }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("启动定期同步"); onClicked: root.task.startPeriodic() }
        Button { Layout.fillWidth: true; text: qsTr("关闭定期同步"); onClicked: root.task.stopPeriodic() }
    }

    Label {
        Layout.fillWidth: true
        text: root.task.periodic ? qsTr("定期同步：运行中") : qsTr("定期同步：未启动")
        color: palette.placeholderText
    }
    Label {
        Layout.fillWidth: true
        text: qsTr("只认无口令私钥；认证用用户名 + 私钥，不要密码。上传的业务层尚未接入，本期只保存设置。")
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
        color: palette.placeholderText
    }

    FileDialog {
        id: keyDialog
        title: qsTr("选择私钥文件")
        // 私钥常常没有扩展名（id_ed25519 / id_rsa），故第一项就是"所有文件"
        nameFilters: [qsTr("所有文件 (*)"), qsTr("PEM / OpenSSH 私钥 (*.pem *.key)")]
        onAccepted: root.task.keyPath = selectedFile.toString().replace(/^file:\/{3}/, "")
    }
}
