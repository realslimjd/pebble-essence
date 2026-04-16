#include <pebble.h>

// --- Colors ---
#define BG_COLOR        GColorDarkGray
#define SUBFACE_COLOR   GColorDarkGray
#define ACCENT_COLOR    GColorOrange
#define HAND_COLOR      GColorWhite
#define TICK_COLOR      GColorWhite
#define NUM_COLOR       GColorWhite
#define BATTERY_FULL_COLOR GColorPastelYellow

// --- Dimensions (proportional to 260px Gabbro screen) ---
#define OUTER_TICK_OUTER_R   124
#define OUTER_TICK_SHORT_R   116
#define OUTER_NUM_R          120
#define SUBFACE_RADIUS       47
#define SUBFACE_OFFSET       46
#define MINUTE_HAND_LENGTH   99
#define MINUTE_HAND_ROOT     35
#define HOUR_HAND_LENGTH     33
#define HOUR_HAND_TAIL       6
#define HOUR_NUM_RADIUS      38

// Battery subface
#define BATT_SUBFACE_RADIUS  25
#define BATT_SUBFACE_OFFSET  66
#define BATT_BASE_ANGLE      ((300 * TRIG_MAX_ANGLE) / 360)  // 300 degrees
#define BATT_HAND_LENGTH     16
#define BATT_HAND_TAIL       4
#define BATT_GAP_DEG         14
#define BATT_SEG_DEG         (72 - BATT_GAP_DEG)

// Temperature subface
#define TEMP_SUBFACE_RADIUS  32
#define TEMP_SUBFACE_OFFSET  65
#define TEMP_BASE_ANGLE      ((67 * TRIG_MAX_ANGLE) / 360)  // 67 degrees
#define TEMP_HAND_LENGTH     22
#define TEMP_HAND_TAIL       5
#define TEMP_MIN             (-17)
#define TEMP_MAX             40
#define TEMP_ARC_START       210  // degrees, left side of gap (cold)
#define TEMP_ARC_END         150  // degrees, right side of gap (hot)
#define TEMP_ARC_SWEEP       300  // degrees of arc from cold to hot
#define TEMP_GRAD_SEGMENTS   30

// --- Globals ---
static Window *s_main_window;
static Layer *s_canvas_layer;
static int s_hour;
static int s_minute;
static GFont s_font_minutes;
static GFont s_font_hours;
static int s_battery_level;
static int s_temperature;
static bool s_has_temperature;

// Minute hand GPath (tapered, pointing up in local coords)
static GPoint s_minute_hand_points[4];
static GPathInfo s_minute_hand_info = {
    .num_points = 4,
    .points = s_minute_hand_points
};
static GPath *s_minute_hand_path = NULL;

// Hour hand GPath (tapered, pointing up in local coords)
static GPoint s_hour_hand_points[4];
static GPathInfo s_hour_hand_info = {
    .num_points = 4,
    .points = s_hour_hand_points
};
static GPath *s_hour_hand_path = NULL;

// Battery hand GPath
static GPoint s_batt_hand_points[4];
static GPathInfo s_batt_hand_info = {
    .num_points = 4,
    .points = s_batt_hand_points
};
static GPath *s_batt_hand_path = NULL;

// Temperature hand GPath
static GPoint s_temp_hand_points[4];
static GPathInfo s_temp_hand_info = {
    .num_points = 4,
    .points = s_temp_hand_points
};
static GPath *s_temp_hand_path = NULL;

