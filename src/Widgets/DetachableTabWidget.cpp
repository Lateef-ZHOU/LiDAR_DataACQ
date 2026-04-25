// // =============================================================
// // DetachableTabWidget
// // =============================================================
// DetachableTabWidget::DetachableTabWidget(QWidget *parent)
//     : QTabWidget(parent) {
//     setTabsClosable(false);
//     setMovable(false);
//     setUsesScrollButtons(false);
//     setElideMode(Qt::ElideNone);
// }
//
// // ─────────────────────────────────────────────────────────────
// // addDetachedTab — setOwner 驱动注册链：setOwner → insertDetachedItem → addTab
// // ─────────────────────────────────────────────────────────────
// int DetachableTabWidget::addDetachedTab(DetachableTabItem *item, const QString &label) {
//     item->setWindowTitle(label);
//     item->setOwner(this);
//     return indexOf(item);
// }
//
// int DetachableTabWidget::addDetachedTab(DetachableTabItem *item, const QIcon &icon,
//                                         const QString &label) {
//     item->setWindowTitle(label);
//     item->setOwner(this);
//     const int idx = indexOf(item);
//     setTabIcon(idx, icon);
//     return idx;
// }
//
// // ─────────────────────────────────────────────────────────────
// // removeDetachedTab
// // ─────────────────────────────────────────────────────────────
// void DetachableTabWidget::removeDetachedTab(DetachableTabItem *item) {
//     const int idx = indexOf(item);
//     if (idx >= 0) {
//         if (auto *entry = findEntry(item))
//             QObject::disconnect(entry->floatConn); // button 即将随 removeTab 销毁
//         removeTab(idx);
//     } else {
//         item->hide();
//     }
//     item->setOwner(nullptr);
// }
//
// // ─────────────────────────────────────────────────────────────
// // insertDetachedItem — addTab + pop-out button + entries 登记
// // ─────────────────────────────────────────────────────────────
// void DetachableTabWidget::insertDetachedItem(DetachableTabItem *item) {
//     const int idx = addTab(item, item->windowTitle());
//
//     auto *btn = createPopOutButton(item);
//     auto floatConn = connect(btn, &QToolButton::clicked, this,
//                              [this, item] { floatItem(item); });
//     tabBar()->setTabButton(idx, QTabBar::RightSide, btn);
//
//     entries_.push_back({item, floatConn});
// }
//
// // ─────────────────────────────────────────────────────────────
// // removeDetachedItem — 断连 + entries 移除
// // ─────────────────────────────────────────────────────────────
// void DetachableTabWidget::removeDetachedItem(DetachableTabItem *item) {
//     auto *entry = findEntry(item);
//     if (!entry)
//         return;
//
//     QObject::disconnect(entry->floatConn);
//     entries_.erase(entries_.begin() + (entry - entries_.data()));
// }
//
// // ─────────────────────────────────────────────────────────────
// // findEntry
// // ─────────────────────────────────────────────────────────────
// DetachableTabWidget::TabEntry *DetachableTabWidget::findEntry(DetachableTabItem *item) {
//     auto it = std::find_if(entries_.begin(), entries_.end(),
//                            [item](const TabEntry &e) { return e.item == item; });
//     return it != entries_.end() ? &(*it) : nullptr;
// }
//
// // ─────────────────────────────────────────────────────────────
// // createPopOutButton
// // ─────────────────────────────────────────────────────────────
// QWidget *DetachableTabWidget::createPopOutButton(DetachableTabItem *item) {
//     Q_UNUSED(item)
//     auto *btn = new QToolButton(this);
//     btn->setAutoRaise(true);
//     btn->setCursor(Qt::PointingHandCursor);
//     btn->setFocusPolicy(Qt::NoFocus);
//     btn->setToolTip(QStringLiteral("浮出为独立窗口"));
//     btn->setIcon(style()->standardIcon(QStyle::SP_TitleBarNormalButton));
//     btn->setIconSize(QSize(16, 16));
//     btn->setFixedSize(18, 18);
//     return btn;
// }
//
// // ─────────────────────────────────────────────────────────────
// // floatItem：移出 Qt Tab 树，切换为顶层窗口
// // ─────────────────────────────────────────────────────────────
// void DetachableTabWidget::floatItem(DetachableTabItem *item) {
//     if (!item)
//         return;
//     const int index = indexOf(item);
//     if (index < 0)
//         return;
//
//     if (auto *entry = findEntry(item)) {
//         QObject::disconnect(entry->floatConn);
//         entry->floatConn = {};
//     }
//     removeTab(index);
//
//     item->setParent(window(),
//                     Qt::Window
//                     | Qt::CustomizeWindowHint
//                     | Qt::WindowTitleHint
//                     | Qt::WindowSystemMenuHint
//                     | Qt::WindowMaximizeButtonHint
//                     | Qt::WindowCloseButtonHint);
//
//     const QSize hint = item->sizeHint();
//     item->resize(hint.isValid() && !hint.isEmpty()
//                      ? hint.expandedTo(QSize(640, 480))
//                      : QSize(800, 600));
//     item->move(mapToGlobal(rect().center()) - QPoint(item->width() / 2, item->height() / 2));
//     item->show();
//     item->raise();
//     item->activateWindow();
// }
//
// // ─────────────────────────────────────────────────────────────
// // dockItem：撤销顶层窗口，归位 Tab，重建 floatConn
// // ─────────────────────────────────────────────────────────────
// void DetachableTabWidget::dockItem(DetachableTabItem *item) {
//     if (!item)
//         return;
//     auto *entry = findEntry(item);
//     if (!entry)
//         return;
//
//     item->hide();
//     item->setParent(this); // 清除 Qt::Window flag；owner_ 不变，不经 setOwner
//
//     int target = 0;
//     for (const auto &e: entries_) {
//         if (e.item == item) break;
//         if (indexOf(e.item) >= 0)
//             ++target;
//     }
//     insertTab(target, item, item->windowTitle());
//
//     auto *btn = createPopOutButton(item);
//     auto floatConn = connect(btn, &QToolButton::clicked, this,
//                              [this, item] { floatItem(item); });
//     tabBar()->setTabButton(target, QTabBar::RightSide, btn);
//     entry->floatConn = floatConn;
//
//     setCurrentIndex(target);
// }
