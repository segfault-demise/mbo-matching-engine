#pragma once

#include <unordered_map>
#include <string>
#include <cstdint>

#include "C:\Users\manas\orderbook\compat\compat.h"

ZR_MDS_BEGIN

/* =======================
   Environment Map
   ======================= */

   class EnvMap {
    std::unordered_map<std::string, bool> m_bool_map;

public:
    /* ----- fluent chaining support ----- */

    EnvMap& touch_key(const char*) {
        // No-op, but enables chaining
        return *this;
    }

    EnvMap& env_map() {
        return *this;
    }

    const EnvMap& env_map() const {
        return *this;
    }

    /* ----- typed lookup used by mbo_v2 ----- */
    template <typename T>
    T find_value(const char*, T default_val) const {
        return default_val;
    }

    /* ----- helpers (optional but useful) ----- */
    void set_bool(const std::string& key, bool value) {
        m_bool_map[key] = value;
    }
};

/* =======================
   AppInfo
   ======================= */

struct AppInfo {
private:
    bool m_use_crossing_logic{false};
    bool m_use_proxy_exch_sim{false};
    bool m_is_sim{true};
    EnvMap m_env_map;

public:
    /* ----- setters (used in main.cpp) ----- */
    void set_use_crossing_logic(bool v) { m_use_crossing_logic = v; }
    void set_use_proxy_exch_sim(bool v) { m_use_proxy_exch_sim = v; }
    void set_is_sim(bool v) { m_is_sim = v; }

    /* ----- getters (used inside engine) ----- */
    bool use_crossing_logic() const { return m_use_crossing_logic; }
    bool use_proxy_exch_sim() const { return m_use_proxy_exch_sim; }
    bool is_sim() const { return m_is_sim; }

    EnvMap& env_map() { return m_env_map; }
    const EnvMap& env_map() const { return m_env_map; }
};

/* =======================
   Global AppInfo instance
   ======================= */

inline AppInfo s_app_info;

ZR_MDS_END


