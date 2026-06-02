#pragma once

#include "SFML/Graphics/RenderWindow.hpp"
#include "event.hpp"
#include "event_bus.hpp"
#include "layer_manager.hpp"
#include <mutex>

class app {
public:
  enum class app_status { ok, init_fail, loop_fail, shutdown_fail };

public:
  app_status start();

  static app *get();
  static void set(app *instance);

  virtual app_status init() {}; // gets called whenever the app is initializing
  virtual app_status shutdown() {}; // gets called when the app shuts down

  // since the event bus wont change, calling this from other threads is safe
  event_bus<event> &get_event_bus() { return m_event_bus; }
  layer_manager &get_layer_manager() { return m_layer_manager; }

private:
  bool on_event(event *e);
  app_status _init();

private:
  static app *s_instance;
  sf::RenderWindow m_window;
  layer_manager m_layer_manager;
  event_bus<event> m_event_bus;
};