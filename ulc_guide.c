#include <furi.h>
#include <furi_hal_nfc.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <input/input.h>

typedef enum {
    UlcViewMenu,
    UlcViewMonitor,
} UlcViewId;

typedef struct {
    bool ready;
    bool field_present;
    uint32_t field_on_count;
    uint32_t field_off_count;
} UlcMonitorModel;

typedef struct {
    Gui* gui;
    ViewDispatcher* dispatcher;
    Submenu* submenu;
    View* monitor_view;
    FuriThread* nfc_thread;
    volatile bool nfc_running;
    volatile bool nfc_ready;
    volatile bool field_present;
    volatile uint32_t field_on_count;
    volatile uint32_t field_off_count;
} UlcGuideApp;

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
    while(app->nfc_running) {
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
    app->nfc_running = true;

    app->nfc_thread = furi_thread_alloc_ex("UlcNfcMonitor", 2048, ulc_nfc_worker, app);
    furi_thread_start(app->nfc_thread);
}

static void ulc_monitor_stop(UlcGuideApp* app) {
    if(app->nfc_thread) {
        app->nfc_running = false;
        furi_thread_join(app->nfc_thread);
        furi_thread_free(app->nfc_thread);
        app->nfc_thread = NULL;
    }
}

static void ulc_monitor_draw(Canvas* canvas, void* model) {
    const UlcMonitorModel* state = model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "NFC Field Monitor");
    canvas_draw_line(canvas, 0, 14, 127, 14);

    canvas_set_font(canvas, FontSecondary);
    if(!state->ready) {
        canvas_draw_str(canvas, 2, 31, "Starting NFC hardware...");
    } else {
        canvas_draw_str(
            canvas, 2, 29, state->field_present ? "Reader field: DETECTED" : "Reader field: absent");
        char line[24];
        snprintf(line, sizeof(line), "Field ON: %lu", (unsigned long)state->field_on_count);
        canvas_draw_str(canvas, 2, 43, line);
        snprintf(line, sizeof(line), "Field OFF: %lu", (unsigned long)state->field_off_count);
        canvas_draw_str(canvas, 2, 55, line);
    }
}

static bool ulc_monitor_input(InputEvent* event, void* context) {
    UNUSED(context);
    return event->key == InputKeyBack && event->type == InputTypeShort;
}

static void ulc_monitor_enter(void* context) {
    UlcGuideApp* app = context;
    ulc_monitor_start(app);
}

static void ulc_monitor_exit(void* context) {
    UlcGuideApp* app = context;
    ulc_monitor_stop(app);
}

static void ulc_monitor_tick(void* context) {
    UlcGuideApp* app = context;
    UlcMonitorModel* model = view_get_model(app->monitor_view);
    model->ready = app->nfc_ready;
    model->field_present = app->field_present;
    model->field_on_count = app->field_on_count;
    model->field_off_count = app->field_off_count;
    view_commit_model(app->monitor_view, true);
}

static void ulc_menu_callback(void* context, uint32_t index) {
    UlcGuideApp* app = context;
    if(index == 0) {
        view_dispatcher_switch_to_view(app->dispatcher, UlcViewMonitor);
    }
}

static uint32_t ulc_monitor_previous(void* context) {
    UNUSED(context);
    return UlcViewMenu;
}

static bool ulc_navigation_callback(void* context) {
    UlcGuideApp* app = context;
    view_dispatcher_stop(app->dispatcher);
    return true;
}

static UlcGuideApp* ulc_guide_alloc(void) {
    UlcGuideApp* app = malloc(sizeof(UlcGuideApp));
    furi_check(app);

    app->gui = furi_record_open(RECORD_GUI);
    app->dispatcher = view_dispatcher_alloc();
    app->submenu = submenu_alloc();
    app->monitor_view = view_alloc();
    app->nfc_thread = NULL;
    app->nfc_running = false;
    app->nfc_ready = false;
    app->field_present = false;
    app->field_on_count = 0;
    app->field_off_count = 0;

    submenu_set_header(app->submenu, "UL-C Guide");
    submenu_add_item(app->submenu, "NFC Field Monitor", 0, ulc_menu_callback, app);

    view_allocate_model(app->monitor_view, ViewModelTypeLockFree, sizeof(UlcMonitorModel));
    view_set_context(app->monitor_view, app);
    view_set_draw_callback(app->monitor_view, ulc_monitor_draw);
    view_set_input_callback(app->monitor_view, ulc_monitor_input);
    view_set_enter_callback(app->monitor_view, ulc_monitor_enter);
    view_set_exit_callback(app->monitor_view, ulc_monitor_exit);
    view_set_previous_callback(app->monitor_view, ulc_monitor_previous);

    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, ulc_navigation_callback);
    view_dispatcher_set_tick_event_callback(app->dispatcher, ulc_monitor_tick, 100);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_add_view(app->dispatcher, UlcViewMenu, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->dispatcher, UlcViewMonitor, app->monitor_view);

    return app;
}

static void ulc_guide_free(UlcGuideApp* app) {
    ulc_monitor_stop(app);
    view_dispatcher_remove_view(app->dispatcher, UlcViewMenu);
    view_dispatcher_remove_view(app->dispatcher, UlcViewMonitor);
    view_dispatcher_free(app->dispatcher);
    submenu_free(app->submenu);
    view_free(app->monitor_view);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t ulc_guide_app(void* p) {
    UNUSED(p);
    UlcGuideApp* app = ulc_guide_alloc();
    view_dispatcher_switch_to_view(app->dispatcher, UlcViewMenu);
    view_dispatcher_run(app->dispatcher);
    ulc_guide_free(app);
    return 0;
}
