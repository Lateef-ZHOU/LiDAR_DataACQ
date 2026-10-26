// 任务族页面：公共草稿与业务分区。官邸提供唯一计划、预览及具体后端的末端接线。
pragma ComponentBehavior: Bound
import QtQuick
import Lidar.UI

ModulePage {
    id: root
    readonly property string kind: "task"
    required property var deviceHub
    required property var settingsParameters
    required property Section planPage
    mainMinWidth: 560
    mainMargin: 12

    property list<GMBModule> gimbals: []
    property list<DAQModule> cards: []
    property GMBModule gimbal: null
    property list<DAQModule> pickedCards: []
    property int accum: settingsParameters.accumDefault
    property int settle: settingsParameters.settleDefault
    property bool save: false
    property url saveDir: settingsParameters.saveDirDefault
    readonly property int accumMin: Math.max(1, ...cards.filter(card => card !== null).map(card => card.acquisitionParameters.accumMin))
    readonly property int accumMax: Math.min(2147483647, ...cards.filter(card => card !== null).map(card => card.acquisitionParameters.accumMax))

    sections: [selection, planPage, saving, run]
    TaskSelectionSection { id: selection; settings: root }
    TaskSaveSection { id: saving; settings: root }
    TaskRunSection { id: run; settings: root; plan: root.planPage }

    // 末端把自己的业务对象交入登记操作；族层不保存或公开该对象。
    function registerDevices(task): void {
        const mounts = [], receivers = []
        for (const device of root.deviceHub.devices) {
            if (!device.enlist(task)) continue
            if (device as GMBModule) mounts.push(device)
            else if (device as DAQModule) receivers.push(device)
        }
        gimbals = mounts
        cards = receivers
        gimbal = mounts.length ? mounts[0] : null
    }
    function forgetDevice(device): void {
        gimbals = gimbals.filter(item => item !== null && item !== device)
        cards = cards.filter(item => item !== null && item !== device)
        pickedCards = pickedCards.filter(item => item !== null && item !== device)
        if (!gimbal || gimbal === device) gimbal = gimbals.length ? gimbals[0] : null
    }
}
