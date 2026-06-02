#include "pulse.hpp"
#include "app.hpp"
#include <iostream>
#include <mutex>
#include <pulse/context.h>
#include <pulse/def.h>
#include <pulse/introspect.h>
#include <pulse/mainloop-api.h>
#include <pulse/operation.h>
#include <pulse/proplist.h>
#include <pulse/sample.h>
#include <pulse/stream.h>
#include <pulse/subscribe.h>
#include <pulse/thread-mainloop.h>
#include <pulse/timeval.h>
#include <pulse/volume.h>

struct pulse_ud {
  pulse *_this;
};

struct server_info_ud : public pulse_ud {};

struct sink_info_ud : public pulse_ud {
  sink_event_type event_type;
};

struct output_sink_info_ud : public sink_info_ud {};

struct playback_sink_info_ud : public sink_info_ud {};

struct meter_read_ud : public pulse_ud {};

pulse::pulse() {
  m_mainloop = pa_threaded_mainloop_new();
  pa_mainloop_api *api = pa_threaded_mainloop_get_api(m_mainloop);
  m_context = pa_context_new(api, "fahcontrol");

  pa_threaded_mainloop_start(m_mainloop);
}

pulse::~pulse() {
  pa_threaded_mainloop_stop(m_mainloop);
  pa_threaded_mainloop_free(m_mainloop);
  m_mainloop = nullptr;
  m_context = nullptr;
}

bool pulse::connect() {
  pa_threaded_mainloop_lock(m_mainloop);
  pa_context_set_state_callback(m_context, context_state_callback, this);

  if (pa_context_connect(m_context, nullptr, PA_CONTEXT_NOFLAGS, nullptr) < 0) {
    pa_threaded_mainloop_unlock(m_mainloop);
    return false;
  }
  pa_context_state_t state;
  while ((state = pa_context_get_state(m_context)) != PA_CONTEXT_READY) {
    if (state == PA_CONTEXT_FAILED || state == PA_CONTEXT_TERMINATED) {
      pa_threaded_mainloop_unlock(m_mainloop);
      return false;
    }
    pa_threaded_mainloop_wait(m_mainloop);
  }
  pa_context_set_subscribe_callback(
      m_context, (pa_context_subscribe_cb_t)subscribe_callback, this);
  pa_context_subscribe(m_context, PA_SUBSCRIPTION_MASK_ALL, nullptr, this);

  // bootstrap
  pa_operation *server_op = pa_context_get_server_info(
      m_context, server_info_callback, new server_info_ud{this});
  pa_operation *sink_op = pa_context_get_sink_info_list(
      m_context, output_sink_info_callback,
      new output_sink_info_ud{this, sink_event_type::new_});
  pa_operation *sink_input_op = pa_context_get_sink_input_info_list(
      m_context, playback_sink_info_callback,
      new playback_sink_info_ud{this, sink_event_type::new_});

  // ensure data is bootstrapped
  while (pa_operation_get_state(server_op) == PA_OPERATION_RUNNING ||
         pa_operation_get_state(sink_op) == PA_OPERATION_RUNNING ||
         pa_operation_get_state(sink_input_op) == PA_OPERATION_RUNNING) {
    pa_threaded_mainloop_wait(m_mainloop);
  }

  pa_operation_unref(server_op);
  pa_operation_unref(sink_op);
  pa_operation_unref(sink_input_op);

  pa_threaded_mainloop_unlock(m_mainloop);
  return true;
}

void pulse::context_state_callback(pa_context *ctx, void *ud) {
  auto *this_ = (pulse *)ud;
  switch (pa_context_get_state(ctx)) {
  case PA_CONTEXT_READY:
  case PA_CONTEXT_FAILED:
  case PA_CONTEXT_TERMINATED:
    pa_threaded_mainloop_signal(this_->m_mainloop, 0);
    break;
  default:
    break;
  }
}

void pulse::set_volume(uint32_t sink_idx, float volume, bool is_playback_sink) {
  pa_threaded_mainloop_lock(m_mainloop);
  pa_cvolume cv;
  pa_volume_t pa_vol = (pa_volume_t)(volume * PA_VOLUME_NORM);
  pa_cvolume_set(&cv, 2, pa_vol);

  if (is_playback_sink) {
    pa_context_set_sink_input_volume(m_context, sink_idx, &cv, nullptr,
                                     nullptr);
  } else {
    pa_context_set_sink_volume_by_index(m_context, sink_idx, &cv, nullptr,
                                        nullptr);
  }
  pa_threaded_mainloop_unlock(m_mainloop);
}

