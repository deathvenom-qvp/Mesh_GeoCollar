#pragma once
template <class T, class A> class CallbackObserver
{
  public:
    CallbackObserver(T *, int (T::*)(A)) {}
};
