// 业务模板的参数只留在创建闭包里，模块公共页取得地址、创建动作及既有计划角色。
// createObject 的父对象就是页面容器；业务对象由定义此闭包的 QML 官邸持有。
function bind(template) {
    const component = Qt.createComponent(template.source)
    if (component.status !== Component.Ready)
        throw new Error(component.errorString())
    return {
        source: template.source,
        planRole: template.planRole || "",
        create: function(parent, extra) {
            const item = component.createObject(parent, Object.assign({}, template.properties, extra || {}))
            if (!item) throw new Error(component.errorString())
            return item
        }
    }
}
