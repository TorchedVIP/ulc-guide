#include <furi.h>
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
    uint8_t selected;
    bool showing_topic;
    bool running;
} UlcGuideApp;

static const UlcTopic topics[] = {
    {
        "Overview",
        {
            "13.56 MHz, ISO14443-A",
            "7-byte UID; 48 pages",
            "4 bytes/page (192 B)",
            "Pages 04-27: user data",
            "144 bytes of user space"
        }
    },
    {
        "Memory map",
        {
            "00-02: UID and locks",
            "03: OTP bytes",
            "04-27: user memory",
            "28: lock; 29: counter",
            "2A-2B config; 2C-2F key"
        }
    },
    {
        "3DES authentication",
        {
            "Mutual challenge-response",
            "with 2-key 3DES (16-byte",
            "secret). Both sides prove",
            "key possession; secret is",
            "not sent as plaintext."
        }
    },
    {
        "Access protection",
        {
            "AUTH0: first protected page",
            "AUTH1: write-only or",
            "read/write restriction.",
            "Settings control which",
            "pages need authentication."
        }
    },
    {
        "Locks and counter",
        {
            "Lock bits can make pages",
            "permanently read-only.",
            "Page 41: 16-bit counter.",
            "One-way: increments only;",
            "cannot be decremented."
        }
    },
    {
        "Diagnostics",
        {
            "Confirm tag type; similar",
            "tags have different maps.",
            "Check reader support and",
            "tag placement before",
            "interpreting read failures."
        }
    },
};

#define TOPIC_COUNT (sizeof(topics) / sizeof(topics[0]))

static void ulc_guide_draw(Canvas* canvas, void* context) {
    UlcGuideApp* app = context;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);

    if(app->showing_topic) {
        const UlcTopic* topic = &topics[app->selected];
        canvas_draw_str(canvas, 2, 10, topic->title);
        canvas_draw_line(canvas, 0, 13, 127, 13);

        canvas_set_font(canvas, FontSecondary);
        for(uint8_t i = 0; i < 5; i++) {
            canvas_draw_str(canvas, 2, (uint8_t)(25 + (i * 8)), topic->lines[i]);
        }
        canvas_draw_str(canvas, 2, 63, "BACK: menu");
    } else {
        canvas_draw_str(canvas, 2, 10, "UL-C Guide");
        canvas_draw_line(canvas, 0, 13, 127, 13);

        canvas_set_font(canvas, FontSecondary);
        uint8_t first = 0;
        if(app->selected > 3) first = app->selected - 3;

        for(uint8_t row = 0; row < 4; row++) {
            uint8_t index = first + row;
            if(index >= TOPIC_COUNT) break;

            uint8_t y = (uint8_t)(25 + (row * 10));
            if(index == app->selected) {
                canvas_draw_box(canvas, 0, (uint8_t)(y - 8), 127, 10);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(canvas, 4, y, topics[index].title);
            canvas_set_color(canvas, ColorBlack);
        }
        canvas_draw_str(canvas, 2, 63, "OK: open  BACK: exit");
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
    app->selected = 0;
    app->showing_topic = false;
    app->running = true;

    view_port_draw_callback_set(app->view_port, ulc_guide_draw, app);
    view_port_input_callback_set(app->view_port, ulc_guide_input, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    while(app->running) {
        if(furi_message_queue_get(app->input_queue, &event, FuriWaitForever) != FuriStatusOk) {
            continue;
        }

        switch(event.key) {
        case InputKeyUp:
            if(!app->showing_topic && app->selected > 0) app->selected--;
            break;
        case InputKeyDown:
            if(!app->showing_topic && app->selected < (uint8_t)(TOPIC_COUNT - 1U)) app->selected++;
            break;
        case InputKeyOk:
            if(!app->showing_topic) app->showing_topic = true;
            break;
        case InputKeyBack:
            if(app->showing_topic) {
                app->showing_topic = false;
            } else {
                app->running = false;
            }
            break;
        default:
            break;
        }

        view_port_update(app->view_port);
    }

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(app->input_queue);
    free(app);

    return 0;
}