// ============================================================
// Drawing: Fixed outer minute ring
// ============================================================
static void draw_outer_ring(GContext *ctx, GPoint center) {
    graphics_context_set_antialiased(ctx, true);

    for (int i = 0; i < 60; i++) {
        int32_t angle = (i * TRIG_MAX_ANGLE) / 60;
        bool is_numbered = (i % 10 == 5);   // 5, 15, 25, 35, 45, 55
        bool is_dotted = (i % 10 == 0);     // 0, 10, 20, 30, 40, 50

        GPoint mark_pos = {
            .x = center.x + (int16_t)((sin_lookup(angle) * (int32_t)OUTER_NUM_R) / TRIG_MAX_RATIO),
            .y = center.y - (int16_t)((cos_lookup(angle) * (int32_t)OUTER_NUM_R) / TRIG_MAX_RATIO)
        };

        if (is_numbered) {
            // Draw number, no tick mark
            graphics_context_set_text_color(ctx, NUM_COLOR);
            char buf[4];
            snprintf(buf, sizeof(buf), "%d", i);
            GRect text_box = GRect(mark_pos.x - 12, mark_pos.y - 10, 24, 20);
            graphics_draw_text(ctx, buf, s_font_minutes, text_box,
                               GTextOverflowModeTrailingEllipsis,
                               GTextAlignmentCenter, NULL);
        } else if (is_dotted) {
            // Draw white circle, no tick mark
            graphics_context_set_fill_color(ctx, TICK_COLOR);
            graphics_fill_circle(ctx, mark_pos, 3);
        } else {
            // Draw tick mark at the same radius as numbers/dots
            graphics_context_set_stroke_color(ctx, TICK_COLOR);
            graphics_context_set_stroke_width(ctx, 1);
            GPoint inner = {
                .x = center.x + (int16_t)((sin_lookup(angle) * (int32_t)OUTER_TICK_SHORT_R) / TRIG_MAX_RATIO),
                .y = center.y - (int16_t)((cos_lookup(angle) * (int32_t)OUTER_TICK_SHORT_R) / TRIG_MAX_RATIO)
            };
            GPoint outer = {
                .x = center.x + (int16_t)((sin_lookup(angle) * (int32_t)OUTER_TICK_OUTER_R) / TRIG_MAX_RATIO),
                .y = center.y - (int16_t)((cos_lookup(angle) * (int32_t)OUTER_TICK_OUTER_R) / TRIG_MAX_RATIO)
            };
            graphics_draw_line(ctx, inner, outer);
        }
    }
}

// ============================================================
// Drawing: Hour numbers around the subface
// ============================================================
static void draw_hour_numbers(GContext *ctx, GPoint subface_center) {
    graphics_context_set_text_color(ctx, HAND_COLOR);
    for (int h = 1; h <= 12; h++) {
        int32_t hour_angle = (h * TRIG_MAX_ANGLE) / 12;

        GPoint pos = {
            .x = subface_center.x + (int16_t)((sin_lookup(hour_angle) * (int32_t)HOUR_NUM_RADIUS) / TRIG_MAX_RATIO),
            .y = subface_center.y - (int16_t)((cos_lookup(hour_angle) * (int32_t)HOUR_NUM_RADIUS) / TRIG_MAX_RATIO)
        };

        if (h % 2 == 0) {
            // Even hours: draw number
            char buf[4];
            snprintf(buf, sizeof(buf), "%d", h);
            GRect text_box = GRect(pos.x - 12, pos.y - 11, 24, 22);
            graphics_draw_text(ctx, buf, s_font_hours, text_box,
                               GTextOverflowModeTrailingEllipsis,
                               GTextAlignmentCenter, NULL);
        } else {
            // Odd hours: draw dot
            graphics_context_set_fill_color(ctx, HAND_COLOR);
            graphics_fill_circle(ctx, pos, 2);
        }
    }
}

