pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    width: 1120
    height: 760
    minimumWidth: 820
    minimumHeight: 560
    visible: true
    title: "3D 功率谱 · QRhi 独立原型"
    color: "#121a27"
    palette.window: "#121a27"
    palette.base: "#24334a"
    palette.button: "#24334a"
    palette.text: "#e7eef9"
    palette.buttonText: "#e7eef9"
    palette.highlight: "#3d9eaa"
    property bool streaming: false
    required property SurfaceController control

    Binding {
        target: root.control
        property: "active"
        value: surface.visible && root.visible && root.visibility !== Window.Minimized
    }
    Timer {
        interval: 100
        running: root.streaming
        repeat: true
        onTriggered: root.control.generateFrame()
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 14
        Label { text: "3D 功率谱 / 交互原型"; font.pixelSize: 23; font.bold: true; color: "#e7eef9" }
        Label { text: "频点 0–" + (root.control.columns - 1) + " · 距离门 0–" + (root.control.rows - 1) + " · 功率谱值 " + root.control.zMin + "–" + root.control.zMax + " · Direct3D"; color: "#99b0c9" }
        RowLayout {
            spacing: 12
            Label { text: "Z 下限"; color: "#e7eef9" }
            SpinBox {
                id: lower
                stepSize: 5
                from: 0; to: root.control.zMax - 1; value: root.control.zMin
                editable: true
                onValueModified: { root.control.setRange(value, root.control.zMax); value = root.control.zMin }
            }
            Label { text: "Z 上限"; color: "#e7eef9" }
            SpinBox {
                id: upper
                stepSize: 5
                from: root.control.zMin + 1; to: 500; value: root.control.zMax
                editable: true
                onValueModified: { root.control.setRange(root.control.zMin, value); value = root.control.zMax }
            }
            Button { text: "平顶示例"; onClicked: root.control.setRange(30, 100) }
            Button { text: "完整高度"; onClicked: root.control.setRange(0, 220) }
            Item { Layout.fillWidth: true }
        }
        Connections {
            target: root.control
            function onStateChanged(): void { lower.value = root.control.zMin; upper.value = root.control.zMax }
        }
        StackLayout {
            id: pages
            objectName: "pages"
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: 0
            RhiSurfaceItem { id: surface; objectName: "surface"; controller: root.control }
            Rectangle {
                color: "#1c293b"
                Label { anchors.centerIn: parent; text: "谱图已隐藏\n数据仍可接收，返回时只画最新一帧"; horizontalAlignment: Text.AlignHCenter; color: "#b7c8dc"; font.pixelSize: 20 }
            }
        }
        RowLayout {
            Button { text: root.streaming ? "暂停数据" : "连续数据（10 Hz）"; onClicked: root.streaming = !root.streaming }
            Button { text: "下一帧"; enabled: !root.streaming; onClicked: root.control.generateFrame() }
            Button { text: pages.currentIndex === 0 ? "隐藏谱图" : "恢复谱图"; onClicked: pages.currentIndex = 1 - pages.currentIndex }
            Button { text: "复位视角"; onClicked: surface.resetCamera() }
            Item { Layout.fillWidth: true }
            Label { text: "已接收 " + root.control.receivedCount + " 帧 / 已准备 " + root.control.preparedCount + " 次"; color: "#99b0c9" }
        }
        Label { text: "左键拖动旋转 · 滚轮缩放 · Z 超出量程时钳成平面 · 原始谱不变"; color: "#99b0c9" }
    }
}
