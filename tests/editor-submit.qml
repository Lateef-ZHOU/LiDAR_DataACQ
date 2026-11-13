import QtQuick
import Lidar.UI
import Lidar.TaskUI

Item {
    QtObject {
        id: backend
        property int sends: 0
        property var last: []
        property var device: ({ logMessage: function(message) {} })
        property var mounting: ({ azimuth: 0, elevation: 0, roll: 0,
            gimbalAngles: function(az, el) { return {pan: az + 5, tilt: el + 2} } })
        signal anglesReady(var at, real p, real ti, real az, real el)
        function issueGoTo(p, t, panSpeed, tiltSpeed) { ++sends; last = [p, t, panSpeed]; return false }
        function sendParams(v) { ++sends; last = [v]; return false }
    }
    QtObject {
        id: draft
        property int accum: 10
        property bool save: false
        property url saveDir: "file:///C:/data"
        property var acquisitionParameters: ({accumMin: 1, accumMax: 3600})
        signal logMessage(string message)
        property real panSpeed: 12
        property real tiltSpeed: 12
    }
    GimbalSection {
        id: position
        width: 400
        device: backend
        settings: draft
        panMin: 0; panMax: 360; tiltMin: -2; tiltMax: 90
    }
    DAQControl {
        id: acquisition
        width: 400
        device: backend
        acquisition: draft
        sendParameters: true
    }
    function fields(item) {
        let result = []
        if (item instanceof RealField || item instanceof IntField) result.push(item)
        for (const child of item.children) result = result.concat(fields(child))
        return result
    }
    function verifyBehavior() {
        if (backend.sends !== 0) return false
        const angle = fields(position)
        if (angle.length !== 7) return false
        backend.anglesReady(null, 10, 20, 30, 40)
        if (backend.sends !== 0 || angle[0].value !== 0) return false
        const edits = [15, 25, 35, 45]
        const expected = [[15, -2, 12], [15, 25, 12], [40, 2, 12], [40, 47, 12]]
        for (let i = 0; i < 4; ++i) {
            angle[i].text = String(edits[i])
            angle[i].editingFinished()
            if (backend.sends !== i + 1 || JSON.stringify(backend.last) !== JSON.stringify(expected[i])) return false
        }
        const accum = fields(acquisition)[0]
        accum.text = "20"
        accum.editingFinished()
        if (draft.accum !== 20 || backend.sends !== 5 || backend.last[0] !== 20) return false
        accum.editingFinished() // unchanged draft still explicitly submits
        if (backend.sends !== 6) return false
        acquisition.sendParameters = false
        accum.text = "30"
        accum.editingFinished()
        return draft.accum === 30 && backend.sends === 6
    }
}