// ============================================================
// Drawing: Battery subface
// ============================================================
static void draw_battery_subface(GContext *ctx, GPoint batt_center) {
    // Background
    graphics_context_set_fill_color(ctx, SUBFACE_COLOR);
    graphics_fill_circle(ctx, batt_center, BATT_SUBFACE_RADIUS);

    // Ring with 5 arc segments (72 degrees each) separated by gaps
    graphics_context_set_stroke_width(ctx, 3);
    int ring_inset = 3;
    GRect batt_arc_rect = GRect(
        batt_center.x - BATT_SUBFACE_RADIUS + ring_inset,
        batt_center.y - BATT_SUBFACE_RADIUS + ring_inset,
        (BATT_SUBFACE_RADIUS - ring_inset) * 2,
        (BATT_SUBFACE_RADIUS - ring_inset) * 2
    );

    for (int i = 0; i < 5; i++) {
        bool is_full = (i == 0);
        graphics_context_set_stroke_color(ctx, is_full ? BATTERY_FULL_COLOR : TICK_COLOR);

        int32_t seg_start = DEG_TO_TRIGANGLE(i * 72 + BATT_GAP_DEG / 2);
        int32_t seg_end = DEG_TO_TRIGANGLE(i * 72 + BATT_GAP_DEG / 2 + BATT_SEG_DEG);
        graphics_draw_arc(ctx, batt_arc_rect, GOvalScaleModeFitCircle, seg_start, seg_end);
    }

    // Battery hand: 100% = 0 degrees (top), sweeps CW as battery drops
    int32_t batt_hand_angle = ((100 - s_battery_level) * TRIG_MAX_ANGLE) / 100;

    graphics_context_set_fill_color(ctx, HAND_COLOR);
    gpath_rotate_to(s_batt_hand_path, batt_hand_angle);
    gpath_move_to(s_batt_hand_path, batt_center);
    gpath_draw_filled(ctx, s_batt_hand_path);
}

// ============================================================
// Drawing: Temperature subface
// ============================================================
static void draw_temp_subface(GContext *ctx, GPoint temp_center) {
    // Background
    graphics_context_set_fill_color(ctx, SUBFACE_COLOR);
    graphics_fill_circle(ctx, temp_center, TEMP_SUBFACE_RADIUS);

    // Gradient ring with gap at 6 o'clock: blue (cold) → white → orange (hot)
    graphics_context_set_stroke_width(ctx, 3);
    int ring_inset = 3;
    GRect arc_rect = GRect(
        temp_center.x - TEMP_SUBFACE_RADIUS + ring_inset,
        temp_center.y - TEMP_SUBFACE_RADIUS + ring_inset,
        (TEMP_SUBFACE_RADIUS - ring_inset) * 2,
        (TEMP_SUBFACE_RADIUS - ring_inset) * 2
    );

    int32_t total_arc = DEG_TO_TRIGANGLE(TEMP_ARC_SWEEP);
    int32_t arc_origin = DEG_TO_TRIGANGLE(TEMP_ARC_START);

    for (int i = 0; i < TEMP_GRAD_SEGMENTS; i++) {
        // Fraction 0-1000 across the arc
        int frac = (i * 1000) / (TEMP_GRAD_SEGMENTS - 1);

        int r, g, b;
        if (frac <= 500) {
            // Blue (0,170,255) → White (255,255,255)
            int f = frac * 2;  // 0-1000
            r = (255 * f) / 1000;
            g = 170 + (85 * f) / 1000;
            b = 255;
        } else {
            // White (255,255,255) → Orange (255,170,0)
            int f = (frac - 500) * 2;  // 0-1000
            r = 255;
            g = 255 - (85 * f) / 1000;
            b = 255 - (255 * f) / 1000;
        }

        graphics_context_set_stroke_color(ctx, GColorFromRGB(r, g, b));

        int32_t seg_start = arc_origin + (total_arc * i) / TEMP_GRAD_SEGMENTS;
        int32_t seg_end = arc_origin + (total_arc * (i + 1)) / TEMP_GRAD_SEGMENTS;
        graphics_draw_arc(ctx, arc_rect, GOvalScaleModeFitCircle, seg_start, seg_end);
    }

    // Temperature hand
    if (s_has_temperature) {
        int temp_clamped = s_temperature;
        if (temp_clamped < TEMP_MIN) temp_clamped = TEMP_MIN;
        if (temp_clamped > TEMP_MAX) temp_clamped = TEMP_MAX;

        // Map temperature to angle: -17C = 210deg, 40C = 150deg (via 300deg CW arc)
        int32_t temp_deg = TEMP_ARC_START +
            ((temp_clamped - TEMP_MIN) * TEMP_ARC_SWEEP) / (TEMP_MAX - TEMP_MIN);
        int32_t temp_hand_angle = DEG_TO_TRIGANGLE(temp_deg);

        graphics_context_set_fill_color(ctx, HAND_COLOR);
        gpath_rotate_to(s_temp_hand_path, temp_hand_angle);
        gpath_move_to(s_temp_hand_path, temp_center);
        gpath_draw_filled(ctx, s_temp_hand_path);
    }
}

