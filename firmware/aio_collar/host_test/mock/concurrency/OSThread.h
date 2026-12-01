#pragma once
#include <cstdint>
namespace concurrency {
inline long lastIntervalRequest = -1; // last setIntervalFromNow(), for a test that schedules runOnce itself
class OSThread {
  public:
    OSThread(const char *) {}
    virtual ~OSThread() {}
    void setIntervalFromNow(unsigned long ms) { lastIntervalRequest = (long)ms; }
  protected:
    virtual int32_t runOnce() = 0;
};
}
