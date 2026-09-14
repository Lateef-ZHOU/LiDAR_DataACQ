#pragma once
#include <functional>
#include <utility>
#include <QFormLayout>
#include <QPushButton>
#include <QString>
#include <QWidget>
#include "AppConfig.h"          // 站点标定默认值与范围
#include "Algorithm/SO3.h"      // WorldModel（安装标定 = 基座零位在世界系中的朝向）
#include "Device/GMBDevice.h"   // GMBDeviceBase::setMounting
#include "Params/ParamForLineEdit.h"

// ============================================================
// MountingCard — 设定安装标定（设备控制分区里的一块）
//
// 两台云台共用（视强、铭辰）：三个输入框（零位方位角 / 高度角 / 横滚角）构造 WorldModel，交族口
// setMounting。setMounting 验锁——设备正被别人锁着（任务在跑）就不写，返回 false 记一条日志。
// 这里传空令牌：空闲时任何来者都过，被占用时一律拒绝。
// 单独的标定页（计算标定、导入等）以后另做，放在设备标签页右边（用户 2026-09-14：需要一些设计，不急）。
// ============================================================
class MountingCard final : public QWidget
{
    Q_OBJECT
public:
    MountingCard(GMBDeviceBase &gmb, std::function<void(const QString &)> showMsg, QWidget *parent = nullptr)
        : QWidget(parent), gmb_(gmb), showMsg_(std::move(showMsg)),
          azimuth_("零位方位角（°）", AppConfig::SiteCalib::zeroAzimuth, AppConfig::SiteCalib::azimuthMin,
                   AppConfig::SiteCalib::azimuthMax, showMsg_),
          elevation_("零位高度角（°）", AppConfig::SiteCalib::zeroElevation, AppConfig::SiteCalib::elevationMin,
                     AppConfig::SiteCalib::elevationMax, showMsg_),
          roll_("零位横滚角（°）", AppConfig::SiteCalib::zeroRoll, AppConfig::SiteCalib::rollMin,
                AppConfig::SiteCalib::rollMax, showMsg_)
    {
        auto *form = new QFormLayout(this);
        form->setContentsMargins(0, 0, 0, 0);
        form->addRow(azimuth_.label(), azimuth_.edit());
        form->addRow(elevation_.label(), elevation_.edit());
        form->addRow(roll_.label(), roll_.edit());
        auto *apply = new QPushButton(QStringLiteral("设定标定"));
        form->addRow(apply);
        connect(apply, &QPushButton::clicked, this, &MountingCard::apply);
    }

private slots:
    void apply()
    {
        const auto pose = WorldModel::at(azimuth_.value(), elevation_.value(), roll_.value());
        if (!pose)
        {
            showMsg_("标定角不在世界系定义域内，未写入");
            return;
        }
        if (!gmb_.setMounting(*pose, {}))
        {
            showMsg_("设备正被占用，安装标定未写入");
            return;
        }
        showMsg_(QString("安装标定已设定：方位 %1°，高度 %2°，横滚 %3°")
                     .arg(azimuth_.value(), 0, 'f', 2)
                     .arg(elevation_.value(), 0, 'f', 2)
                     .arg(roll_.value(), 0, 'f', 2));
    }

private:
    // gmb_ / showMsg_ 须声明在输入框之前（成员初始化按声明序）。
    GMBDeviceBase &gmb_;
    const std::function<void(const QString &)> showMsg_;
    DoubleParamForLineEdit azimuth_;
    DoubleParamForLineEdit elevation_;
    DoubleParamForLineEdit roll_;
};