void pulse::set_mute(uint32_t sink_idx, bool mute, bool is_playback_sink) {
  pa_threaded_mainloop_lock(m_mainloop);
  if (is_playback_sink) {
    pa_context_set_sink_input_mute(m_context, sink_idx, mute, nullptr, nullptr);
  } else {
    pa_context_set_sink_mute_by_index(m_context, sink_idx, mute, nullptr,
                                      nullptr);
  }
  pa_threaded_mainloop_unlock(m_mainloop);
}

void pulse::server_info_callback(pa_context *ctx, const pa_server_info *info,
                                 void *ud) {
  auto *s_ud = (server_info_ud *)ud;
  if (info != nullptr) {
    // std::lock_guard lock{_this->m_data_mutex};
    //_this->default_sink_name = info->default_sink_name;
    server_info i;
    i.default_output_sink_name = info->default_sink_name;
    i.name = info->server_name;
    server_event e;
    e.data = i;
    app::get()->get_event_bus().queue(e);
  }
  pa_threaded_mainloop_signal(s_ud->_this->m_mainloop, 0);
  delete s_ud;
}

void pulse::output_sink_info_callback(pa_context *ctx, const pa_sink_info *info,
                                      int eol, void *ud) {
  auto *os_ud = (output_sink_info_ud *)ud;
  if (eol <= 0 && info != nullptr) {

    std::lock_guard lock{os_ud->_this->m_data_mutex};
    output_sink sink;
    sink.index = info->index;
    sink.name = info->name;
    sink.description = info->description;
    sink.muted = info->mute;
    sink.volume = (float)pa_cvolume_avg(&info->volume) / PA_VOLUME_NORM;

    if (os_ud->event_type == sink_event_type::new_) {
      pa_sample_spec ss;
      ss.channels = 1;
      ss.format = PA_SAMPLE_U8;
      ss.rate = 44100;
      pa_buffer_attr attr;
      attr.fragsize = pa_usec_to_bytes(40 * PA_USEC_PER_MSEC, &ss);
      attr.maxlength = (uint32_t)-1;
      attr.prebuf = (uint32_t)-1;
      attr.minreq = (uint32_t)-1;
      attr.tlength = (uint32_t)-1;
      sink.meter_stream = pa_stream_new(ctx, "meter", &ss, nullptr);
      pa_stream_set_read_callback((pa_stream *)sink.meter_stream,
                                  meter_read_callback, os_ud->_this);
      pa_stream_connect_record(
          (pa_stream *)sink.meter_stream, info->monitor_source_name, &attr,
          (pa_stream_flags_t)(PA_STREAM_DONT_MOVE | PA_STREAM_PEAK_DETECT |
                              PA_STREAM_ADJUST_LATENCY));
    } else if (os_ud->event_type == sink_event_type::remove) {
      if (sink.meter_stream != nullptr) {
        pa_stream_disconnect((pa_stream *)sink.meter_stream);
        pa_stream_unref((pa_stream *)sink.meter_stream);
      }
    }

    output_sink_event e;
    e.sink = sink;
    e.type = os_ud->event_type;
    std::cout << "sending event: " << e.sink.name << "\n";
    app::get()->get_event_bus().queue(e);
    //_this->m_output_sinks[sink.index] = sink;
  } else {
    pa_threaded_mainloop_signal(os_ud->_this->m_mainloop, 0);
    delete os_ud;
  }
}

void pulse::playback_sink_info_callback(pa_context *ctx,
                                        const pa_sink_input_info *info, int eol,
                                        void *ud) {
  auto *ps_ud = (playback_sink_info_ud *)ud;
  if (eol <= 0 && info != nullptr) {

    std::lock_guard lock{ps_ud->_this->m_data_mutex};
    playback_sink sink;
    sink.index = info->index;
    sink.name = info->name;
    sink.output_sink_index = info->sink;
    sink.muted = info->mute;
    sink.volume = (float)pa_cvolume_avg(&info->volume) / PA_VOLUME_NORM;

    playback_sink_event e;
    e.sink = sink;
    e.type = ps_ud->event_type;
    app::get()->get_event_bus().queue(e);
  }
  //_this->m_playback_sinks[sink.index] = sink;

  else {
    pa_threaded_mainloop_signal(ps_ud->_this->m_mainloop, 0);
    delete ps_ud;
  }
}

