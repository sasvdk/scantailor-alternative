// SPDX-License-Identifier: GPL-3.0-or-later
#include "PerformanceDiagnostics.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonObject>
#include <QJsonDocument>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <map>
#include <cstdlib>
#include <version.h>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <psapi.h>
#endif
namespace PerformanceDiagnostics {
namespace {
struct Aggregate {
  quint64 count = 0;
  double total = 0, max = 0;
  qint64 bytes = 0;
};
struct State {
  QMutex mutex;
  QString directory, stem;
  QFile events;
  QElapsedTimer clock;
  qint64 lastMemorySample = 0;
  std::map<QString, Aggregate> totals;
  quint64 dropped = 0, peakWorking = 0, peakPrivate = 0;
  QByteArray pending;
  std::atomic<quint64> readBytes{0}, writeBytes{0};
  State() {
    directory = qEnvironmentVariable("STA_PERFORMANCE_DIR");
    clock.start();
    if (directory.isEmpty())
      return;
    if (!QDir().mkpath(directory)) {
      directory.clear();
      return;
    }
    stem = QDir(directory).filePath("sta-" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz") + "-"
                                    + QString::number(QCoreApplication::applicationPid()));
    events.setFileName(stem + ".jsonl");
    if (!events.open(QIODevice::WriteOnly)) {
      directory.clear();
      return;
    }
  }
  ~State() {
    if (!directory.isEmpty())
      flush();
  }
};
// Worker pools can outlive QApplication during shutdown. Keep diagnostic state
// alive until process teardown so a late completion cannot access destroyed locks.
State& state() {
  static State* instance = []() {
    auto* value = new State;
    std::atexit([]() { flush(); });
    return value;
  }();
  return *instance;
}
void sampleMemory(State& s) {
#ifdef Q_OS_WIN
  using Query = BOOL(WINAPI*)(HANDLE, PPROCESS_MEMORY_COUNTERS, DWORD);
  static Query query
      = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo"));
  PROCESS_MEMORY_COUNTERS_EX memory{};
  memory.cb = sizeof(memory);
  if (query && query(GetCurrentProcess(), reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&memory), sizeof(memory))) {
    s.peakWorking = qMax(s.peakWorking, quint64(memory.PeakWorkingSetSize));
    s.peakPrivate = qMax(s.peakPrivate, quint64(memory.PrivateUsage));
  }
#endif
}
}  // namespace
bool enabled() {
  static const bool active = !state().directory.isEmpty();
  return active;
}
void addBytes(bool writing, qint64 bytes) {
  if (!enabled() || bytes <= 0)
    return;
  if (writing)
    state().writeBytes += quint64(bytes);
  else
    state().readBytes += quint64(bytes);
}
void event(const QString& stage, double ms, const QString& status, const QString& detail, qint64 bytes) {
  if (!enabled())
    return;
  auto& s = state();
  QMutexLocker lock(&s.mutex);
  if (s.clock.elapsed() - s.lastMemorySample >= 250) {
    sampleMemory(s);
    s.lastMemorySample = s.clock.elapsed();
  }
  auto& a = s.totals[stage + "/" + status];
  ++a.count;
  a.total += ms;
  a.max = qMax(a.max, ms);
  a.bytes += bytes;
  QJsonObject row{{"elapsed_ms", s.clock.nsecsElapsed() / 1e6},
                  {"stage", stage},
                  {"duration_ms", ms},
                  {"status", status},
                  {"detail", detail},
                  {"bytes", double(bytes)},
                  {"thread", QString::number(quintptr(QThread::currentThreadId()))}};
  const auto encoded = QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n';
  if (s.pending.size() + encoded.size() <= 4 * 1024 * 1024)
    s.pending += encoded;
  else
    ++s.dropped;
}
void flush() {
  if (!enabled())
    return;
  auto& s = state();
  QMutexLocker lock(&s.mutex);
  sampleMemory(s);
  if (!s.pending.isEmpty()) {
    if (s.events.write(s.pending) != s.pending.size())
      ++s.dropped;
    s.pending.clear();
    s.events.flush();
  }
  QJsonObject stages;
  for (const auto& entry : s.totals) {
    const auto& a = entry.second;
    stages[entry.first]
        = QJsonObject{{"count", double(a.count)}, {"total_ms", a.total}, {"max_ms", a.max}, {"bytes", double(a.bytes)}};
  }
  QJsonObject report{{"schema", 1},
                     {"version", VERSION},
                     {"pid", double(QCoreApplication::applicationPid())},
                     {"elapsed_ms", s.clock.nsecsElapsed() / 1e6},
                     {"stages", stages},
                     {"tiff_device_bytes_read", double(s.readBytes.load())},
                     {"tiff_device_bytes_written", double(s.writeBytes.load())},
                     {"peak_working_set_bytes", double(s.peakWorking)},
                     {"sampled_peak_private_bytes", double(s.peakPrivate)},
                     {"dropped_event_records", double(s.dropped)},
                     {"notes",
                      "Durations may overlap and must not be summed as wall time. TIFF bytes are QIODevice traffic, "
                      "including rereads/rewrites, not physical disk I/O. File-decode bytes are logical file sizes. "
                      "Memory is per process; private memory sampled every 250 ms. Files may contain local paths."}};
  QSaveFile summary(s.stem + "-summary.json");
  if (summary.open(QIODevice::WriteOnly)) {
    summary.write(QJsonDocument(report).toJson());
    summary.commit();
  }
}
void startSampling() {
  if (!enabled())
    return;
  auto* app = QCoreApplication::instance();
  if (!app)
    return;
  static bool started = false;
  if (started)
    return;
  started = true;
  auto* timer = new QTimer(app);
  timer->setInterval(250);
  QObject::connect(timer, &QTimer::timeout, app, [] {
    auto& s = state();
    {
      QMutexLocker lock(&s.mutex);
      sampleMemory(s);
    }
    static int ticks = 0;
    if (++ticks % 4 == 0)
      flush();
  });
  timer->start();
  QObject::connect(app, &QCoreApplication::aboutToQuit, app, [] {
    event("session", 0, "finished");
    flush();
  });
  event("session", 0, "started");
  flush();
}
Scope::Scope(const QString& stage, const QString& detail) : m_enabled(enabled()), m_stage(stage), m_detail(detail) {
  if (m_enabled)
    m_timer.start();
}
Scope::~Scope() {
  if (m_enabled)
    finish("cancelled_or_failed");
}
void Scope::finish(const QString& status, qint64 bytes) {
  if (!m_enabled)
    return;
  event(m_stage, m_timer.nsecsElapsed() / 1e6, status, m_detail, bytes);
  m_enabled = false;
}
StageTimer::StageTimer(const char* stage) : m_stage(stage), m_enabled(enabled()) {
  if (m_enabled)
    m_timer.start();
}
StageTimer::~StageTimer() {
  if (m_enabled)
    event(QString::fromLatin1(m_stage), m_timer.nsecsElapsed() / 1e6, QStringLiteral("complete"));
}
}  // namespace PerformanceDiagnostics
