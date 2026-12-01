#pragma once
#include <cstdint>
namespace concurrency {
class OSThread {
  public:
    OSThread(const char *) {}
    virtual ~OSThread() {}
    void setIntervalFromNow(unsigned long) {}
  protected:
    virtual int32_t runOnce() = 0;
};
}
