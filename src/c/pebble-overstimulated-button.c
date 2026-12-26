#include <pebble.h>

// Audio constants — must match the raw PCM file format
// Expected format: 8-bit signed mono at 16kHz
#define SAMPLE_RATE 16000
#define TIMER_MS 50
#define SAMPLES_PER_CHUNK (SAMPLE_RATE * TIMER_MS / 1000) // 800
#define BYTES_PER_CHUNK (SAMPLES_PER_CHUNK * 1)           // 800

#if defined(PBL_PLATFORM_FLINT)
#define BUTTON_W 100
#define BUTTON_H 91
#define VOLUME 100
#elif defined(PBL_PLATFORM_EMERY)
#define BUTTON_W 150
#define BUTTON_H 137
#define VOLUME 80
#endif

static AppTimer *playback_timer;
static AppTimer *s_stop_timer;
static bool s_playing;

// Resource playback state
static ResHandle overstim_handle;
static size_t overstim_size;
static size_t overstim_offset;

// Sample buffer
static uint8_t s_buffer[SAMPLES_PER_CHUNK];

static Window *s_window;
static BitmapLayer *normal_layer;
static BitmapLayer *pressed_layer;

static GBitmap *button_sheet;
static GBitmap *button_normal;
static GBitmap *button_pressed;

static void im_overstimulated(int offset);
static void stop_callback(void *data);

static void swap_button_layers(bool value) {
  layer_set_hidden(bitmap_layer_get_layer(normal_layer), value);
  layer_set_hidden(bitmap_layer_get_layer(pressed_layer), !value);
}

#if defined(PBL_TOUCH)

static GRect button_hitbox = GRect(40, 45, 120, 90);

static void touch_handler(const TouchEvent *event, void *context) {
  GPoint touch_point = GPoint(event->x, event->y);
  
  switch (event->type) {
    case TouchEvent_Liftoff:
      swap_button_layers(false);
    case TouchEvent_PositionUpdate:
      break;
    case TouchEvent_Touchdown:
      if (!grect_contains_point(&button_hitbox, &touch_point)) return;
      swap_button_layers(true);
      if (s_playing) return;
      overstim_size = resource_size(overstim_handle);
      im_overstimulated(0);
      break;
  }
}

#endif

static void up_down_handler(ClickRecognizerRef recognizer, void *context) {
  swap_button_layers(true);
  if (s_stop_timer) {
    app_timer_cancel(s_stop_timer);
  }
  stop_callback(NULL);
  overstim_size = 82000;
  im_overstimulated(49000);
}

static void up_up_handler(ClickRecognizerRef recognizer, void *context) {
  swap_button_layers(false);
}

static void sel_down_handler(ClickRecognizerRef recognizer, void *context) {
  swap_button_layers(true);
  if (s_playing) return;
  overstim_size = resource_size(overstim_handle);
  im_overstimulated(0);
}

static void sel_up_handler(ClickRecognizerRef recognizer, void *context) {
  swap_button_layers(false);
}

static void down_down_handler(ClickRecognizerRef recognizer, void *context) {
  swap_button_layers(true);
  if (s_stop_timer) {
    app_timer_cancel(s_stop_timer);
  }
  stop_callback(NULL);
  overstim_size = 51000;
  im_overstimulated(21000);
}

static void down_up_handler(ClickRecognizerRef recognizer, void *context) {
  swap_button_layers(false);
}

static void prv_click_config_provider(void *context) {
  window_raw_click_subscribe(BUTTON_ID_UP, up_down_handler, up_up_handler, NULL);
  window_raw_click_subscribe(BUTTON_ID_SELECT, sel_down_handler, sel_up_handler, NULL);
  window_raw_click_subscribe(BUTTON_ID_DOWN, down_down_handler, down_up_handler, NULL);
}

