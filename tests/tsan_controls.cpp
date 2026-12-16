#include <QCoreApplication>
#include <QSemaphore>
#include <QThread>
#include <QThreadPool>
#include <QTimer>

#include <cstdlib>

namespace {
constexpr int timeout = 5000;

int queued(QCoreApplication& app) {
  QThread thread;
  auto* worker = new QObject;
  if (!worker->moveToThread(&thread)) {
    delete worker;
    return 2;
  }
  QObject::connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
  thread.start();
  QTimer::singleShot(timeout, &app, [] { QCoreApplication::exit(3); });
  const bool posted = QMetaObject::invokeMethod(
      worker,
      [&app, value = 41] {
        if (QThread::currentThread() == app.thread()) {
          return;
        }
        QMetaObject::invokeMethod(
            &app,
            [&app, result = value + 1] {
              QCoreApplication::exit(result == 42 && QThread::currentThread() == app.thread() ? 0 : 4);
            },
            Qt::QueuedConnection);
      },
      Qt::QueuedConnection);
  const int status = posted ? QCoreApplication::exec() : 5;
  thread.quit();
  if (!thread.wait(timeout)) {
    std::_Exit(6);
  }
  return status;
}

int lifecycle() {
  QSemaphore destroyed;
  QThread thread;
  auto* worker = new QObject;
  if (!worker->moveToThread(&thread)) {
    delete worker;
    return 2;
  }
  QObject::connect(worker, &QObject::destroyed, [&] { destroyed.release(); });
  QObject::connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
  thread.start();
  if (!QMetaObject::invokeMethod(worker, [&] { thread.quit(); }, Qt::QueuedConnection)) {
    std::_Exit(3);
  }
  if (!thread.wait(timeout)) {
    std::_Exit(4);
  }
  return destroyed.tryAcquire() ? 0 : 5;
}

int poolShutdown() {
  QSemaphore entered;
  QSemaphore release;
  QSemaphore done;
  QThreadPool pool;
  pool.start([&] {
    entered.release();
    if (release.tryAcquire(1, timeout)) {
      done.release();
    }
  });
  const bool started = entered.tryAcquire(1, timeout);
  release.release();
  const bool completed = done.tryAcquire(1, timeout);
  if (!pool.waitForDone(timeout)) {
    std::_Exit(2);
  }
  return started && completed ? 0 : 3;
}
}  // namespace

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  if (argc != 2) {
    return 1;
  }
  const auto control = QCoreApplication::arguments().at(1);
  if (control == "queued") {
    return queued(app);
  }
  if (control == "lifecycle") {
    return lifecycle();
  }
  if (control == "pool") {
    return poolShutdown();
  }
  return 1;
}
