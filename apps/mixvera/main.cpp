#include "mixvera/core/application.hpp"
#include "mixvera/engine/media_engine.hpp"
#include "mixvera/ui/add_input_dialog.hpp"
#include "mixvera/ui/app_settings.hpp"
#include "mixvera/ui/main_window.hpp"
#include "mixvera/ui/media/recorder.hpp"
#include "mixvera/ui/settings_dialog.hpp"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLibraryInfo>
#include <QListWidget>
#include <QLocale>
#include <QPluginLoader>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSize>
#include <QSlider>
#include <QStringList>
#include <QSurfaceFormat>
#include <QTabWidget>
#include <QTextStream>
#include <QTimer>
#include <QTranslator>

#include <iostream>

#include <cstring>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

QString widgetText(QWidget* widget)
{
    if (auto* label = qobject_cast<QLabel*>(widget)) {
        return label->text();
    }
    if (auto* button = qobject_cast<QPushButton*>(widget)) {
        return button->text();
    }
    if (auto* list = qobject_cast<QListWidget*>(widget)) {
        return QString("items=%1").arg(list->count());
    }
    if (auto* slider = qobject_cast<QSlider*>(widget)) {
        return QString("value=%1").arg(slider->value());
    }
    return QString();
}

QString dumpWidget(QWidget* widget, int depth)
{
    const QString pad(depth * 2, QLatin1Char(' '));
    const QRect geometry = widget->geometry();
    const QString text = widgetText(widget);
    QString line = QString("%1%2#%3 visible=%4 geom=(%5,%6 %7x%8)")
                       .arg(pad, QString::fromLatin1(widget->metaObject()->className()),
                           widget->objectName())
                       .arg(widget->isVisible() ? 1 : 0)
                       .arg(geometry.x())
                       .arg(geometry.y())
                       .arg(geometry.width())
                       .arg(geometry.height());
    if (!text.isEmpty()) {
        line += QString(" text=\"%1\"").arg(QString(text).replace('\n', ' '));
    }
    line += '\n';

    const auto children = widget->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
    for (auto* child : children) {
        line += dumpWidget(child, depth + 1);
    }
    return line;
}

/// Directory holding the executable, resolved without a QApplication.
///
/// Both checks below have to run before QApplication is constructed, because
/// that is when Qt loads the platform plugin. QCoreApplication::applicationDirPath()
/// returns an empty string at that point, so the path comes from the module
/// itself on Windows and from argv[0] everywhere else.
QString executableDir(int argc, char** argv)
{
#ifdef Q_OS_WIN
    wchar_t buffer[4096];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, DWORD(std::size(buffer)));
    if (length > 0 && length < DWORD(std::size(buffer))) {
        return QFileInfo(QString::fromWCharArray(buffer, int(length))).absolutePath();
    }
#endif
    if (argc > 0 && argv[0] != nullptr) {
        return QFileInfo(QString::fromLocal8Bit(argv[0])).absolutePath();
    }
    return QDir::currentPath();
}

/// Points Qt at the plugins shipped beside the executable.
///
/// A machine that already runs another Qt application may export
/// QT_PLUGIN_PATH, and then our process loads that application's qwindows.dll
/// instead of ours. The version mismatch aborts with "could not load the Qt
/// platform plugin windows". The packaged build always ships platforms\ and
/// friends next to Mixvera.exe, so its own directory wins.
void preferLocalQtPlugins(const QString& appDir)
{
    if (!QFileInfo::exists(appDir + "/platforms/qwindows.dll")) {
        return; // development build: Qt finds its own prefix
    }
    qputenv("QT_PLUGIN_PATH", appDir.toUtf8());
}

