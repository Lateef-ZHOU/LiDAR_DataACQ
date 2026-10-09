// SimCardControl —— 虚拟采集卡的「设备控制」分区：探测器 / 环境 / 测试指向 / 种子，再加族级的累积、落盘与起停。
//
// 场景那几组（探测器、环境、指向、种子）改了即生效、不验锁（见 SimCardDevice 类注）；累积时间、落盘与
// 起停与真卡相同。上下限是界面的校验器，C++ 写口不再判。
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Section {
    id: root
    required property var device // 宿主（DevicePage 的分区 Loader）创建时注入本台设备
    title: qsTr("设备控制")

    Label { text: qsTr("探测器（%1 门 × %2 频点，门距 %3 m）").arg(root.device.rows).arg(root.device.cols).arg(root.device.gateSpacing)
            font.bold: true }
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("1 km 处 CNR（dB）")
            RealField { Layout.fillWidth: true; decimals: 1; minimum: -30; maximum: 60
                        value: root.device.cnrAt1km
                        onCommitted: function (v) { root.device.cnrAt1km = v } }
        }
        FieldStrip.Col {
            label: qsTr("消光（dB/km）")
            RealField { Layout.fillWidth: true; decimals: 1; minimum: 0; maximum: 50
                        value: root.device.extinction
                        onCommitted: function (v) { root.device.extinction = v } }
        }
        FieldStrip.Col {
            label: qsTr("重叠距离（m）")
            RealField { Layout.fillWidth: true; decimals: 0; minimum: 1; maximum: 5000
                        value: root.device.overlapRange
                        onCommitted: function (v) { root.device.overlapRange = v } }
        }
    }
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("噪声底（计数）")
            RealField { Layout.fillWidth: true; decimals: 0; minimum: 1; maximum: 65535
                        value: root.device.floorCounts
                        onCommitted: function (v) { root.device.floorCounts = v } }
        }
        FieldStrip.Col {
            label: qsTr("谱峰宽（频点）")
            RealField { Layout.fillWidth: true; decimals: 1; minimum: 0.5; maximum: 50
                        value: root.device.peakWidth
                        onCommitted: function (v) { root.device.peakWidth = v } }
        }
    }

    Label { text: qsTr("环境"); font.bold: true; Layout.topMargin: 6 }
    // 舒适区两端互相咬住对方的当前值（下限不得高于上限），与铭辰俯仰扇扫的两个框同一手法。
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("温度（℃）")
            RealField { Layout.fillWidth: true; decimals: 1; minimum: -60; maximum: 80
                        value: root.device.temperature
                        onCommitted: function (v) { root.device.temperature = v } }
        }
        FieldStrip.Col {
            label: qsTr("舒适区（℃，下限 ~ 上限）")
            Layout.preferredWidth: 160
            RealField { Layout.fillWidth: true; decimals: 0; minimum: -80; maximum: root.device.highC
                        value: root.device.lowC
                        onCommitted: function (v) { root.device.lowC = v } }
            RealField { Layout.fillWidth: true; decimals: 0; minimum: root.device.lowC; maximum: 100
                        value: root.device.highC
                        onCommitted: function (v) { root.device.highC = v } }
        }
    }
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("低温折减（dB/℃）")
            RealField { Layout.fillWidth: true; decimals: 2; minimum: 0; maximum: 10
                        value: root.device.dbPerDegBelow
                        onCommitted: function (v) { root.device.dbPerDegBelow = v } }
        }
        FieldStrip.Col {
            label: qsTr("高温折减（dB/℃）")
            RealField { Layout.fillWidth: true; decimals: 2; minimum: 0; maximum: 10
                        value: root.device.dbPerDegAbove
                        onCommitted: function (v) { root.device.dbPerDegAbove = v } }
        }
        FieldStrip.Col {
            label: qsTr("当前折减")
            Label { text: root.device.penaltyDb.toFixed(1) + " dB"; Layout.fillWidth: true }
        }
    }

    Label { text: qsTr("单卡测试的指向"); font.bold: true; Layout.topMargin: 6 }
    FieldStrip {
        FieldStrip.Col {
            label: qsTr("方位（°）")
            RealField { Layout.fillWidth: true; decimals: 1; minimum: 0; maximum: 360
                        value: root.device.testAzimuth
                        onCommitted: function (v) { root.device.testAzimuth = v } }
        }
        FieldStrip.Col {
            label: qsTr("高度角（°）")
            RealField { Layout.fillWidth: true; decimals: 1; minimum: -90; maximum: 90
                        value: root.device.testElevation
                        onCommitted: function (v) { root.device.testElevation = v } }
        }
        FieldStrip.Col {
            label: qsTr("随机种子")
            IntField { Layout.fillWidth: true; minimum: 0; maximum: 2147483647
                       value: root.device.seed
                       onCommitted: function (v) { root.device.seed = v } }
        }
    }
    Label {
        text: qsTr("没有云台的测试采集按这个方向合成；任务里的指向来自云台，这里不用。同一种子同一场景，结果可复现。")
        color: palette.placeholderText
        font.pointSize: 9
        wrapMode: Text.Wrap
        Layout.preferredWidth: 1
        Layout.fillWidth: true
    }

    Label { text: qsTr("采集"); font.bold: true; Layout.topMargin: 6 }
    FieldRow {
        label: qsTr("累积时间（s）")
        IntField { Layout.fillWidth: true; Layout.preferredWidth: 80
                   minimum: root.device.accumMin; maximum: root.device.accumMax
                   value: root.device.accum
                   onCommitted: function (v) { root.device.accum = v } }
    }
    BoolField { text: qsTr("保存数据"); value: root.device.save
                onCommitted: function (v) { root.device.save = v } }
    PathField { title: qsTr("选择保存目录")
                value: root.device.saveDir; text: root.device.saveDirText
                onCommitted: function (dir) { root.device.saveDir = dir } }
    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 8
        Button { Layout.fillWidth: true; text: qsTr("开始采集"); onClicked: root.device.onTestStart() }
        Button { Layout.fillWidth: true; text: qsTr("停止采集"); onClicked: root.device.onTestStop() }
    }
}
