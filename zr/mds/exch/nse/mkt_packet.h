#pragma once
#include "../../../../compat/compat.h"

namespace exch {
namespace nse {

struct MktDataPacket {
    struct Header {
        int64_t m_recv_time{0};
        int64_t m_exch_time{0};
        int64_t m_consume_time{0};
    } m_header;
};

}  // namespace nse
}  // namespace exch
