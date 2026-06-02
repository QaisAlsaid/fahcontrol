#include "SFML/Audio/Sound.hpp"
#include "SFML/Audio/SoundBuffer.hpp"
#include "app.hpp"
#include "imgui.h"

#include "imgui_internal.h"
#include "pulse.hpp"
#include <iostream>
/*
#include "imgui-SFML.h"

#include "pulse.hpp"
#include <iostream>

#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/Window/Event.hpp>
#include <string>
#include <unordered_map>

int main() {
  sf::RenderWindow window(sf::VideoMode({640, 480}), "ImGui + SFML = <3");
  window.setFramerateLimit(60);
  if (!ImGui::SFML::Init(window)) {
    std::cerr << "failed to initialize imgui sfml binding.\n";
    return -1;
  }

  pulse p;
  if (!p.connect()) {
    std::cerr << "failed to establish connection with pulse server.\n";
    return -1;
  }

  sf::CircleShape shape(100.f);
  shape.setFillColor(sf::Color::Green);
  sf::Clock deltaClock;
  while (window.isOpen()) {

    while (const auto event = window.pollEvent()) {
      ImGui::SFML::ProcessEvent(window, *event);

      if (event->is<sf::Event::Closed>()) {
        window.close();
      }
    }

    ImGui::SFML::Update(window, deltaClock.restart());

    ImGui::ShowDemoWindow();

    ImGui::Begin("Hello, world!");

    auto out = p.get_output_sinks();
    for (const auto &s : out)
      ImGui::Text("%s, vol: %f", s.second.name.c_str(), s.second.volume);
    ImGui::End();

    window.clear();
    window.draw(shape);
    ImGui::SFML::Render(window);
    window.display();
  }

  ImGui::SFML::Shutdown();
}
*/

class fahcontrol_app_layer : public layer {
public:
  virtual void on_attach() {
    app::get()->get_event_bus().subscribe<server_event>(
        [this](event *ev) { return on_server_event(ev); });
    app::get()->get_event_bus().subscribe<output_sink_event>(
        [this](event *ev) { return on_output_sink_event(ev); });
    app::get()->get_event_bus().subscribe<playback_sink_event>(
        [this](event *ev) { return on_playback_sink_event(ev); });
    app::get()->get_event_bus().subscribe<meter_event>(
        [this](event *ev) { return on_meter_event(ev); });

    if (!m_pulse.connect()) {
      std::cerr << "failed to establish connection with pulse server.\n";
    }
    fahsoundbuffer.loadFromFile("fah.mp3");
    fahsound = new sf::Sound{fahsoundbuffer};
  }
  virtual void on_update(float delta) {}
  virtual void on_gui_update() {
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    ImGui::Begin("Main", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);

    if (ImGui::BeginTabBar("Main_TabBar",
                           ImGuiTabBarFlags_Reorderable |
                               ImGuiTabBarFlags_FittingPolicyScroll |
                               ImGuiTabBarFlags_NoCloseWithMiddleMouseButton)) {

      if (ImGui::BeginTabItem("Playback", nullptr,
                              ImGuiTabItemFlags_NoCloseButton)) {
        for (const auto &[_, sink] : m_playback_sinks) {

          ImGui::Text("%s", sink.name.c_str());
          std::string label = "##";
          label += sink.name + "_volume";
          float temp_vol = sink.volume;
          if (ImGui::SliderFloat(label.c_str(), &temp_vol, 0.0f, 1.5f) &&
              temp_vol != sink.volume) {
            m_pulse.set_volume(sink.index, temp_vol, true);
            fahsound->setVolume(temp_vol * 100.0f / 1.5f);
            fahsound->play();
          }
          ImGui::SameLine();

          bool temp_mute = sink.muted;
          if (ImGui::Checkbox(
                  (std::string("mute##") + std::to_string(sink.index)).c_str(),
                  &temp_mute)) {
            m_pulse.set_mute(sink.index, temp_mute, true);
          }
        }
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem("Output", nullptr,
                              ImGuiTabItemFlags_NoCloseButton)) {
        for (const auto &[idx, sink] : m_output_sinks) {
          ImGui::Text("%s", sink.name.c_str());
          std::string label = "##";
          label += sink.name + "_volume";
          float temp_vol = sink.volume;
          if (ImGui::SliderFloat(label.c_str(), &temp_vol, 0.0f, 1.5f) &&
              temp_vol != sink.volume) {
            m_pulse.set_volume(sink.index, temp_vol, false);
            fahsound->setVolume(temp_vol * 100.0f / 1.5f);
            fahsound->play();
          }
          ImGui::SameLine();
          bool temp_mute = sink.muted;
          if (ImGui::Checkbox(
                  (std::string("mute##") + std::to_string(sink.index)).c_str(),
                  &temp_mute)) {
            m_pulse.set_mute(sink.index, temp_mute, false);
          }
          if (auto it = m_peaks.find(idx); it != m_peaks.end()) {
            ImGui::ProgressBar(it->second, {0.0f, 150.0f});
          }
        }

        ImGui::EndTabItem();
      }

      ImGui::EndTabBar();
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
  }
  virtual void on_detach() {}

  bool on_output_sink_event(event *e) {
    auto os_ev = (output_sink_event *)e;
    std::cout << "os_ev: tp: " << (uint32_t)os_ev->type
              << ", sink: " << os_ev->sink.name << "\n";
    if (os_ev->type == sink_event_type::remove) {
      auto it = m_output_sinks.find(os_ev->sink.index);
      if (m_output_sinks.end() != it) {
        m_output_sinks.erase(it);
      } else {
        std::cerr << "error removing output sink: [" << os_ev->sink.index
                  << ", " << os_ev->sink.name << "], does not exist.\n";
      }
      auto p_it = m_peaks.find(os_ev->sink.index);
      if (m_peaks.end() != p_it) {
        m_peaks.erase(p_it);
      }
    } else {
      m_output_sinks[os_ev->sink.index] = os_ev->sink;
    }
    return false;
  }

  bool on_meter_event(event *e) {
    auto m_ev = (meter_event *)e;
    m_peaks[m_ev->data.sink_index] = m_ev->data.peak;
    return false;
  }

  bool on_playback_sink_event(event *ev) {
    auto ps_ev = (playback_sink_event *)ev;
    if (ps_ev->type == sink_event_type::remove) {
      auto it = m_playback_sinks.find(ps_ev->sink.index);
      if (m_playback_sinks.end() != it) {
        m_playback_sinks.erase(it);
      } else {
        std::cerr << "error removing playback sink: [" << ps_ev->sink.index
                  << ", " << ps_ev->sink.name << "], does not exist.\n";
      }
    } else {
      m_playback_sinks[ps_ev->sink.index] = ps_ev->sink;
    }
    return false;
  }

  bool on_server_event(event *ev) {
    auto s_ev = (server_event *)ev;
    m_server_info = s_ev->data;
    return false;
  }

private:
  pulse m_pulse;
  server_info m_server_info;
  std::unordered_map<uint32_t, output_sink> m_output_sinks;
  std::unordered_map<uint32_t, playback_sink> m_playback_sinks;
  std::unordered_map<uint32_t, float> m_peaks;
  sf::SoundBuffer fahsoundbuffer;
  sf::Sound *fahsound;
};

class fahcontrol_app : public app {
public:
  app_status init() {
    get_layer_manager().push_layer<fahcontrol_app_layer>(
        "fahcontrol_app_layer");
    return app_status::ok;
  }
};

int main() {
  auto fah = new fahcontrol_app{};
  app::set(fah);
  app::get()->start();
  delete fah;
}
