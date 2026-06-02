#pragma once

#include "event.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>

struct sink {
  uint32_t index;
  std::string name;
  float volume;
  bool muted;
};

enum class output_sink_type { software, hardware, all = software | hardware };

struct output_sink : public sink {
  std::string description;
  output_sink_type type;

private:
  void *meter_stream;
  friend class pulse;
};

enum class playback_sink_type { app, virtual_, all = app | virtual_ };

struct playback_sink : public sink {
  uint32_t output_sink_index;
  playback_sink_type type;
};

enum class sink_event_type { new_, update, remove };

struct output_sink_event : public event {
  sink_event_type type;
  output_sink sink;
};

struct playback_sink_event : public event {
  sink_event_type type;
  playback_sink sink;
};

struct server_info {
  std::string name;
  std::string default_output_sink_name;
};

struct server_event : public event {
  server_info data;
};

struct meter_info {
  uint32_t sink_index;
  float peak;
};

struct meter_event : public event {
  meter_info data;
};

struct pa_threaded_mainloop;
struct pa_context;
struct pa_sink_info;
struct pa_sink_input_info;
struct pa_server_info;
struct pa_stream;

class pulse {
public:
  pulse();
  ~pulse();

  bool connect();

  void set_volume(uint32_t sink_idx, float volume, bool is_playback_sink);
  void set_mute(uint32_t sink_idx, bool mute, bool is_playback_sink);

private:
  // pulse callbacks
  static void context_state_callback(pa_context *ctx, void *ud);

  static void output_sink_info_callback(pa_context *ctx,
                                        const pa_sink_info *info, int eol,
                                        void *ud);

  static void playback_sink_info_callback(pa_context *ctx,
                                          const pa_sink_input_info *info,
                                          int eol, void *ud);

  static void subscribe_callback(pa_context *ctx, uint32_t event_type,
                                 uint32_t idx, void *ud);

  static void server_info_callback(pa_context *ctx, const pa_server_info *info,
                                   void *ud);

  static void meter_read_callback(pa_stream *s, size_t len, void *ud);

private:
  pa_threaded_mainloop *m_mainloop;
  pa_context *m_context;
  std::mutex m_data_mutex;
  // mutable data
  std::unordered_map<uint32_t, output_sink> m_output_sinks;
  std::unordered_map<uint32_t, playback_sink> m_playback_sinks;
  std::string default_sink_name;
};