void pulse::meter_read_callback(pa_stream *s, size_t len, void *ud) {
  const void *data;
  if (pa_stream_peek(s, &data, &len) < 0)
    return;
  if (data) {
    auto peak = *(const uint8_t *)data;
    float normalized = (float)std::abs((int)peak - 128) / 128.0f;

    meter_event e;
    e.data.peak = normalized;
    e.data.sink_index = pa_stream_get_device_index(s);
    std::cout << "sending meter event: " << (int)peak
              << ", sink: " << e.data.sink_index << "\n";
    app::get()->get_event_bus().queue(e);
  }
  pa_stream_drop(s);
}

void pulse::subscribe_callback(pa_context *ctx, uint32_t event_type,
                               uint32_t idx, void *ud) {
  auto *_this = (pulse *)ud;
  if ((event_type & PA_SUBSCRIPTION_EVENT_FACILITY_MASK) ==
      PA_SUBSCRIPTION_EVENT_SINK) {
    if ((event_type & PA_SUBSCRIPTION_EVENT_TYPE_MASK) ==
        PA_SUBSCRIPTION_EVENT_NEW) {
      pa_context_get_sink_info_by_index(
          ctx, idx, output_sink_info_callback,
          new output_sink_info_ud{_this, sink_event_type::new_});
    } else if ((event_type & PA_SUBSCRIPTION_EVENT_TYPE_MASK) ==
               PA_SUBSCRIPTION_EVENT_CHANGE) {
      pa_context_get_sink_info_by_index(
          ctx, idx, output_sink_info_callback,
          new output_sink_info_ud{_this, sink_event_type::update});
    } else if ((event_type & PA_SUBSCRIPTION_EVENT_TYPE_MASK) ==
               PA_SUBSCRIPTION_EVENT_REMOVE) {
      output_sink_event e;
      e.sink.index = idx;
      e.type = sink_event_type::remove;
      app::get()->get_event_bus().queue(e);
      // std::lock_guard lock{this_->m_data_mutex};
      // auto it = this_->m_output_sinks.find(idx);
      // if (it != this_->m_output_sinks.end()) {
      //   this_->m_output_sinks.erase(it);
      // } else {
      //   std::cerr
      //       << "can't remove sink, doesn't even exist.\n"; // TODO(Qais):
      //       better
      //  error flow server
      //  => ui
    }
  }
  if ((event_type & PA_SUBSCRIPTION_EVENT_FACILITY_MASK) ==
      PA_SUBSCRIPTION_EVENT_SINK_INPUT) {
    if ((event_type & PA_SUBSCRIPTION_EVENT_TYPE_MASK) ==
        PA_SUBSCRIPTION_EVENT_NEW) {
      pa_context_get_sink_input_info(
          ctx, idx, playback_sink_info_callback,
          new playback_sink_info_ud{_this, sink_event_type::new_});
    } else if ((event_type & PA_SUBSCRIPTION_EVENT_TYPE_MASK) ==
               PA_SUBSCRIPTION_EVENT_CHANGE) {
      pa_context_get_sink_input_info(
          ctx, idx, playback_sink_info_callback,
          new playback_sink_info_ud{_this, sink_event_type::update});
    } else if ((event_type & PA_SUBSCRIPTION_EVENT_TYPE_MASK) ==
               PA_SUBSCRIPTION_EVENT_REMOVE) {
      playback_sink_event e;
      e.sink.index = idx;
      e.type = sink_event_type::remove;
      app::get()->get_event_bus().queue(e);
      // std::lock_guard lock{this_->m_data_mutex};
      // auto it = this_->m_playback_sinks.find(idx);
      // if (it != this_->m_playback_sinks.end()) {
      //   this_->m_playback_sinks.erase(it);
      // } else {
      //   std::cerr
      //       << "can't remove sink, doesn't even exist.\n"; // TODO(Qais):
      //       better
      //  error flow server
      //  => ui
    }
  }
}
