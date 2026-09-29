// ChoiceField —— 下拉框。ListForComboBox 的对应物。
//
// 形制与 ValueField / BoolField 同构：
//   · `currentIndex` = 控件此刻的样子（**Qt 自己会写它**——选一项就变）；
//   · `value`        = 已认可的「第几项」，持值方说了算；
//   · `committed`    = "用户想选第 i 项"这条通知，**不替人改 value**。
//
// **currentIndex 绝不能绑定**（第四次判例：凡是 Qt 自己也会写的量都不能用声明式绑定）。
// 提交后立刻 `currentIndex = value` 收口：持值方没认就自己弹回去。
//
// **只传下标，不传枚举**：波特率 / 校验位 / 颜色图那些强类型从不跨到 QML 这边来，
// 界面拿到的是 C++ 交下来的一张字符串表（model），选中的是它的下标——一份账。
// `tips` 是可选的逐项说明（串口的设备描述、网卡的适配器描述），空表即无 tooltip。
import QtQuick
import QtQuick.Controls

ComboBox {
    id: root
    property int value: 0
    property var tips: []
    signal committed(int newIndex)

    // onActivated 只在**用户**选时发（程序改 currentIndex 不发），正是我们要的那一口。
    onActivated: function (i) {
        root.committed(i)
        root.currentIndex = root.value
    }
    onValueChanged: root.currentIndex = root.value
    Component.onCompleted: root.currentIndex = root.value

    // 气泡：**各自一个实例，不走 `ToolTip.xxx` 那套附加属性**——附加属性背后是一个**全局共享**的
    // ToolTip，别处一显示就往这边的 visible 上写一笔，声明式绑定当场断掉，气泡从此赖着不走。
    // `timeout: -1` 同理（定时关那一下也是往 visible 上写）。同源的坑见 CollectionTab.qml 那段。
    ToolTip {
        delay: 400
        timeout: -1
        visible: root.hovered && text !== ""
        text: (root.currentIndex >= 0 && root.currentIndex < root.tips.length)
              ? root.tips[root.currentIndex] : ""
    }
}