// ============================================================
// Drawing: Canvas update (main draw function)
// ============================================================
static void canvas_update_proc(Layer *layer, GContext *ctx) {
    GRect bounds = layer_get_bounds(layer);
    GPoint center = GPoint(bounds.size.w / 2, bounds.size.h / 2);

    // --- 1. Background ---
    graphics_context_set_fill_color(ctx, BG_COLOR);
    graphics_fill_rect(ctx, bounds, 0, GCornerNone);

    // --- 2. Fixed outer minute ring ---
    draw_outer_ring(ctx, center);

    // --- Calculate angles ---
    int32_t face_angle = (s_minute * TRIG_MAX_ANGLE) / 60;
    int32_t subface_angle = TRIG_MAX_ANGLE / 2 + face_angle;

    // --- 3. Subface center positions ---
    GPoint subface_center = {
        .x = center.x + (int16_t)((sin_lookup(subface_angle) * (int32_t)SUBFACE_OFFSET) / TRIG_MAX_RATIO),
        .y = center.y - (int16_t)((cos_lookup(subface_angle) * (int32_t)SUBFACE_OFFSET) / TRIG_MAX_RATIO)
    };

    int32_t batt_angle = BATT_BASE_ANGLE + face_angle;
    GPoint batt_center = {
        .x = center.x + (int16_t)((sin_lookup(batt_angle) * (int32_t)BATT_SUBFACE_OFFSET) / TRIG_MAX_RATIO),
        .y = center.y - (int16_t)((cos_lookup(batt_angle) * (int32_t)BATT_SUBFACE_OFFSET) / TRIG_MAX_RATIO)
    };

    int32_t temp_angle = TEMP_BASE_ANGLE + face_angle;
    GPoint temp_center = {
        .x = center.x + (int16_t)((sin_lookup(temp_angle) * (int32_t)TEMP_SUBFACE_OFFSET) / TRIG_MAX_RATIO),
        .y = center.y - (int16_t)((cos_lookup(temp_angle) * (int32_t)TEMP_SUBFACE_OFFSET) / TRIG_MAX_RATIO)
    };

    // --- 4. Minute hand (orange, on rotating disc, rounded ends) ---
    graphics_context_set_fill_color(ctx, ACCENT_COLOR);
    gpath_rotate_to(s_minute_hand_path, face_angle);
    gpath_move_to(s_minute_hand_path, center);
    gpath_draw_filled(ctx, s_minute_hand_path);
    // Rounded cap at tip
    GPoint min_tip = {
        .x = center.x + (int16_t)((sin_lookup(face_angle) * (int32_t)MINUTE_HAND_LENGTH) / TRIG_MAX_RATIO),
        .y = center.y - (int16_t)((cos_lookup(face_angle) * (int32_t)MINUTE_HAND_LENGTH) / TRIG_MAX_RATIO)
    };
    graphics_fill_circle(ctx, min_tip, 1);

    // --- 5. Hour subface ---
    graphics_context_set_fill_color(ctx, SUBFACE_COLOR);
    graphics_fill_circle(ctx, subface_center, SUBFACE_RADIUS);

    // --- 6. Hour numbers ---
    draw_hour_numbers(ctx, subface_center);

    // --- 7. Hour hand ---
    // Standard clock angle: 12 is always at top of subface
    int hour12 = s_hour % 12;
    int32_t hour_hand_angle = (hour12 * TRIG_MAX_ANGLE) / 12
        + (s_minute * TRIG_MAX_ANGLE) / (12 * 60);

    graphics_context_set_fill_color(ctx, HAND_COLOR);
    gpath_rotate_to(s_hour_hand_path, hour_hand_angle);
    gpath_move_to(s_hour_hand_path, subface_center);
    gpath_draw_filled(ctx, s_hour_hand_path);

    // --- 8. Battery subface ---
    draw_battery_subface(ctx, batt_center);

    // --- 9. Temperature subface ---
    draw_temp_subface(ctx, temp_center);
}

