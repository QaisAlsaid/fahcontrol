#pragma once

#include "layer.hpp"
#include <algorithm>
#include <cstddef>
#include <type_traits>
#include <vector>

class layer_manager {
public:
  template <typename T>
    requires std::is_base_of_v<layer, T>
  void push_layer(const std::string &name) {
    static size_t layer_id = 0;
    m_layers.emplace_back(std::make_unique<T>());
    m_layers.back()->name = name;
    m_layers.back()->id = ++layer_id;
    m_layers.back()->on_attach();
  }

  // returns true if it can pop the layer
  // returns false otherwise
  bool pop_layer(size_t id) {
    auto it = std::find_if(m_layers.begin(), m_layers.end(),
                           [id](const auto &l) { return l->id == id; });
    auto found = it != m_layers.end();
    if (found) {
      it->get()->on_detach();
      m_layers.erase(it);
    }
    return found;
  }

  // returns pointer to layer if found
  // nullptr otherwise
  layer *get_layer(size_t id) {
    auto it = std::find_if(m_layers.begin(), m_layers.end(),
                           [id](const auto &l) { return l->id == id; });
    auto found = it != m_layers.end();
    if (found)
      return it->get();
    return nullptr;
  }

  // returns layer::id if found
  // 0 otherwise
  size_t get_layer_id(const std::string &name) {
    auto it = std::find_if(m_layers.begin(), m_layers.end(),
                           [&name](const auto &l) { return l->name == name; });
    auto found = it != m_layers.end();
    if (found)
      return it->get()->id;
    return 0;
  }

  // returns pointer to first layer with name if found
  // nullptr otherwise
  layer *get_layer_by_name(const std::string &name) {
    auto it = std::find_if(m_layers.begin(), m_layers.end(),
                           [&name](const auto &l) { return l->name == name; });
    auto found = it != m_layers.end();
    if (found)
      return it->get();
    return nullptr;
  }

  // erases the first layer with 'name'
  // returns true if it can pop the layer
  // false otherwise
  bool pop_layer_by_name(const std::string &name) {
    auto it = std::find_if(m_layers.begin(), m_layers.end(),
                           [&name](const auto &l) { return l->name == name; });
    auto found = it != m_layers.end();
    if (found) {
      it->get()->on_detach();
      m_layers.erase(it);
    }
    return found;
  }

  const std::vector<std::unique_ptr<layer>> &get_layers() { return m_layers; }

  void pop_all() {
    std::erase_if(m_layers, [](const auto &l) {
      l->on_detach();
      return true;
    });
  }

private:
  std::vector<std::unique_ptr<layer>> m_layers;
};