/// Reports a missing platform plugin in a way a user can act on, instead of
/// letting Qt abort with a message they will never see from Explorer.
///
/// The dialog is skipped for the command-line automation modes, where nobody is
/// watching and a modal box would simply hang the packaging smoke test.
bool checkQtPlatformPlugin(const QString& appDir, bool interactive)
{
    if (QFileInfo::exists(appDir + "/platforms/qwindows.dll")) {
        return true;
    }
    if (QFileInfo::exists(
            QLibraryInfo::path(QLibraryInfo::PluginsPath) + "/platforms/qwindows.dll")) {
        return true;
    }
    // Bilingual on purpose: this runs before QApplication exists, so no
    // translator has been installed yet and tr() could never resolve.
    const QString text = QStringLiteral(
        "The Qt platform plugin (platforms\\qwindows.dll) is missing.\n"
        "缺少 Qt 平台插件 platforms\\qwindows.dll。\n\n"
        "Extract the whole Mixvera folder, not just Mixvera.exe, and run it "
        "from there.\n"
        "请解压整个 Mixvera 文件夹后再运行，不能只复制 Mixvera.exe。\n\n"
        "Looked in / 查找路径:\n%1\\platforms")
                             .arg(QDir::toNativeSeparators(appDir));
#ifdef Q_OS_WIN
    if (interactive) {
        MessageBoxW(nullptr, reinterpret_cast<const wchar_t*>(text.utf16()),
            L"Mixvera", MB_ICONERROR | MB_OK);
    } else {
        std::cerr << text.toLocal8Bit().constData() << std::endl;
    }
#else
    Q_UNUSED(interactive);
    std::cerr << text.toLocal8Bit().constData() << std::endl;
#endif
    return false;
}

