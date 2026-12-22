#include "Activity.h"

#include <PerfLog.h>

#include "ActivityManager.h"
#include "components/UITheme.h"
#include "fork/ReaderSideButtons.h"

void Activity::onEnter() {
  LOG_DBG("ACT", "Entering activity: %s", name.c_str());
  perflog::markNamed("enter:", name.c_str());
  readersidebuttons::deactivate();  // Fork: a new screen ends the reader's page view
}

void Activity::onExit() {
  LOG_DBG("ACT", "Exiting activity: %s", name.c_str());
  perflog::markNamed("exit:", name.c_str());
}

void Activity::requestUpdate(bool immediate) { activityManager.requestUpdate(immediate); }

void Activity::requestUpdateAndWait() { activityManager.requestUpdateAndWait(); }

void Activity::showPopupMessage(const char* message, const unsigned long delayMs, const int progress) {
  {
    RenderLock lock;
    const Rect popup = GUI.drawPopup(renderer, message);
    if (progress >= 0) GUI.fillPopupProgress(renderer, popup, progress);
  }
  if (delayMs > 0) delay(delayMs);
}

void Activity::onGoHome(HomeMenuItem item) { activityManager.goHome(item); }

void Activity::onSelectBook(const std::string& path) { activityManager.goToReader(path); }

void Activity::startActivityForResult(std::unique_ptr<Activity>&& activity, ActivityResultHandler resultHandler) {
  this->resultHandler = std::move(resultHandler);
  activityManager.pushActivity(std::move(activity));
}

void Activity::setResult(ActivityResult&& result) { this->result = std::move(result); }

void Activity::finish() { activityManager.popActivity(); }
