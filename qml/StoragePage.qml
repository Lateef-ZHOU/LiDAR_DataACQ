// StoragePage —— 「落盘与上传」那一页。Workbench/StoragePage.h 那一半的皮（2026-09-22 新立）。
//
// **这是一页设置，不是一页仪表**，所以不用「左绘图区 | 右分区栏」那套骨架：
// 居中一栏、限一个最大宽度，分区自上而下。宽屏上左右留白是刻意的——设置项拉到 1400 宽
// 反而找不着边。
//
// ============================================================
// 本页的 QML 契约（C++ 侧见 include/Workbench/StoragePage.h，**这里是唯一事实源**）
//
//   本地落盘      saveLocal(读写) / localPath(读写)
//   预上传 SFTP   savePreUpload(读写) / host / userName / keyPath（都读写）
//                 periodic(只读：定期同步在不在跑)
//   动作          testConnection() / syncNow() / startPeriodic() / stopPeriodic()
//   log           DeviceLog*
// ============================================================
//
// **本期只有界面**：四个按钮现在各往日志里写一行实话，业务层下一轮接（见 C++ 那头的头注）。
// **不做交互门控**（见记忆 feedback_no_ui_gating）：凭据没填全时按钮照样能按，
// 拒绝发生在业务那头并记一条日志。
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Lidar

Item {
    id: page

    // 宿主创建时注入
    required property var storage

    // 一行「标签 + 输入框」，右边可挂一个浏览按钮。本页就这一种形制，故就地写，不另起一件。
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

        Label { id: name; Layout.preferredWidth: 150 }
        TextField {
            id: input
            Layout.fillWidth: true
            onEditingFinished: field.edited(text)
        }
        Button {
            visible: field.browsable
            text: qsTr("浏览…")
            onClicked: field.browse()
        }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        // 居中一栏：宽屏上不把设置项拉满整扇窗
        Item {
            width: parent.width
            implicitHeight: column.implicitHeight

            ColumnLayout {
                id: column
                width: Math.min(680, parent.width - 24)
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 8

                // ══ 本地落盘 ══════════════════════════════════════════════
                Section {
                    title: qsTr("本地落盘")

                    CheckBox {
                        text: qsTr("保存数据到本地")
                        checked: page.storage.saveLocal
                        onToggled: page.storage.saveLocal = checked
                    }

                    Field {
                        label: qsTr("目录")
                        placeholder: qsTr("本地保存目录")
                        text: page.storage.localPath
                        browsable: true
                        onEdited: (value) => page.storage.localPath = value
                        onBrowse: localDialog.open()
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("会话目录下还会按设备再分一层（hfnlDAQ / LidarQ450 / LidarQ640…），多台设备同时采集不撞名。")
                        wrapMode: Text.Wrap
                        color: palette.placeholderText
                    }
                }

                // ══ 预上传（SFTP）══════════════════════════════════════════
                Section {
                    title: qsTr("预上传（SFTP）")

                    CheckBox {
                        text: qsTr("保存数据到预上传")
                        checked: page.storage.savePreUpload
                        onToggled: page.storage.savePreUpload = checked
                    }

                    Field {
                        label: qsTr("远程地址 / 域名")
                        placeholder: qsTr("例如 192.168.1.20 或 data.example.com")
                        text: page.storage.host
                        onEdited: (value) => page.storage.host = value
                    }
                    Field {
                        label: qsTr("用户名（区分大小写）")
                        text: page.storage.userName
                        onEdited: (value) => page.storage.userName = value
                    }
                    Field {
                        label: qsTr("私钥")
                        placeholder: qsTr("私钥文件路径（须为无口令私钥）")
                        text: page.storage.keyPath
                        browsable: true
                        onEdited: (value) => page.storage.keyPath = value
                        onBrowse: keyDialog.open()
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        spacing: 8
                        Button { Layout.fillWidth: true; text: qsTr("测试连接"); onClicked: page.storage.testConnection() }
                        Button { Layout.fillWidth: true; text: qsTr("立即同步"); onClicked: page.storage.syncNow() }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Button { Layout.fillWidth: true; text: qsTr("启动定期同步"); onClicked: page.storage.startPeriodic() }
                        Button { Layout.fillWidth: true; text: qsTr("关闭定期同步"); onClicked: page.storage.stopPeriodic() }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: page.storage.periodic ? qsTr("定期同步：运行中") : qsTr("定期同步：未启动")
                        color: palette.placeholderText
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("只认无口令私钥；认证用用户名 + 私钥，不要密码。业务层尚未接入，本页目前只保存设置。")
                        wrapMode: Text.Wrap
                        color: palette.placeholderText
                    }
                }

                LogSection { Layout.fillWidth: true; log: page.storage.log }

                Item { Layout.fillHeight: true } // 垫底，把分区顶到上方
            }
        }
    }

    FolderDialog {
        id: localDialog
        title: qsTr("选择本地保存目录")
        currentFolder: "file:///" + page.storage.localPath
        onAccepted: page.storage.localPath = selectedFolder.toString().replace(/^file:\/{3}/, "")
    }

    FileDialog {
        id: keyDialog
        title: qsTr("选择私钥文件")
        // 私钥常常没有扩展名（id_ed25519 / id_rsa），故第一项就是"所有文件"
        nameFilters: [qsTr("所有文件 (*)"), qsTr("PEM / OpenSSH 私钥 (*.pem *.key)")]
        onAccepted: page.storage.keyPath = selectedFile.toString().replace(/^file:\/{3}/, "")
    }
}