// ============================================================
// Time update
// ============================================================
static void update_time(void) {
    time_t temp = time(NULL);
    struct tm *tick_time = localtime(&temp);
    s_hour = tick_time->tm_hour;
    s_minute = tick_time->tm_min;
    if (s_canvas_layer) {
        layer_mark_dirty(s_canvas_layer);
    }
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
    s_hour = tick_time->tm_hour;
    s_minute = tick_time->tm_min;
    if (s_canvas_layer) {
        layer_mark_dirty(s_canvas_layer);
    }

    // Request weather update every 30 minutes
    if (tick_time->tm_min % 30 == 0) {
        DictionaryIterator *iter;
        AppMessageResult result = app_message_outbox_begin(&iter);
        if (result == APP_MSG_OK) {
            dict_write_uint8(iter, MESSAGE_KEY_REQUEST_WEATHER, 1);
            app_message_outbox_send();
        }
    }
}

// ============================================================
// Battery update
// ============================================================
static void battery_callback(BatteryChargeState state) {
    s_battery_level = state.charge_percent;
    if (s_canvas_layer) {
        layer_mark_dirty(s_canvas_layer);
    }
}

// ============================================================
// Weather (AppMessage)
// ============================================================
static void inbox_received_callback(DictionaryIterator *iterator, void *context) {
    Tuple *temp_tuple = dict_find(iterator, MESSAGE_KEY_TEMPERATURE);
    if (temp_tuple) {
        s_temperature = (int)temp_tuple->value->int32;
        s_has_temperature = true;
        if (s_canvas_layer) {
            layer_mark_dirty(s_canvas_layer);
        }
    }
}

static void inbox_dropped_callback(AppMessageResult reason, void *context) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Message dropped!");
}

static void outbox_failed_callback(DictionaryIterator *iterator, AppMessageResult reason, void *context) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Outbox send failed!");
}

static void outbox_sent_callback(DictionaryIterator *iterator, void *context) {
    APP_LOG(APP_LOG_LEVEL_INFO, "Outbox send success!");
}

