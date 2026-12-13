// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef SCANTAILOR_CORE_PROJECTSESSIONTESTACCESS_H_
#define SCANTAILOR_CORE_PROJECTSESSIONTESTACCESS_H_

// Included only by check programs. The one definition of ProjectSession::TestAccess.

#include "ProjectSession.h"

class ProjectSession::TestAccess {
 public:
  static bool autoSaveTimerActive(const ProjectSession& session) { return session.m_autoSaveTimer.isActive(); }
  // What the timer does when it runs out, without waiting for it.
  static void runAutoSaveTimeout(ProjectSession& session) { session.autoSaveTimedOut(); }
};

#endif  // SCANTAILOR_CORE_PROJECTSESSIONTESTACCESS_H_
