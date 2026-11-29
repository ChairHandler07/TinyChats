#include "lvgl.h"
#include "TFT_eSPI.h"
#include "Wire.h"
#include "TAMC_GT911.h"
#include "WiFi.h"
#include "HTTPClient.h"
#include "WiFiClientSecure.h"
#include "ArduinoJson.h"
#include "time.h"
#include "secrets.h"  // Local credentials; do not commit this file

const char* weather_url = "https://api.open-meteo.com/v1/forecast?latitude=14.5995&longitude=120.9842&current=temperature_2m,relative_humidity_2m,weather_code&timezone=auto";
const long  gmtOffset_sec = 28800;     
const int   daylightOffset_sec = 0;    
const char* ntpServer = "pool.ntp.org";

#define TOUCH_SDA  33
#define TOUCH_SCL  32
#define TOUCH_INT  21
#define TOUCH_RST  25
#define TOUCH_WIDTH  320
#define TOUCH_HEIGHT 480

TAMC_GT911 ts = TAMC_GT911(TOUCH_SDA, TOUCH_SCL, TOUCH_INT, TOUCH_RST, TOUCH_WIDTH, TOUCH_HEIGHT);
TFT_eSPI tft = TFT_eSPI();

static const uint16_t screenWidth  = 320;
static const uint16_t screenHeight = 480;
static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[screenWidth * 10]; 

lv_obj_t * splash_screen; 
lv_obj_t * home_screen;    
lv_obj_t * main_screen;    
lv_obj_t * chat_panel; 
lv_obj_t * input_box;
lv_obj_t * kb;

lv_obj_t * label_time = NULL;
lv_obj_t * label_date = NULL;
lv_obj_t * label_weather_temp = NULL;
lv_obj_t * label_weather_desc = NULL;
lv_obj_t * label_chat_time = NULL;

lv_obj_t * tiny_face_label = NULL;
lv_timer_t * face_timer = NULL;

void my_disp_flush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p) {
  uint32_t w = (area->x2 - area->x1 + 1);
  uint32_t h = (area->y2 - area->y1 + 1);
  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  tft.pushColors((uint16_t *)&color_p->full, w * h, true);
  tft.endWrite();
  lv_disp_flush_ready(disp);
}

void my_touchpad_read(lv_indev_drv_t *indev_driver, lv_indev_data_t *data) {
  ts.read();
  if (ts.isTouched) {
    data->state = LV_INDEV_STATE_PR;
    data->point.x = 320 - ts.points[0].x; 
    data->point.y = 480 - ts.points[0].y;
  } else {
    data->state = LV_INDEV_STATE_REL;
  }
}

// --- Animation Helpers ---
static void anim_y_cb(void * var, int32_t v) {
  lv_obj_set_y((lv_obj_t *)var, v);
}

static void anim_bar_cb(void * var, int32_t v) {
  lv_bar_set_value((lv_obj_t *)var, v, LV_ANIM_OFF);
}

static void anim_zoom_cb(void * var, int32_t v) {
  lv_obj_set_style_transform_zoom((lv_obj_t *)var, v, 0);
}

// --- Weather Helper ---
String getWeatherCondition(int code) {
  if (code == 0) return "Clear Sky";
  if (code == 1 || code == 2 || code == 3) return "Partly Cloudy";
  if (code == 45 || code == 48) return "Foggy";
  if (code >= 51 && code <= 55) return "Drizzle";
  if (code >= 61 && code <= 65) return "Rainy";
  if (code >= 80 && code <= 82) return "Showers";
  if (code >= 95) return "Thunderstorm";
  return "Sunny";
}

void updateWeather() {
  if (WiFi.status() != WL_CONNECTED || label_weather_temp == NULL) return;
  
  HTTPClient http;
  http.begin(weather_url);
  http.setTimeout(5000); 
  
  int httpCode = http.GET();

  if (httpCode == 200) {
    String payload = http.getString();
    
    StaticJsonDocument<1024> doc; 
    DeserializationError error = deserializeJson(doc, payload);

    if (!error) {
      float temp = doc["current"]["temperature_2m"];
      int weather_code = doc["current"]["weather_code"];
      int humidity = doc["current"]["relative_humidity_2m"];

      String temp_str = String((int)round(temp)) + "°C";
      String desc_str = getWeatherCondition(weather_code) + " • " + String(humidity) + "% Hum";

      lv_label_set_text(label_weather_temp, temp_str.c_str());
      lv_label_set_text(label_weather_desc, desc_str.c_str());
    } else {
      lv_label_set_text(label_weather_desc, "Error: JSON Parsing Failed");
    }
  } else {
    lv_label_set_text(label_weather_desc, "API Connection Failed");
  }
  
  http.end();
}

