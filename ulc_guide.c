#include <furi.h>
#include <furi_hal_nfc.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <gui/canvas.h>
#include <input/input.h>

typedef struct {
    const char* title;
    const char* lines[5];
} UlcTopic;

typedef struct {
    FuriMessageQueue* input_queue;
    ViewPort* view_port;
    Gui* gui;
    FuriThread* nfc_thread;
    uint8_t selected;
    bool showing_topic;
    bool showing_monitor;
    volatile bool running;
    volatile bool nfc_ready;
    volatile bool field_present;
    volatile uint32_t field_on_count;
    volatile uint32_t field_off_count;
} UlcGuideApp;

static const UlcTopic topics[] = {
    {"Overview", {"13.56 MHz, ISO14443-A", "7-byte UID; 48 pages", "4 bytes/page (192 B)", "Pages 04-27: user data", "144 bytes of user space"}},
    {"Memory map", {"00-02: UID and locks", "03: OTP bytes", "04-27: user memory", "28: lock; 29: counter", "2A-2B config; 2C-2F key"}},
    {"3DES authentication", {"Mutual challenge-response", "with 2-key 3DES (16-byte", "secret). Both sides prove", "key possession; secret is", "not sent as plaintext."}},
    {"Access protection", {"AUTH0: first protected page", "AUTH1: write-only or", "read/write restriction.", "Settings control which", "pages need authentication."}},
    {"Locks and counter", {"Lock bits can make pages", "permanently read-only.", "Page 41: 16-bit counter.", "One-way: increments only;", "cannot be decremented."}},
    {"Diagnostics", {"Confirm tag type; similar", "tags have different maps.", "Check reader support and", "tag placement before", "interpreting read failures."}},
};

#define TOPIC_COUNT (sizeof(topics) / sizeof(topics[0]))
#define MENU_COUNT (TOPIC_COUNT + 1U)

static int32_t ulc_nfc_worker(void* context) {
    UlcGuideApp* app = context;

    if(furi_hal_nfc_acquire() != FuriHalNfcErrorNone) {
        app->nfc_ready = false;
        return -1;
    }

    furi_hal_nfc_low_power_mode_stop();
    furi_hal_nfc_field_detect_start();
    app->nfc_ready = true;

    bool previous = false;
    while(app->running) {
        bool present = furi_hal_nfc_field_is_present();
        if(present != previous) {
            previous = present;
            app->field_present = present;
            if(present) {
                app->field_on_count++;
            } else {
                app->field_off_count++;
            }
        }
        furi_delay_ms(50);
    }

    furi_hal_nfc_field_detect_stop();
    furi_hal_nfc_low_power_mode_start();
    furi_hal_nfc_release();
    return 0;
}

static void ulc_monitor_start(UlcGuideApp* app) {
    app->field_present = false;
    app->field_on_count = 0;
    app->field_off_count = 0;
    app->nfc_ready = false;
    app->running = true;
    app->showing_monitor = true;

    app->nfc_thread = furi_thread_alloc_ex("UlcNfcMonitor", 2048, ulc_nfc_worker, app);
    furi_thread_start(app->nfc_thread);
}

static void ulc_monitor_stop(UlcGuideApp* app) {
    if(app->nfc_thread) {
        app->running = false;
        furi_thread_join(app->nfc_thread);
        furi_thread_free(app->nfc_thread);
        app->nfc_thread = NULL;
    }
    app->showing_monitor = false;
}

