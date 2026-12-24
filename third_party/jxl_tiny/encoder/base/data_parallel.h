// ANetFLIGHT: a serial stand-in for libjxl-tiny's thread pool.  The door
// encodes one small picture at a time, so it needs no threads.
#ifndef ENCODER_BASE_DATA_PARALLEL_H_
#define ENCODER_BASE_DATA_PARALLEL_H_

#include <stddef.h>
#include <stdint.h>

#include "encoder/base/status.h"

namespace jxl {

class ThreadPool {
 public:
  static Status NoInit(size_t) { return true; }

  template <class InitFunc, class DataFunc>
  Status Run(uint32_t begin, uint32_t end, const InitFunc& init_func,
             const DataFunc& data_func, const char* = "") {
    if (begin == end) return true;
    if (!init_func(static_cast<size_t>(1))) return false;
    for (uint32_t i = begin; i < end; ++i) data_func(i, 0);
    return true;
  }
};

template <class InitFunc, class DataFunc>
Status RunOnPool(ThreadPool* pool, uint32_t begin, uint32_t end,
                 const InitFunc& init_func, const DataFunc& data_func,
                 const char* caller) {
  return pool->Run(begin, end, init_func, data_func, caller);
}

}  // namespace jxl

#endif  // ENCODER_BASE_DATA_PARALLEL_H_
