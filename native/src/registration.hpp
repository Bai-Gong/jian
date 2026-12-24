#pragma once
#include "timelineview.hpp"
#include <fang/picture.hpp>
namespace jian {
inline void registerTypes() {
  fang::registerPicture();
  qmlRegisterUncreatableType<Studio>("Baigong.Jian", 1, 0, "Studio",
                                     "Application instance");
  qmlRegisterUncreatableType<Preview>("Baigong.Jian", 1, 0, "Preview",
                                      "Owned by Studio");
  qmlRegisterType<TimelineView>("Baigong.Jian", 1, 0, "TimelineView");
}
} // namespace jian