static bool fill_stream(void) {
  for (;;) {
    size_t remaining = overstim_size - overstim_offset;
    if (remaining == 0) {
      return true;
    }

    size_t to_read = (remaining < BYTES_PER_CHUNK) ? remaining : BYTES_PER_CHUNK;
    resource_load_byte_range(overstim_handle, overstim_offset, s_buffer, to_read);
            
    uint32_t written = speaker_stream_write(s_buffer, to_read);
    overstim_offset += written;

    if (written < to_read) {
      return false;
    }
  }
}

static void stop_callback(void *data) {
  s_playing = false;
  speaker_stream_close();

  s_stop_timer = NULL;
  speaker_stop();
}

static void playback_callback(void *data) {
  if (!s_playing) return;

  if (fill_stream()) {
    if (!s_stop_timer) {
      s_stop_timer = app_timer_register(420, stop_callback, NULL); // moke wee everydae
    }
    playback_timer = NULL;
    return;
  }

  playback_timer = app_timer_register(TIMER_MS, playback_callback, NULL);
}

static void im_overstimulated(int offset) { 
  overstim_offset = offset;

  if (!speaker_stream_open(SpeakerPcmFormat_16kHz_8bit, VOLUME)) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Failed to stop overstimulation!!!");
    return;
  }

  s_playing = true;
  fill_stream();
  playback_timer = app_timer_register(TIMER_MS, playback_callback, NULL);
}

static void prv_window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);

  normal_layer = bitmap_layer_create(bounds);
  pressed_layer = bitmap_layer_create(bounds);

  bitmap_layer_set_compositing_mode(normal_layer, PBL_IF_COLOR_ELSE(GCompOpSet, GCompOpAssign));
  bitmap_layer_set_compositing_mode(pressed_layer, PBL_IF_COLOR_ELSE(GCompOpSet, GCompOpAssign));

  button_sheet = gbitmap_create_with_resource(PBL_IF_COLOR_ELSE(RESOURCE_ID_IMAGE_BUTTON_COLOR, 
                                                                RESOURCE_ID_IMAGE_BUTTON_BW));

  GRect frame_normal = GRect(0, 0, BUTTON_W, BUTTON_H);
  GRect frame_pressed = GRect(BUTTON_W, 0, BUTTON_W, BUTTON_H);
  button_normal = gbitmap_create_as_sub_bitmap(button_sheet, frame_normal);
  button_pressed = gbitmap_create_as_sub_bitmap(button_sheet, frame_pressed);

  bitmap_layer_set_bitmap(normal_layer, button_normal);
  bitmap_layer_set_bitmap(pressed_layer, button_pressed);
 
  swap_button_layers(false);

  layer_add_child(window_layer, bitmap_layer_get_layer(normal_layer));
  layer_add_child(window_layer, bitmap_layer_get_layer(pressed_layer));
}

static void prv_window_unload(Window *window) {
  gbitmap_destroy(button_pressed);
  gbitmap_destroy(button_normal);
  gbitmap_destroy(button_sheet);
  bitmap_layer_destroy(pressed_layer);
  bitmap_layer_destroy(normal_layer);
}

static void prv_init(void) {
  s_window = window_create();
  window_set_click_config_provider(s_window, prv_click_config_provider);

  #if defined(PBL_TOUCH)
  if (touch_service_is_enabled()) {
    touch_service_subscribe(touch_handler, NULL);
  }
  #endif

  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = prv_window_load,
    .unload = prv_window_unload,
  });

  overstim_handle = resource_get_handle(RESOURCE_ID_OVERSTIMULATED_AUDIO);
  overstim_size = resource_size(overstim_handle);
 
  if (launch_reason() == APP_LAUNCH_QUICK_LAUNCH) {
    if (s_playing) return;
    im_overstimulated(0);
  }

  const bool animated = true;
  window_stack_push(s_window, animated);
}

static void prv_deinit(void) {
  speaker_stop();
  speaker_stream_close();
  window_destroy(s_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
