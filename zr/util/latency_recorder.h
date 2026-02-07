#pragma once
#include "../../compat/compat.h"
enum class LatencyRecord {
    AddToBook,
    ModToBook,
    CxlToBook,
    TrdToBook
};

 struct LatencyRecorder {
    static LatencyRecorder& singleton() {
        static LatencyRecorder r;
         return r;
     }
     template<typename T>
    void record(T, int64_t) {}
 };
