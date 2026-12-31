#include <QApplication>
#include <QDir>
#include <QFontDatabase>
#include <QPixmap>
#include <QStringList>
#include <QTimer>

#include "core/UiTypes.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

namespace {

bool dumpPreviews(MainWindow& window, const QString& outDirPath) {
    QDir dir;
    if (!dir.mkpath(outDirPath)) {
        return false;
    }

    auto save = [&](const QString& name, vd::ViewState view, vd::PrivilegeLevel priv,
                    bool calibCanvas = false) {
        window.setPrivilegeLevel(priv);
        window.setViewState(view);
        window.setCalibrationCanvasVisible(calibCanvas);
        window.repaint();
        QApplication::processEvents();
        const QPixmap pix = window.grab();
        return pix.save(QDir(outDirPath).filePath(name + QStringLiteral(".png")));
    };

    bool ok = true;
    ok &= save(QStringLiteral("01_disconnected"), vd::ViewState::Disconnected,
               vd::PrivilegeLevel::Normal);
    ok &= save(QStringLiteral("02_connected"), vd::ViewState::Connected,
               vd::PrivilegeLevel::Normal);
    ok &= save(QStringLiteral("03_dataview"), vd::ViewState::DataView,
               vd::PrivilegeLevel::Factory);
    ok &= save(QStringLiteral("04_calibration"), vd::ViewState::Calibration,
               vd::PrivilegeLevel::Factory);
    ok &= save(QStringLiteral("05_calibration_axes2"), vd::ViewState::Calibration,
               vd::PrivilegeLevel::Factory, true);
    ok &= save(QStringLiteral("06_abnormal"), vd::ViewState::AbnormalDetect,
               vd::PrivilegeLevel::Factory);
    return ok;
}

}  // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
#ifdef Q_OS_WIN
    if (app.platformName()=="offscreen") {
        const int id=QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/msyh.ttc");
        if(id>=0)app.setFont(QFont(QFontDatabase::applicationFontFamilies(id).value(0),9));
    }
#endif
    vd::ui::applyLightTheme(app);
    app.setApplicationName(QStringLiteral("VDCalibrationQt"));
    app.setOrganizationName(QStringLiteral("VirDyn"));

    MainWindow window;
    QStringList args = app.arguments();
    if (args.removeAll(QStringLiteral("--require-offline"))) {
#ifndef VD_OFFLINE_ONLY
        return 3;
#else
        const auto* ports = window.findChild<QWidget*>(QStringLiteral("serialConnectBox"));
        if (!ports || ports->isEnabled())
            return 3;
#endif
    }

    if (args.value(1) == "--replay-test") {
        if (args.size() != 4)
            return 2;
        window.resize(1440, 850);
        window.show();
        return window.replayTest(args[2], args[3]) ? 0 : 2;
    }
    const int previewIdx = args.indexOf(QStringLiteral("--dump-previews"));
    if (previewIdx >= 0 && previewIdx + 1 < args.size()) {
        window.resize(1440, 820);
        window.show();
        QApplication::processEvents();
        const bool ok = dumpPreviews(window, args.at(previewIdx + 1));
        return ok ? 0 : 1;
    }

    if (args.contains(QStringLiteral("--smoke-test"))) {
        window.show();
        QTimer::singleShot(0, &app, &QApplication::quit);
        return app.exec();
    }

    window.show();
    return app.exec();
}
