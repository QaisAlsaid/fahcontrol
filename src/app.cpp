#include "app.hpp"
#include <cassert>
#include <iostream>

#include "imgui-SFML.h"
#include "imgui.h"

#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/Window/Event.hpp>

app *app::s_instance = nullptr;

void app::set(app *instance) { s_instance = instance; }

app *app::get() {
  assert(s_instance != nullptr);
  return s_instance;
}

auto app::start() -> app_status {
  _init();
  init();
  sf::Clock delta_clock;
  while (m_window.isOpen()) {
    while (const auto event = m_window.pollEvent()) {
      ImGui::SFML::ProcessEvent(m_window, *event);

      if (event->is<sf::Event::Closed>()) {
        m_window.close();
      }
    }
    m_event_bus.update();

    auto delta = delta_clock.restart();
    ImGui::SFML::Update(m_window, delta);

    m_window.clear();
    for (auto &layer : m_layer_manager.get_layers()) {
      layer->on_update(delta.asSeconds());
    }

    for (auto &layer : m_layer_manager.get_layers()) {
      layer->on_gui_update();
    }
    ImGui::SFML::Render(m_window);
    m_window.display();
  }

  for (auto &layer : m_layer_manager.get_layers()) {
    layer->on_detach();
  }

  return app_status::ok;
}

auto app::_init() -> app_status {
  m_event_bus.subscribe([this](event *ev) { return on_event(ev); });

  m_window = sf::RenderWindow(sf::VideoMode({640, 480}), "fahcontrol");
  m_window.setFramerateLimit(60);
  if (!ImGui::SFML::Init(m_window)) {
    std::cerr << "failed to initialize imgui sfml binding.\n";
    return app_status::init_fail;
  }

  for (auto &layer : m_layer_manager.get_layers()) {
    layer->on_attach();
  }

  return app_status::ok;
}

bool app::on_event(event *e) { return false; }