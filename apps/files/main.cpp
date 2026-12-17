#include "directory_controller.h"
#include "engine_setup.h"
#include "initial_directory.h"
#include "settings/files_preferences.h"
#include "settings/xdg_paths.h"
#include "state/state_store.h"
#include "warning_sink.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>

#include <HolonightFileBrowser/preview/image_policy.h>
#include <cstdlib>

#ifdef FILES_NATIVE_PREVIEW_LAB
#include "isolated_preview_acceptance.h"
#include "native_preview_observer.h"
#endif

int main(int argc, char* argv[]) {
#ifdef FILES_NATIVE_PREVIEW_LAB
  QElapsedTimer labClock;
  labClock.start();
#endif
  configurePreviewImageLimits();
  QGuiApplication app(argc, argv);
  QGuiApplication::setApplicationName(QStringLiteral("holonight-files"));
  QGuiApplication::setApplicationDisplayName(QStringLiteral("HoloNight Files"));
  QGuiApplication::setApplicationVersion(QStringLiteral(FILES_VERSION));
  QGuiApplication::setOrganizationDomain(QStringLiteral("holonight.org"));
  QGuiApplication::setDesktopFileName(QStringLiteral("org.holonight.Files"));
  QGuiApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("org.holonight.Files")));
  QCommandLineParser parser;
  parser.setApplicationDescription(
      QCoreApplication::translate("main", "HoloNight Files — a keyboard-driven file manager."));
  parser.addHelpOption();
  parser.addVersionOption();
  parser.addPositionalArgument(QStringLiteral("folder"), QCoreApplication::translate("main", "Folder to open"),
                               QStringLiteral("[folder]"));
#ifdef FILES_NATIVE_PREVIEW_LAB
  parser.addOption({QStringLiteral("verify-isolated-preview"), QStringLiteral("Run offscreen preview acceptance")});
  parser.addOption({QStringLiteral("image-runtime"), QStringLiteral("Explicit acceptance runtime directory"),
                    QStringLiteral("directory")});
#endif
  parser.process(app);
  const auto arguments = parser.positionalArguments();
  if (arguments.size() > 1) {
    QTextStream(stderr) << QCoreApplication::translate("main", "Open at most one folder.") << '\n';
    return EXIT_FAILURE;
  }
#ifdef FILES_NATIVE_PREVIEW_LAB
  if (parser.isSet("verify-isolated-preview")) {
    return verifyIsolatedPreview({.directory = parser.value("image-runtime")}, arguments.value(0));
  }
#endif
  // Capture startup settings before any folder opens. Header preferences reload independently.
  StderrWarningSink warnings;
  FilesPreferences preferences;
  const auto settings = preferences.settings();
  const bool restoreEnabled = settings.general().restoreLastLocation();
  // State is only consulted when it can matter, so a disabled restore never warns about it.
  const auto stored = restoreEnabled && arguments.isEmpty()
                          ? StateStore(XdgPaths::stateFilePath(), XdgPaths::stateDirPath()).load(warnings)
                          : StateLoadResult{};
  const auto plan = planStartup(arguments, restoreEnabled, stored.last_location);
  QGuiApplication::setQuitOnLastWindowClosed(false);
#ifdef FILES_NATIVE_PREVIEW_LAB
  const auto runtime = parser.isSet("image-runtime")
                           ? HolonightFileBrowser::ImageRuntimeOptions{.directory = parser.value("image-runtime")}
                           : HolonightFileBrowser::defaultImageRuntimeOptions();
  DirectoryController controller(runtime);
#else
  DirectoryController controller;
#endif
  controller.configureRestore(restoreEnabled);
#ifdef FILES_NATIVE_PREVIEW_LAB
  NativePreviewObserver observer(controller, labClock);
#endif
  QObject::connect(&app, &QGuiApplication::lastWindowClosed, &controller, &DirectoryController::shutdown);
  QObject::connect(&controller, &DirectoryController::shutdownFinished, &app, &QCoreApplication::quit);
  QQmlApplicationEngine engine;
#ifdef FILES_NATIVE_PREVIEW_LAB
  initializeFilesEngine(engine, runtime);
#else
  initializeFilesEngine(engine);
#endif
  QObject::connect(
      &engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(EXIT_FAILURE); },
      Qt::QueuedConnection);
  engine.setInitialProperties({
      {QStringLiteral("controller"), QVariant::fromValue(&controller)},
      {QStringLiteral("preferences"), QVariant::fromValue(&preferences)},
  });
  engine.loadFromModule("HolonightFiles", "Main");
  if (engine.rootObjects().isEmpty()) {
    return EXIT_FAILURE;
  }
  if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
    QObject::connect(
        window, &QQuickWindow::frameSwapped, &controller, [&controller] { controller.finder()->warmUp(); },
        static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::SingleShotConnection));
  }
#ifdef FILES_NATIVE_PREVIEW_LAB
  observer.attach(engine.rootObjects().first());
#endif
  // Deferred so QML bindings to controller's properties are connected before the first load
  // fires changed(), matching how holonight-viewer sequences ImageDocument::open().
  QTimer::singleShot(0, &controller, [&controller, plan] {
    if (plan.resolved) {
      controller.open(plan.resolved->path, plan.resolved->fallback_reason);
    } else {
      controller.openRestoreCandidate(plan.pending_candidate_path);
    }
  });
  return QGuiApplication::exec();
}