/// True when the process was started to capture something and exit, rather than
/// to be driven by a person. Those runs must never open a modal dialog.
bool isAutomationRun(int argc, char** argv)
{
    static const char* const flags[] = {
        "--screenshot",
        "--settings-screenshot",
        "--add-input-screenshot",
        "--dump-ui",
    };
    for (int index = 1; index < argc; ++index) {
        if (argv[index] == nullptr) {
            continue;
        }
        for (const char* flag : flags) {
            if (std::strcmp(argv[index], flag) == 0) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

int main(int argc, char** argv)
{
    const QString appDir = executableDir(argc, argv);
    preferLocalQtPlugins(appDir);
    if (!checkQtPlatformPlugin(appDir, !isAutomationRun(argc, argv))) {
        return 1;
    }
    QApplication qt(argc, argv);
    QCoreApplication::setApplicationName("Mixvera");
    QCoreApplication::setApplicationVersion(QStringLiteral(MIXVERA_VERSION));
    QCoreApplication::setOrganizationName("Mixvera");

    QString screenshotPath;
    QString settingsScreenshotPath;
    QString addInputScreenshotPath;
    int settingsPage = -1;
    int addInputCategory = 0;
    int addInputDetails = -1;
    QString dumpPath;
    QString projectFilePath;
    QString languageOverride;
    QString themeOverride;
    QSize canvasOverride;
    QString modeOverride;
    int screenshotDelayMs = 1500;
    bool restoreSession = QSettings().value("ui/restoreSession", true).toBool();
    bool showMixer = false;
    const QStringList arguments = QCoreApplication::arguments();
    for (int index = 1; index < arguments.size(); ++index) {
        if (arguments[index] == "--screenshot" && index + 1 < arguments.size()) {
            screenshotPath = arguments[++index];
        } else if (arguments[index] == "--settings-screenshot"
            && index + 1 < arguments.size()) {
            settingsScreenshotPath = arguments[++index];
        } else if (arguments[index] == "--settings-page" && index + 1 < arguments.size()) {
            settingsPage = arguments[++index].toInt();
        } else if (arguments[index] == "--add-input-screenshot"
            && index + 1 < arguments.size()) {
            addInputScreenshotPath = arguments[++index];
        } else if (arguments[index] == "--add-input-category"
            && index + 1 < arguments.size()) {
            addInputCategory = arguments[++index].toInt();
        } else if (arguments[index] == "--add-input-details"
            && index + 1 < arguments.size()) {
            addInputDetails = arguments[++index].toInt();
        } else if (arguments[index] == "--dump-ui" && index + 1 < arguments.size()) {
            dumpPath = arguments[++index];
        } else if (arguments[index] == "--project" && index + 1 < arguments.size()) {
            projectFilePath = arguments[++index];
        } else if (arguments[index] == "--screenshot-delay" && index + 1 < arguments.size()) {
            screenshotDelayMs = arguments[++index].toInt();
        } else if (arguments[index] == "--lang" && index + 1 < arguments.size()) {
            languageOverride = arguments[++index];
        } else if (arguments[index] == "--theme" && index + 1 < arguments.size()) {
            themeOverride = arguments[++index];
        } else if (arguments[index] == "--mode" && index + 1 < arguments.size()) {
            const QString value = arguments[++index].toLower();
            if (value == "landscape" || value == "portrait") {
                modeOverride = value;
            }
        } else if (arguments[index] == "--canvas" && index + 1 < arguments.size()) {
            const QStringList parts = arguments[++index].toLower().split(QLatin1Char('x'));
            bool widthOk = false;
            bool heightOk = false;
            if (parts.size() == 2) {
                const int width = parts[0].toInt(&widthOk);
                const int height = parts[1].toInt(&heightOk);
                if (widthOk && heightOk && width > 0 && height > 0) {
                    canvasOverride = QSize(width, height);
                }
            }
        } else if (arguments[index] == "--show-mixer") {
            showMixer = true;
        } else if (arguments[index] == "--no-restore") {
            restoreSession = false;
        }
    }

    QString language = languageOverride;
    if (language.isEmpty()) {
        language = qEnvironmentVariable("MIXVERA_LANG");
    }
    if (language.isEmpty()) {
        QSettings settings;
        language = settings.value("ui/language").toString();
    }
    if (language.isEmpty()) {
        language = QLocale::system().language() == QLocale::Chinese ? "zh_CN" : "en";
    }

    if (themeOverride.isEmpty()) {
        themeOverride = qEnvironmentVariable("MIXVERA_THEME");
    }
    qt.setProperty("mixvera/theme", themeOverride);
    qt.setProperty("mixvera/language", language);

    auto* translator = new QTranslator(&qt);
    if (language.startsWith("zh", Qt::CaseInsensitive)) {
        if (translator->load(QStringLiteral(":/i18n/mixvera_zh_CN.qm"))) {
            qt.installTranslator(translator);
        } else {
            std::cerr << "Failed to load the Simplified Chinese translation\n";
        }
    }

    mixvera::engine::StubMediaEngine engine;
    if (!engine.initialize()) {
        std::cerr << "Failed to initialize media engine\n";
        return 1;
    }

    auto& app = mixvera::core::Application::instance();
    if (app.initialize() != 0) {
        return 1;
    }
    app.run();

    mixvera::ui::MainWindow window(restoreSession);
    if (!projectFilePath.isEmpty() && !window.loadProject(projectFilePath)) {
        std::cerr << "Failed to load project: " << projectFilePath.toStdString() << "\n";
    }
    if (canvasOverride.isValid() && !canvasOverride.isEmpty()) {
        window.setCanvasSize(canvasOverride.width(), canvasOverride.height(), false);
    } else if (!modeOverride.isEmpty()) {
        window.setCanvasMode(modeOverride == "portrait", false);
    }
    if (showMixer) {
        window.setMixerVisible(true);
    }
    window.show();

    if (!settingsScreenshotPath.isEmpty()) {
        auto* dialog = new mixvera::ui::SettingsDialog(&window);
        dialog->setTheme(mixvera::ui::theme::currentTheme());
        dialog->setLanguage(language.startsWith("zh", Qt::CaseInsensitive)
                ? QStringLiteral("zh_CN")
                : QStringLiteral("en"));
        dialog->setShortcuts(window.shortcutBindings());
        const QSize settingsCanvas = window.canvasSize();
        dialog->setValues(settingsCanvas.width(), settingsCanvas.height(), 30,
            QStringLiteral("recordings"), QString(), QString());
        dialog->setAppSettings(mixvera::ui::AppSettings::load());
        if (auto* nav = dialog->findChild<QListWidget*>("settingsNav")) {
            if (settingsPage >= 0 && settingsPage < nav->count()) {
                nav->setCurrentRow(settingsPage);
            }
        }
        dialog->show();
        QTimer::singleShot(screenshotDelayMs, &window,
            [dialog, settingsScreenshotPath] {
                const QDir directory = QFileInfo(settingsScreenshotPath).absoluteDir();
                if (!directory.exists()) {
                    directory.mkpath(".");
                }
                if (!dialog->grab().save(settingsScreenshotPath)) {
                    std::cerr << "Failed to save settings screenshot: "
                              << settingsScreenshotPath.toStdString() << "\n";
                } else {
                    std::cout << "Settings screenshot saved: "
                              << settingsScreenshotPath.toStdString() << "\n";
                }
                dialog->close();
                QCoreApplication::quit();
            });
    }

    if (!addInputScreenshotPath.isEmpty()) {
        auto* dialog = new mixvera::ui::AddInputDialog(&window);
        if (auto* list = dialog->findChild<QListWidget*>("inputCategoryList")) {
            if (addInputCategory >= 0 && addInputCategory < list->count()) {
                list->setCurrentRow(addInputCategory);
            }
        }
        if (auto* tabs = dialog->findChild<QTabWidget*>("inputDetailsTabs");
            tabs && addInputDetails >= 0) {
            tabs->setCurrentIndex(addInputDetails);
        }
        dialog->show();
        std::cout << "Input select size: " << dialog->width() << "x" << dialog->height()
                  << " (device pixel ratio " << dialog->devicePixelRatioF() << ")\n";
        QTimer::singleShot(screenshotDelayMs, &window,
            [dialog, addInputScreenshotPath] {
                const QDir directory = QFileInfo(addInputScreenshotPath).absoluteDir();
                if (!directory.exists()) {
                    directory.mkpath(".");
                }
                if (!dialog->grab().save(addInputScreenshotPath)) {
                    std::cerr << "Failed to save input select screenshot: "
                              << addInputScreenshotPath.toStdString() << "\n";
                } else {
                    std::cout << "Input select screenshot saved: "
                              << addInputScreenshotPath.toStdString() << "\n";
                }
                dialog->close();
                QCoreApplication::quit();
            });
    }

    if (!screenshotPath.isEmpty() || !dumpPath.isEmpty()) {
        QTimer::singleShot(screenshotDelayMs, &window, [&window, screenshotPath, dumpPath] {
            if (!dumpPath.isEmpty()) {
                const QDir directory = QFileInfo(dumpPath).absoluteDir();
                if (!directory.exists()) {
                    directory.mkpath(".");
                }
                QFile file(dumpPath);
                if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    QTextStream stream(&file);
                    stream << dumpWidget(&window, 0);
                    std::cout << "UI tree written: " << dumpPath.toStdString() << "\n";
                }
            }
            if (screenshotPath.isEmpty()) {
                QCoreApplication::quit();
                return;
            }
            const QDir directory = QFileInfo(screenshotPath).absoluteDir();
            if (!directory.exists()) {
                directory.mkpath(".");
            }
            if (!window.grab().save(screenshotPath)) {
                std::cerr << "Failed to save screenshot: "
                          << screenshotPath.toStdString() << "\n";
            } else {
                std::cout << "Screenshot saved: " << screenshotPath.toStdString() << "\n";
            }
            QCoreApplication::quit();
        });
    }

    const int result = QApplication::exec();
    app.shutdown();
    engine.shutdown();
    return result;
}