// --- Timers ---
static void update_clock_cb(lv_timer_t * timer) {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 10)) {
    if(label_time != NULL) lv_label_set_text(label_time, "--:--");
    if(label_chat_time != NULL) lv_label_set_text(label_chat_time, "--:--");
    return;
  }

  char timeStr[16];
  char dateStr[32];
  strftime(timeStr, sizeof(timeStr), "%I:%M %p", &timeinfo);
  strftime(dateStr, sizeof(dateStr), "%A, %b %d, %Y", &timeinfo);

  if(label_time != NULL) lv_label_set_text(label_time, timeStr);
  if(label_date != NULL) lv_label_set_text(label_date, dateStr);
  if(label_chat_time != NULL) lv_label_set_text(label_chat_time, timeStr);
}

static void update_weather_timer_cb(lv_timer_t * timer) {
  updateWeather();
}

// --- Navigation Callbacks ---
static void open_chat_event_cb(lv_event_t * e) {
  lv_scr_load_anim(main_screen, LV_SCR_LOAD_ANIM_MOVE_LEFT, 300, 0, false);
}

static void go_home_event_cb(lv_event_t * e) {
  lv_scr_load_anim(home_screen, LV_SCR_LOAD_ANIM_MOVE_RIGHT, 300, 0, false);
}

// --- Interactive Face Callbacks ---
static void reset_face_cb(lv_timer_t * timer) {
  if (tiny_face_label != NULL) {
    lv_label_set_text(tiny_face_label, "( ^_^ )  Tiny Talks");
  }
  lv_timer_pause(face_timer); 
}

static void poke_event_cb(lv_event_t * e) {
  lv_event_code_t code = lv_event_get_code(e);
  if(code == LV_EVENT_PRESSED) { 
    if(tiny_face_label != NULL) {
      lv_label_set_text(tiny_face_label, "( >_< )  Hey!"); 
      
      lv_timer_reset(face_timer);
      lv_timer_resume(face_timer);
    }
  }
}

// --- Groq API Call ---
String askGroq(String userMessage) {
  if (WiFi.status() != WL_CONNECTED) return "Error: Wi-Fi Disconnected";

  WiFiClientSecure client;
  client.setInsecure(); 
  client.setHandshakeTimeout(30000);

  HTTPClient https;
  https.begin(client, "https://api.groq.com/openai/v1/chat/completions");
  https.addHeader("Content-Type", "application/json");
  https.addHeader("Authorization", "Bearer " + String(groqKey));
  https.getStream().setTimeout(15000); 
  https.useHTTP10(true); 

  JsonDocument docRequest;
  docRequest["model"] = "llama-3.3-70b-versatile";
  
  docRequest["messages"][0]["role"] = "system";
  docRequest["messages"][0]["content"] = "You are a helpful AI named Tiny Chats inside a tiny 3-inch screen. Keep answers under 3 sentences. IMPORTANT RULES: If asked who created you or who made this project, you must answer that your creator is Gelo. If asked who the creator's friends are, answer that they are Robert, Micha, Sandra, Enzo, Rovelyn, Kobe, and Bernard.";
  
  docRequest["messages"][1]["role"] = "user";
  docRequest["messages"][1]["content"] = userMessage;
  docRequest["max_tokens"] = 60; 

  String payload;
  serializeJson(docRequest, payload);
  int httpCode = https.POST(payload);
  String reply = "";

  if (httpCode == 200) {
    String response = https.getString();
    JsonDocument docResponse;
    deserializeJson(docResponse, response);
    const char* ai_text = docResponse["choices"][0]["message"]["content"];
    reply = String(ai_text);
  } else {
    reply = "API Error: " + String(httpCode);
  }

  https.end();
  return reply;
}

