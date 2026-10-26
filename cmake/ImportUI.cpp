#include <QtQml/QQmlExtensionPlugin>
Q_IMPORT_QML_PLUGIN(LidarUIPlugin)
Q_IMPORT_QML_PLUGIN(LidarChartsPlugin)

#ifdef LIDAR_WITH_TASK_UI
Q_IMPORT_QML_PLUGIN(LidarTaskUIPlugin)
#endif
