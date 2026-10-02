// SaveSection —— 采集任务页右栏的「落盘」分区：**本地** 与 **预上传（SFTP）** 两个去向。
//
// 单独成文件只因为它长（任务页那份 .qml 已经不短），值与动作全归 `TaskPage`——
// **落盘设置是这个任务的事**（用户定：上传不另起一页，与采集任务里的落盘合并，
// 否则逻辑对不上：产出文件的是任务，决定它去哪儿的也该是任务）。
//
// ============================================================
// 契约（C++ 侧见 include/Workbench/TaskPage.h）
//   本地      save（读写）、saveDir（读写，url）/ saveDirText（只读，显示用）
//   预上传    savePreUpload / host / userName（都读写）、keyFile（读写，url）/ keyFileText（只读，
//             显示用）、periodic（只读）
//   动作      testConnection() / syncNow() / startPeriodic() / stopPeriodic()
// ============================================================
//
// **哪些要敲、哪些只能选**（用户定）：
//   · 服务器、用户名**非敲不可**，于是各配一个校验器把合法性答完——服务器只收 IPv4（不收域名：
//     课题组的用户不会去部署域名解析），用户名按 Linux 的规矩；
//   · 私钥与保存位置是**本机路径，只能选**（PathField）：手敲或粘贴的串没法判断是不是合法路径。
//
// **预上传那一半本期只有界面**，业务层下一轮（见 TaskPage.h 头注里那份待办）。
// **不做交互门控**：凭据没填全时按钮照样能按，拒绝发生在 C++ 那头并记一条日志。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Lidar

Section {
    id: root
    required property var task
    title: qsTr("落盘")

    // 右栏只有 400 宽，**标签能短就短**（用户定）：三个标签都在三个字以内（服务器 / 用户名 / 私钥），
    // 省下的宽度全给右边——"该填什么"由占位字说，不挤在标签里。
    readonly property int shortLabel: 70

    // ── 本地 ──
    BoolField { text: qsTr("保存数据到本地"); value: root.task.save
                onCommitted: function (v) { root.task.save = v } }
    PathField { title: qsTr("选择保存目录")
                value: root.task.saveDir; text: root.task.saveDirText
                onCommitted: function (dir) { root.task.saveDir = dir } }

    Label {
        Layout.fillWidth: true
        text: qsTr("会话目录下还会按设备再分一层（hfnlDAQ / LidarQ450 / LidarQ640…），多台设备同时采集不撞名。")
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1 // 换行文字的 implicitWidth 是「整段不折行」的宽度，会顶爆列宽
        color: palette.placeholderText
    }

    // ── 预上传（SFTP）──
    Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; implicitHeight: 1; color: palette.mid }

    BoolField { text: qsTr("保存数据到预上传"); value: root.task.savePreUpload
                onCommitted: function (v) { root.task.savePreUpload = v } }

    FieldRow {
        label: qsTr("服务器"); labelWidth: root.shortLabel
        IPv4Field { Layout.fillWidth: true; Layout.preferredWidth: 120
                    value: root.task.host
                    onCommitted: function (v) { root.task.host = v } }
    }
    FieldRow {
        label: qsTr("用户名"); labelWidth: root.shortLabel
        // Linux 用户名的规矩（useradd 的缺省）：小写字母或下划线开头，其后只许小写字母、数字、下划线、
        // 连字符，总长不过 32。大写、数字开头、别的符号都敲不成合法值。
        // 正则写成 /…/ 字面量，不拿字符串拼（理由见 IPv4Field.qml）。
        ValueField { Layout.fillWidth: true; Layout.preferredWidth: 120
                     placeholderText: qsTr("小写字母开头")
                     validator: RegularExpressionValidator { regularExpression: /^[a-z_][a-z0-9_-]{0,31}$/ }
                     value: root.task.userName
                     onCommitted: function (v) { root.task.userName = v } }
    }
    FieldRow {
        label: qsTr("私钥"); labelWidth: root.shortLabel
        PathField { folder: false
                    title: qsTr("选择私钥文件")
                    placeholder: qsTr("无口令私钥文件")
                    // 私钥常常没有扩展名（id_ed25519 / id_rsa），故第一项就是"所有文件"
                    nameFilters: [qsTr("所有文件 (*)"), qsTr("PEM / OpenSSH 私钥 (*.pem *.key)")]
                    value: root.task.keyFile; text: root.task.keyFileText
                    onCommitted: function (file) { root.task.keyFile = file } }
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
}
