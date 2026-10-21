// 任务族业务分区：设备选取与提交，值由 TaskBase 持有。
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var task
    title: qsTr("任务设置")

    // 云台是一列单选（用户定）：与下面的采集卡同一种行形，两列并读时不必在"拉开才
    // 看得见"和"摊开就看得见"之间来回切。
    // **RadioButton 就是互斥版的勾选框**：同一个父项下 autoExclusive 默认为真，
    // 选中一台自动放掉上一台，不必自己记上次是谁。
    //
    // **checked 是 Qt 自己会写的量**（点一下就翻），照规矩不该绑（见 ValueField.qml 头注）。
    // 这里之所以能绑：`gimbals` 每次 devicesChanged 都是一张**新表**，Repeater 据此整列
    // 重建委托——点击之后的收口由重建代劳，用不着命令式回写，绑定也就没有被写断的机会。
    // 采集卡那一列同法。
    Label { text: qsTr("云台（单选）"); font.bold: true; Layout.topMargin: 4 }

    Repeater {
        model: root.task.gimbals
        delegate: RadioButton {
            required property int index
            required property var modelData
            Layout.fillWidth: true
            text: modelData.name + " · " + modelData.subtitle
            checked: modelData.picked
            onToggled: if (checked) root.task.pickGimbal(index)
        }
    }

    Label { text: qsTr("采集卡（可多选）"); font.bold: true; Layout.topMargin: 4 }

    Repeater {
        model: root.task.cards
        delegate: CheckBox {
            required property int index
            required property var modelData
            Layout.fillWidth: true
            text: modelData.name + " · " + modelData.subtitle
            checked: modelData.picked
            onToggled: root.task.setCardPicked(index, checked)
        }
    }
}