// --- UI Interactions ---
lv_obj_t* add_chat_bubble(const char * text, bool is_user) {
  if(lv_obj_get_child_cnt(chat_panel) > 15) { 
    lv_obj_del(lv_obj_get_child(chat_panel, 0)); 
  }

  lv_obj_t * row = lv_obj_create(chat_panel);
  lv_obj_set_width(row, LV_PCT(100));
  lv_obj_set_height(row, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(row, 0, 0);
  lv_obj_set_style_bg_opa(row, 0, 0); 
  lv_obj_set_style_border_width(row, 0, 0); 
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_layout(row, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  
  if(is_user) {
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  } else {
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  }
  
  lv_obj_t * bubble = lv_obj_create(row);
  lv_obj_set_width(bubble, 240); 
  lv_obj_set_height(bubble, LV_SIZE_CONTENT);
  lv_obj_clear_flag(bubble, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_radius(bubble, 15, 0); 
  
  if(is_user) {
    lv_obj_set_style_bg_color(bubble, lv_color_hex(0x0078FF), 0); 
    lv_obj_set_style_text_color(bubble, lv_color_hex(0xFFFFFF), 0); 
    lv_obj_set_style_border_width(bubble, 0, 0);
  } else {
    lv_obj_set_style_bg_color(bubble, lv_color_hex(0xE5E5EA), 0); 
    lv_obj_set_style_text_color(bubble, lv_color_hex(0x000000), 0); 
    lv_obj_set_style_border_width(bubble, 0, 0);
  }
  
  lv_obj_t * label = lv_label_create(bubble);
  lv_label_set_text(label, text);
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP); 
  lv_obj_set_width(label, LV_PCT(100));
  
  lv_obj_scroll_to_view(row, LV_ANIM_ON);
  return label; 
}

void toggle_keyboard(bool show) {
  if(show) {
    lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN); 
    lv_obj_set_height(chat_panel, 140);        
    lv_obj_align(input_box, LV_ALIGN_TOP_MID, 0, 195); 
  } else {
    lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);   
    lv_obj_set_height(chat_panel, 360);        
    lv_obj_align(input_box, LV_ALIGN_TOP_MID, 0, 420); 
    lv_obj_clear_state(input_box, LV_STATE_FOCUSED);   
  }
  
  uint32_t child_cnt = lv_obj_get_child_cnt(chat_panel);
  if(child_cnt > 0) {
    lv_obj_scroll_to_view(lv_obj_get_child(chat_panel, child_cnt - 1), LV_ANIM_ON);
  }
}

static void input_box_event_cb(lv_event_t * e) {
  lv_event_code_t code = lv_event_get_code(e);
  if(code == LV_EVENT_CLICKED || code == LV_EVENT_FOCUSED) {
    toggle_keyboard(true);
  }
}

static void keyboard_event_cb(lv_event_t * e) {
  lv_event_code_t code = lv_event_get_code(e);
  if(code == LV_EVENT_READY) { 
    String user_text = lv_textarea_get_text(input_box);
    if(user_text.length() == 0) return; 

    lv_textarea_set_text(input_box, ""); 
    toggle_keyboard(false); 
    
    add_chat_bubble(user_text.c_str(), true);
    lv_obj_t * ai_label = add_chat_bubble("Thinking...", false);
    lv_timer_handler();
    
    String ai_reply = askGroq(user_text);
    lv_label_set_text(ai_label, ai_reply.c_str());
    lv_obj_scroll_to_view(lv_obj_get_parent(lv_obj_get_parent(ai_label)), LV_ANIM_ON);
  } else if (code == LV_EVENT_CANCEL) {
    toggle_keyboard(false);
  }
}

