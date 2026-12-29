#include <furi.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <gui/canvas.h>
#include <input/input.h>

typedef struct {
    FuriMessageQueue* input_queue;
    ViewPort* view_port;
    Gui* gui;
} UlcGuideApp;

static void ulc_guide_draw(Canvas* canvas, void* context) {
    UNUSED(context);

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 12, "UL-C Guide");

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 4, 27, "MIFARE Ultralight C");
    canvas_draw_str(canvas, 4, 40, "Reference / diagnostics");
    canvas_draw_str(canvas, 4, 54, "Uses 3DES authentication.");
    canvas_draw_str(canvas, 4, 67, "Protected data needs its");
    canvas_draw_str(canvas, 4, 78, "authorized key.");
    canvas_draw_str(canvas, 4, 94, "No key recovery or bypass.");
    canvas_draw_str(canvas, 4, 115, "BACK: exit");
}

static void ulc_guide_input(InputEvent* event, void* context) {
    UlcGuideApp* app = context;

    if((event->key == InputKeyBack) && (event->type == InputTypeShort)) {
        furi_message_queue_put(app->input_queue, event, FuriWaitForever);
    }
}

int32_t ulc_guide_app(void* p) {
    UNUSED(p);

    UlcGuideApp* app = malloc(sizeof(UlcGuideApp));
    app->input_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->view_port = view_port_alloc();
    app->gui = furi_record_open(RECORD_GUI);

    view_port_draw_callback_set(app->view_port, ulc_guide_draw, app);
    view_port_input_callback_set(app->view_port, ulc_guide_input, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    while(furi_message_queue_get(app->input_queue, &event, FuriWaitForever) == FuriStatusOk) {
        if((event.key == InputKeyBack) && (event.type == InputTypeShort)) {
            break;
        }
    }

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(app->input_queue);
    free(app);

    return 0;
}