static void ulc_guide_draw(Canvas* canvas, void* context) {
    UlcGuideApp* app = context;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);

    if(app->showing_monitor) {
        canvas_draw_str(canvas, 2, 10, "NFC Field Monitor");
        canvas_draw_line(canvas, 0, 13, 127, 13);
        canvas_set_font(canvas, FontSecondary);
        if(!app->nfc_ready) {
            canvas_draw_str(canvas, 2, 29, "Starting NFC hardware...");
        } else {
            canvas_draw_str(canvas, 2, 25, app->field_present ? "Reader field: DETECTED" : "Reader field: absent");
            char line[24];
            snprintf(line, sizeof(line), "Field ON: %lu", (unsigned long)app->field_on_count);
            canvas_draw_str(canvas, 2, 39, line);
            snprintf(line, sizeof(line), "Field OFF: %lu", (unsigned long)app->field_off_count);
            canvas_draw_str(canvas, 2, 49, line);
            canvas_draw_str(canvas, 2, 61, "Back to stop");
        }
    } else if(app->showing_topic) {
        const UlcTopic* topic = &topics[app->selected];
        canvas_draw_str(canvas, 2, 10, topic->title);
        canvas_draw_line(canvas, 0, 13, 127, 13);
        canvas_set_font(canvas, FontSecondary);
        for(uint8_t i = 0; i < 5; i++) {
            canvas_draw_str(canvas, 2, (uint8_t)(25 + (i * 8)), topic->lines[i]);
        }
    } else {
        canvas_draw_str(canvas, 2, 10, "UL-C Guide");
        canvas_draw_line(canvas, 0, 13, 127, 13);
        canvas_set_font(canvas, FontSecondary);

        uint8_t first = 0;
        if(app->selected > 4) first = app->selected - 4;

        for(uint8_t row = 0; row < 5; row++) {
            uint8_t index = first + row;
            if(index >= MENU_COUNT) break;

            uint8_t y = (uint8_t)(22 + (row * 9));
            if(index == app->selected) {
                canvas_draw_box(canvas, 0, (uint8_t)(y - 8), 127, 10);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(canvas, 4, y, index == TOPIC_COUNT ? "NFC Field Monitor" : topics[index].title);
            canvas_set_color(canvas, ColorBlack);
        }
    }
}

static void ulc_guide_input(InputEvent* event, void* context) {
    UlcGuideApp* app = context;
    if(event->type != InputTypeShort) return;

    if(event->key == InputKeyUp || event->key == InputKeyDown ||
       event->key == InputKeyOk || event->key == InputKeyBack) {
        furi_message_queue_put(app->input_queue, event, 0);
    }
}

int32_t ulc_guide_app(void* p) {
    UNUSED(p);
    UlcGuideApp* app = malloc(sizeof(UlcGuideApp));
    furi_check(app);

    app->input_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->view_port = view_port_alloc();
    app->gui = furi_record_open(RECORD_GUI);
    app->nfc_thread = NULL;
    app->selected = 0;
    app->showing_topic = false;
    app->showing_monitor = false;
    app->running = false;
    app->nfc_ready = false;
    app->field_present = false;
    app->field_on_count = 0;
    app->field_off_count = 0;

    view_port_draw_callback_set(app->view_port, ulc_guide_draw, app);
    view_port_input_callback_set(app->view_port, ulc_guide_input, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    while(true) {
        FuriStatus status = furi_message_queue_get(
            app->input_queue, &event, app->showing_monitor ? 100 : FuriWaitForever);
        if(status != FuriStatusOk) {
            if(app->showing_monitor) view_port_update(app->view_port);
            continue;
        }

        if(app->showing_monitor) {
            if(event.key == InputKeyBack) ulc_monitor_stop(app);
        } else if(event.key == InputKeyUp) {
            if(!app->showing_topic && app->selected > 0) app->selected--;
        } else if(event.key == InputKeyDown) {
            if(!app->showing_topic && app->selected < (uint8_t)(MENU_COUNT - 1U)) app->selected++;
        } else if(event.key == InputKeyOk) {
            if(!app->showing_topic && app->selected == (uint8_t)TOPIC_COUNT) {
                ulc_monitor_start(app);
            } else if(!app->showing_topic) {
                app->showing_topic = true;
            }
        } else if(event.key == InputKeyBack) {
            if(app->showing_topic) {
                app->showing_topic = false;
            } else {
                break;
            }
        }
        view_port_update(app->view_port);
    }

    ulc_monitor_stop(app);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(app->input_queue);
    free(app);
    return 0;
}