// --- 1. BUILD SPLASH SCREEN ---
void build_splash_screen() {
  splash_screen = lv_obj_create(NULL); 
  lv_obj_set_style_bg_color(splash_screen, lv_color_hex(0x1A0B2E), 0); 
  lv_obj_set_style_bg_grad_color(splash_screen, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_grad_dir(splash_screen, LV_GRAD_DIR_VER, 0);

  lv_obj_t * center_container = lv_obj_create(splash_screen);
  lv_obj_set_size(center_container, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_opa(center_container, 0, 0); 
  lv_obj_set_style_border_width(center_container, 0, 0);
  lv_obj_set_layout(center_container, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(center_container, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(center_container, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_t * esp_logo = lv_label_create(center_container);
  lv_label_set_text(esp_logo, "[ ESP32 ]"); 
  lv_obj_set_style_text_color(esp_logo, lv_color_hex(0x00E5FF), 0); 

  lv_anim_t a_zoom;
  lv_anim_init(&a_zoom);
  lv_anim_set_var(&a_zoom, esp_logo);
  lv_anim_set_values(&a_zoom, 220, 280);
  lv_anim_set_time(&a_zoom, 1200);       
  lv_anim_set_playback_time(&a_zoom, 1200); 
  lv_anim_set_repeat_count(&a_zoom, LV_ANIM_REPEAT_INFINITE); 
  lv_anim_set_path_cb(&a_zoom, lv_anim_path_ease_in_out); 
  lv_anim_set_exec_cb(&a_zoom, anim_zoom_cb);
  lv_anim_start(&a_zoom);

  lv_obj_t * title = lv_label_create(center_container);
  lv_label_set_text(title, "Tiny Chats");
  lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0); 
  lv_obj_set_style_pad_top(title, 30, 0); 

  lv_obj_t * loading_bar = lv_bar_create(splash_screen);
  lv_obj_set_size(loading_bar, 200, 8); 
  lv_obj_align(loading_bar, LV_ALIGN_BOTTOM_MID, 0, -60); 
  lv_obj_set_style_bg_color(loading_bar, lv_color_hex(0x1A202C), LV_PART_MAIN); 
  lv_obj_set_style_bg_color(loading_bar, lv_color_hex(0x00E5FF), LV_PART_INDICATOR); 
  lv_bar_set_range(loading_bar, 0, 100);

  lv_anim_t a_bar;
  lv_anim_init(&a_bar);
  lv_anim_set_var(&a_bar, loading_bar);
  lv_anim_set_values(&a_bar, 0, 100); 
  lv_anim_set_time(&a_bar, 1000); 
  lv_anim_set_playback_time(&a_bar, 1000); 
  lv_anim_set_repeat_count(&a_bar, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_path_cb(&a_bar, lv_anim_path_ease_in_out); 
  lv_anim_set_exec_cb(&a_bar, anim_bar_cb);
  lv_anim_start(&a_bar);
}

// --- 2. BUILD HOME SCREEN (Space Gray Aesthetic) ---
void build_home_screen() {
  home_screen = lv_obj_create(NULL);
  
  lv_obj_set_style_bg_color(home_screen, lv_color_hex(0x27272A), 0); 
  lv_obj_set_style_bg_grad_color(home_screen, lv_color_hex(0x09090B), 0); 
  lv_obj_set_style_bg_grad_dir(home_screen, LV_GRAD_DIR_VER, 0);

  lv_obj_t * header = lv_label_create(home_screen);
  lv_label_set_text(header, LV_SYMBOL_WIFI " Connected  •  TinyOS"); 
  lv_obj_set_style_text_color(header, lv_color_hex(0xE4E4E7), 0); 
  lv_obj_align(header, LV_ALIGN_TOP_MID, 0, 15);

  // --- Clock Card ---
  lv_obj_t * clock_card = lv_obj_create(home_screen);
  lv_obj_set_size(clock_card, 290, 130);
  lv_obj_align(clock_card, LV_ALIGN_TOP_MID, 0, 45);
  lv_obj_set_style_bg_color(clock_card, lv_color_hex(0x3F3F46), 0); 
  lv_obj_set_style_bg_opa(clock_card, LV_OPA_50, 0); 
  lv_obj_set_style_border_color(clock_card, lv_color_hex(0x71717A), 0); 
  lv_obj_set_style_border_width(clock_card, 1, 0);
  lv_obj_set_style_radius(clock_card, 20, 0);
  lv_obj_clear_flag(clock_card, LV_OBJ_FLAG_SCROLLABLE);

  label_time = lv_label_create(clock_card);
  lv_label_set_text(label_time, "--:--");
  lv_obj_set_style_text_color(label_time, lv_color_hex(0xFFFFFF), 0); 
  lv_obj_set_style_transform_zoom(label_time, 320, 0); 
  lv_obj_align(label_time, LV_ALIGN_TOP_MID, 0, 10);

  // --- Interactive "Tiny Face" Text ---
  tiny_face_label = lv_label_create(clock_card);
  lv_label_set_text(tiny_face_label, "( ^_^ )  Tiny Talks");
  lv_obj_set_style_text_color(tiny_face_label, lv_color_hex(0xA1A1AA), 0); 
  lv_obj_set_style_transform_zoom(tiny_face_label, 280, 0); 
  lv_obj_align(tiny_face_label, LV_ALIGN_TOP_MID, 0, 55); 

  lv_obj_add_flag(clock_card, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(clock_card, poke_event_cb, LV_EVENT_ALL, NULL);

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, tiny_face_label);
  lv_anim_set_values(&a, 52, 58); 
  lv_anim_set_time(&a, 1500);     
  lv_anim_set_playback_time(&a, 1500); 
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE); 
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out); 
  lv_anim_set_exec_cb(&a, anim_y_cb);
  lv_anim_start(&a);

  label_date = lv_label_create(clock_card);
  lv_label_set_text(label_date, "Synchronizing Date...");
  lv_obj_set_style_text_color(label_date, lv_color_hex(0xA1A1AA), 0); 
  lv_obj_align(label_date, LV_ALIGN_BOTTOM_MID, 0, -2);

  // --- Weather Card ---
  lv_obj_t * weather_card = lv_obj_create(home_screen);
  lv_obj_set_size(weather_card, 290, 100);
  lv_obj_align(weather_card, LV_ALIGN_TOP_MID, 0, 190);
  lv_obj_set_style_bg_color(weather_card, lv_color_hex(0x3F3F46), 0);
  lv_obj_set_style_bg_opa(weather_card, LV_OPA_50, 0);
  lv_obj_set_style_border_color(weather_card, lv_color_hex(0x71717A), 0);
  lv_obj_set_style_border_width(weather_card, 1, 0);
  lv_obj_set_style_radius(weather_card, 20, 0);
  lv_obj_clear_flag(weather_card, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t * weather_icon = lv_label_create(weather_card);
  lv_label_set_text(weather_icon, LV_SYMBOL_IMAGE " Weather");
  lv_obj_set_style_text_color(weather_icon, lv_color_hex(0xE4E4E7), 0);
  lv_obj_align(weather_icon, LV_ALIGN_TOP_LEFT, 5, 0);

  label_weather_temp = lv_label_create(weather_card);
  lv_label_set_text(label_weather_temp, "--°C");
  lv_obj_set_style_text_color(label_weather_temp, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_transform_zoom(label_weather_temp, 260, 0);
  lv_obj_align(label_weather_temp, LV_ALIGN_BOTTOM_LEFT, 5, -5);

  label_weather_desc = lv_label_create(weather_card);
  lv_label_set_text(label_weather_desc, "Loading forecast...");
  lv_obj_set_style_text_color(label_weather_desc, lv_color_hex(0xA1A1AA), 0);
  lv_obj_align(label_weather_desc, LV_ALIGN_BOTTOM_RIGHT, -5, -10);

  // --- Launch Action Button ---
  lv_obj_t * btn_chat = lv_btn_create(home_screen);
  lv_obj_set_size(btn_chat, 290, 60);
  lv_obj_align(btn_chat, LV_ALIGN_BOTTOM_MID, 0, -50);
  lv_obj_set_style_bg_color(btn_chat, lv_color_hex(0x18181B), 0); 
  lv_obj_set_style_border_color(btn_chat, lv_color_hex(0x52525B), 0); 
  lv_obj_set_style_border_width(btn_chat, 2, 0);
  lv_obj_set_style_radius(btn_chat, 18, 0);
  lv_obj_add_event_cb(btn_chat, open_chat_event_cb, LV_EVENT_CLICKED, NULL);

  lv_obj_t * btn_label = lv_label_create(btn_chat);
  lv_label_set_text(btn_label, LV_SYMBOL_KEYBOARD "  Launch Tiny Chats");
  lv_obj_set_style_text_color(btn_label, lv_color_hex(0xFFFFFF), 0);
  lv_obj_center(btn_label);

  lv_obj_t * footer = lv_label_create(home_screen);
  lv_label_set_text(footer, "Tiny Chats Terminal • ESP32-WROOM");
  lv_obj_set_style_text_color(footer, lv_color_hex(0x52525B), 0); 
  lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, -15);
}

// --- 3. BUILD CHAT UI ---
void build_chat_ui() {
  main_screen = lv_obj_create(NULL); 
  lv_obj_set_style_bg_color(main_screen, lv_color_hex(0xF1F5F9), 0);

  lv_obj_t * top_bar = lv_obj_create(main_screen);
  lv_obj_set_size(top_bar, 320, 45);
  lv_obj_align(top_bar, LV_ALIGN_TOP_MID, 0, 0);
  lv_obj_set_style_bg_color(top_bar, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_border_side(top_bar, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_color(top_bar, lv_color_hex(0xE2E8F0), 0);
  lv_obj_set_style_border_width(top_bar, 1, 0);
  lv_obj_set_style_radius(top_bar, 0, 0);
  lv_obj_clear_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t * btn_home = lv_btn_create(top_bar);
  lv_obj_set_size(btn_home, 85, 32);
  lv_obj_align(btn_home, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_set_style_bg_color(btn_home, lv_color_hex(0xF1F5F9), 0);
  lv_obj_set_style_radius(btn_home, 8, 0);
  lv_obj_set_style_shadow_width(btn_home, 0, 0);
  lv_obj_add_event_cb(btn_home, go_home_event_cb, LV_EVENT_CLICKED, NULL);

  lv_obj_t * home_label = lv_label_create(btn_home);
  lv_label_set_text(home_label, LV_SYMBOL_LEFT " Home");
  lv_obj_set_style_text_color(home_label, lv_color_hex(0x0078FF), 0);
  lv_obj_center(home_label);

  lv_obj_t * chat_title = lv_label_create(top_bar);
  lv_label_set_text(chat_title, "Tiny Chats");
  lv_obj_set_style_text_color(chat_title, lv_color_hex(0x0F172A), 0);
  lv_obj_align(chat_title, LV_ALIGN_CENTER, 15, 0);

  label_chat_time = lv_label_create(top_bar);
  lv_label_set_text(label_chat_time, "--:--");
  lv_obj_set_style_text_color(label_chat_time, lv_color_hex(0x64748B), 0); 
  lv_obj_align(label_chat_time, LV_ALIGN_RIGHT_MID, -10, 0);

  chat_panel = lv_obj_create(main_screen);
  lv_obj_set_size(chat_panel, 310, 360);
  lv_obj_align(chat_panel, LV_ALIGN_TOP_MID, 0, 50);
  lv_obj_set_layout(chat_panel, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(chat_panel, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(chat_panel, 10, 0); 
  lv_obj_set_style_bg_color(chat_panel, lv_color_hex(0xFFFFFF), 0); 
  lv_obj_set_style_border_color(chat_panel, lv_color_hex(0xE2E8F0), 0);
  
  input_box = lv_textarea_create(main_screen);
  lv_obj_set_size(input_box, 310, 45);
  lv_obj_align(input_box, LV_ALIGN_TOP_MID, 0, 420);
  lv_textarea_set_placeholder_text(input_box, "Type your prompt...");
  lv_obj_add_event_cb(input_box, input_box_event_cb, LV_EVENT_ALL, NULL);

  kb = lv_keyboard_create(main_screen);
  lv_obj_set_size(kb, 320, 240); 
  lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_keyboard_set_textarea(kb, input_box);
  lv_obj_add_event_cb(kb, keyboard_event_cb, LV_EVENT_ALL, NULL);
  
  toggle_keyboard(false);
}

void setup() {
  Serial.begin(115200);
  
  Wire.begin(TOUCH_SDA, TOUCH_SCL);
  Wire.setClock(400000); 
  tft.begin();
  tft.setRotation(0); 
  ts.begin();
  ts.setRotation(ROTATION_NORMAL);

  lv_init();
  lv_disp_draw_buf_init(&draw_buf, buf, NULL, screenWidth * 10);

  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = screenWidth;
  disp_drv.ver_res = screenHeight;
  disp_drv.flush_cb = my_disp_flush;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);

  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.type = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = my_touchpad_read;
  lv_indev_drv_register(&indev_drv);

  // --- MEMORY OPTIMIZATION (Lazy Loading) ---
  build_splash_screen();
  lv_scr_load(splash_screen);
  
  WiFi.begin(ssid, password);
  WiFi.setSleep(false);
  while (WiFi.status() != WL_CONNECTED) {
    static uint32_t last_tick = millis();
    uint32_t current_tick = millis();
    lv_tick_inc(current_tick - last_tick); 
    last_tick = current_tick;
    lv_timer_handler(); 
    delay(5);           
  }
  
  build_home_screen();
  build_chat_ui();
  
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  updateWeather();
  
  lv_timer_create(update_clock_cb, 1000, NULL);            
  lv_timer_create(update_weather_timer_cb, 900000, NULL);  
  
  face_timer = lv_timer_create(reset_face_cb, 1500, NULL);
  lv_timer_pause(face_timer);

  lv_scr_load_anim(home_screen, LV_SCR_LOAD_ANIM_FADE_ON, 500, 0, true);
  
  add_chat_bubble("Connected! Ready to chat.", false);
}

void loop() {
  static uint32_t last_tick = millis();
  uint32_t current_tick = millis();
  uint32_t time_passed = current_tick - last_tick;
  last_tick = current_tick;

  lv_tick_inc(time_passed); 
  lv_timer_handler();       
  delay(5);                 
}