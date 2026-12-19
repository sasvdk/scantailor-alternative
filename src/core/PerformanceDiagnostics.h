// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QElapsedTimer>
namespace PerformanceDiagnostics {
bool enabled();
void event(const QString& stage,
           double milliseconds = 0,
           const QString& status = QString(),
           const QString& detail = QString(),
           qint64 bytes = 0);
void addBytes(bool writing, qint64 bytes);
void flush();
void startSampling();
class Scope {
 public:
  explicit Scope(const QString& stage, const QString& detail = QString());
  ~Scope();
  void finish(const QString& status = QStringLiteral("complete"), qint64 bytes = 0);

 private:
  bool m_enabled;
  QString m_stage, m_detail;
  QElapsedTimer m_timer;
};
// Times the rest of the enclosing block under a fixed stage name. With diagnostics off it costs one
// branch, so it can sit inside per-page code. The stage name must outlive the timer (use a literal).
class StageTimer {
 public:
  explicit StageTimer(const char* stage);
  ~StageTimer();
  StageTimer(const StageTimer&) = delete;
  StageTimer& operator=(const StageTimer&) = delete;

 private:
  const char* m_stage;
  bool m_enabled;
  QElapsedTimer m_timer;
};
}  // namespace PerformanceDiagnostics