// ============================================================
// Window lifecycle
// ============================================================
static void main_window_load(Window *window) {
    Layer *window_layer = window_get_root_layer(window);
    GRect bounds = layer_get_bounds(window_layer);

    // Load custom fonts
    s_font_minutes = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_LEXEND_THIN_16));
    s_font_hours = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_LEXEND_REGULAR_18));

    // Create canvas layer
    s_canvas_layer = layer_create(bounds);
    layer_set_update_proc(s_canvas_layer, canvas_update_proc);
    layer_add_child(window_layer, s_canvas_layer);

    // Initialize minute hand GPath points (tapered, rounded caps added in draw)
    s_minute_hand_points[0] = GPoint(-4, -MINUTE_HAND_ROOT);   // base left
    s_minute_hand_points[1] = GPoint(4, -MINUTE_HAND_ROOT);    // base right
    s_minute_hand_points[2] = GPoint(2, -MINUTE_HAND_LENGTH);  // tip right
    s_minute_hand_points[3] = GPoint(-2, -MINUTE_HAND_LENGTH); // tip left
    s_minute_hand_path = gpath_create(&s_minute_hand_info);

    // Initialize hour hand GPath points (tapered)
    s_hour_hand_points[0] = GPoint(-4, HOUR_HAND_TAIL);     // base left
    s_hour_hand_points[1] = GPoint(4, HOUR_HAND_TAIL);      // base right
    s_hour_hand_points[2] = GPoint(2, -HOUR_HAND_LENGTH);   // tip right
    s_hour_hand_points[3] = GPoint(-2, -HOUR_HAND_LENGTH);  // tip left
    s_hour_hand_path = gpath_create(&s_hour_hand_info);

    // Initialize battery hand GPath points (tapered, thin)
    s_batt_hand_points[0] = GPoint(-2, BATT_HAND_TAIL);     // base left
    s_batt_hand_points[1] = GPoint(2, BATT_HAND_TAIL);      // base right
    s_batt_hand_points[2] = GPoint(1, -BATT_HAND_LENGTH);   // tip right
    s_batt_hand_points[3] = GPoint(-1, -BATT_HAND_LENGTH);  // tip left
    s_batt_hand_path = gpath_create(&s_batt_hand_info);

    // Initialize temperature hand GPath points (tapered)
    s_temp_hand_points[0] = GPoint(-4, TEMP_HAND_TAIL);     // base left
    s_temp_hand_points[1] = GPoint(4, TEMP_HAND_TAIL);      // base right
    s_temp_hand_points[2] = GPoint(2, -TEMP_HAND_LENGTH);   // tip right
    s_temp_hand_points[3] = GPoint(-2, -TEMP_HAND_LENGTH);  // tip left
    s_temp_hand_path = gpath_create(&s_temp_hand_info);

    // Initial time and battery update
    s_battery_level = battery_state_service_peek().charge_percent;
    update_time();
}

static void main_window_unload(Window *window) {
    if (s_font_minutes) {
        fonts_unload_custom_font(s_font_minutes);
        s_font_minutes = NULL;
    }
    if (s_font_hours) {
        fonts_unload_custom_font(s_font_hours);
        s_font_hours = NULL;
    }
    if (s_minute_hand_path) {
        gpath_destroy(s_minute_hand_path);
        s_minute_hand_path = NULL;
    }
    if (s_hour_hand_path) {
        gpath_destroy(s_hour_hand_path);
        s_hour_hand_path = NULL;
    }
    if (s_batt_hand_path) {
        gpath_destroy(s_batt_hand_path);
        s_batt_hand_path = NULL;
    }
    if (s_temp_hand_path) {
        gpath_destroy(s_temp_hand_path);
        s_temp_hand_path = NULL;
    }
    if (s_canvas_layer) {
        layer_destroy(s_canvas_layer);
        s_canvas_layer = NULL;
    }
}

// ============================================================
// App lifecycle
// ============================================================
static void init(void) {
    s_main_window = window_create();
    window_set_background_color(s_main_window, BG_COLOR);
    window_set_window_handlers(s_main_window, (WindowHandlers) {
        .load = main_window_load,
        .unload = main_window_unload
    });
    window_stack_push(s_main_window, true);
    tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
    battery_state_service_subscribe(battery_callback);

    // AppMessage for weather - register callbacks before opening
    app_message_register_inbox_received(inbox_received_callback);
    app_message_register_inbox_dropped(inbox_dropped_callback);
    app_message_register_outbox_failed(outbox_failed_callback);
    app_message_register_outbox_sent(outbox_sent_callback);
    app_message_open(128, 128);
}

static void deinit(void) {
    tick_timer_service_unsubscribe();
    battery_state_service_unsubscribe();
    window_destroy(s_main_window);
}

int main(void) {
    init();
    app_event_loop();
    deinit();
    return 0;
}
