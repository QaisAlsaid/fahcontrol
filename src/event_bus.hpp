#pragma once

#include <deque>
#include <functional>
#include <mutex>
#include <type_traits>
#include <vector>

#include "event.hpp"

template <typename EventType = event> class event_bus {
public:
  explicit event_bus(bool allow_blocking = true)
      : m_blocking_allowed(allow_blocking) {}
  ~event_bus() = default;
  event_bus(const event_bus &) = delete;
  event_bus(event_bus &&) = delete;

  template <typename SubEvent = event, typename Fun>
    requires(std::is_base_of_v<EventType, SubEvent> ||
             std::is_same_v<EventType, SubEvent>) &&
            std::is_invocable_r_v<bool, Fun, EventType *>

  void subscribe(Fun &&callback) {
    std::lock_guard<std::mutex> lock{m_mutex};
    m_subscribers.push_back({typeid(SubEvent).hash_code(), callback});
  }

  template <typename SubEvent = event> void send(SubEvent e) {
    std::lock_guard<std::mutex> lock{m_mutex};
    for (const auto &sub : m_subscribers) {
      if (sub.event_type_id == typeid(SubEvent).hash_code() &&
          static_cast<bool>(sub.callback(e)) && m_blocking_allowed) {
        return;
      }
    }
  }

  template <typename SubEvent> void queue(SubEvent e) {
    std::lock_guard<std::mutex> lock{m_mutex};
    m_events.push_back({new SubEvent(e), typeid(SubEvent).hash_code()});
  }

  void update() {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto &e_ : m_events) {
      for (const auto &sub : m_subscribers) {
        if (sub.event_type_id == e_.event_type_id &&
            static_cast<bool>(sub.callback(e_.base_event)) &&
            m_blocking_allowed) {
          break;
        }
      }
      delete e_.base_event;
    }
    m_events.clear();
  }

private:
  struct subscriber {
    size_t event_type_id;
    std::function<bool(EventType *)> callback;
  };

  struct _event {
    EventType *base_event;
    size_t event_type_id;
  };

  mutable std::mutex m_mutex;
  std::vector<subscriber> m_subscribers;
  std::deque<_event> m_events;
  bool m_blocking_allowed;
};
