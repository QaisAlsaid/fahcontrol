#pragma once
#include <string>

class layer {
public:
  virtual ~layer() = default;

  virtual void on_attach() = 0;
  virtual void on_update(float delta) = 0;
  virtual void on_gui_update() = 0;
  virtual void on_detach() = 0;

  std::string &get_name() { return name; }

  size_t get_id() { return id; }

protected:
  std::string name = "layer";
  size_t id = 0;

private:
  friend class layer_manager;
};