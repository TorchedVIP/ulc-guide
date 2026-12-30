#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <input/input.h>
#include <nfc/nfc.h>
#include <nfc/nfc_scanner.h>
#include <nfc/nfc_poller.h>
#include <nfc/nfc_device.h>
#include <stdio.h>
#include <string.h>

typedef enum {
    UlcViewMenu,
    UlcViewScan,
} UlcViewId;

#define ULC_MAX_PROTOCOLS 8
#define ULC_MAX_UID_LEN 10

typedef struct {
    bool scanning;
    uint8_t protocol_count;
    NfcProtocol protocols[ULC_MAX_PROTOCOLS];
    bool uid_valid;
    uint8_t uid_len;
    uint8_t uid[ULC_MAX_UID_LEN];
} UlcScanModel;

typedef struct {
    Gui* gui;
    ViewDispatcher* dispatcher;
    Submenu* submenu;
    View* scan_view;
    Nfc* nfc;
    NfcScanner* scanner;
    volatile bool scanning;
    volatile uint8_t protocol_count;
    volatile NfcProtocol protocols[ULC_MAX_PROTOCOLS];
    volatile bool uid_valid;
    volatile uint8_t uid_len;
    volatile uint8_t uid[ULC_MAX_UID_LEN];
} UlcGuideApp;

static void ulc_scanner_callback(NfcScannerEvent event, void* context) {
    UlcGuideApp* app = context;
    if(event.type != NfcScannerEventTypeDetected) return;

    uint8_t count = event.data.protocol_num > ULC_MAX_PROTOCOLS ?
                        ULC_MAX_PROTOCOLS : (uint8_t)event.data.protocol_num;

    app->uid_valid = false;
    app->uid_len = 0;

    for(uint8_t i = 0; i < count; i++) {
        app->protocols[i] = event.data.protocols[i];

        // The scanner reports protocol identifiers only. Run the matching
        // poller and copy its discovered device data to obtain the card UID.
        NfcPoller* poller = nfc_poller_alloc(app->nfc, event.data.protocols[i]);
        if(nfc_poller_detect(poller)) {
            NfcDevice* device = nfc_device_alloc();
            nfc_device_set_data(
                device, event.data.protocols[i], nfc_poller_get_data(poller));

            size_t uid_len = 0;
            const uint8_t* uid = nfc_device_get_uid(device, &uid_len);
            if(uid && uid_len > 0 && uid_len <= ULC_MAX_UID_LEN) {
                for(size_t j = 0; j < uid_len; j++) {
                    app->uid[j] = uid[j];
                }
                app->uid_len = (uint8_t)uid_len;
                app->uid_valid = true;
            }

            nfc_device_free(device);
        }
        nfc_poller_free(poller);

        if(app->uid_valid) break;
    }

    app->protocol_count = count;
}

static void ulc_scan_start(UlcGuideApp* app) {
    app->protocol_count = 0;
    app->uid_valid = false;
    app->uid_len = 0;
    app->scanning = true;
    app->nfc = nfc_alloc();
    app->scanner = nfc_scanner_alloc(app->nfc);
    nfc_scanner_start(app->scanner, ulc_scanner_callback, app);
}

static void ulc_scan_stop(UlcGuideApp* app) {
    if(app->scanner) {
        nfc_scanner_stop(app->scanner);
        nfc_scanner_free(app->scanner);
        app->scanner = NULL;
    }
    if(app->nfc) {
        nfc_free(app->nfc);
        app->nfc = NULL;
    }
    app->scanning = false;
}

static void ulc_scan_draw(Canvas* canvas, void* context) {
    const UlcScanModel* model = context;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Scan NFC Card");
    canvas_draw_line(canvas, 0, 14, 127, 14);
    canvas_set_font(canvas, FontSecondary);

    if(model->protocol_count == 0) {
        canvas_draw_str(canvas, 2, 29, "Searching for cards...");
        canvas_draw_str(canvas, 2, 42, "Hold card near back");
        canvas_draw_str(canvas, 2, 56, "BACK: stop");
    } else {
        canvas_draw_str(canvas, 2, 25, "Detected protocol:");
        const char* name = nfc_device_get_protocol_name(model->protocols[0]);
        canvas_draw_str(canvas, 2, 36, name);

        if(model->uid_valid) {
            char uid_text[ULC_MAX_UID_LEN * 3 + 1] = {0};
            size_t offset = 0;
            for(uint8_t i = 0; i < model->uid_len; i++) {
                int written = snprintf(
                    uid_text + offset,
                    sizeof(uid_text) - offset,
                    i == 0 ? "%02X" : " %02X",
                    model->uid[i]);
                if(written <= 0) break;
                offset += (size_t)written;
            }
            canvas_draw_str(canvas, 2, 49, "UID:");
            canvas_draw_str(canvas, 27, 49, uid_text);
        } else {
            canvas_draw_str(canvas, 2, 49, "Card seen; UID unavailable");
        }
        canvas_draw_str(canvas, 2, 63, "BACK: scan again");
    }
}

static void ulc_scan_enter(void* context) {
    ulc_scan_start(context);
}

static void ulc_scan_exit(void* context) {
    ulc_scan_stop(context);
}

static uint32_t ulc_scan_previous(void* context) {
    UNUSED(context);
    return UlcViewMenu;
}

static void ulc_scan_tick(void* context) {
    UlcGuideApp* app = context;
    UlcScanModel* model = view_get_model(app->scan_view);
    model->scanning = app->scanning;
    model->protocol_count = app->protocol_count;
    model->uid_valid = app->uid_valid;
    model->uid_len = app->uid_len;
    for(uint8_t i = 0; i < model->protocol_count; i++) {
        model->protocols[i] = app->protocols[i];
    }
    for(uint8_t i = 0; i < model->uid_len; i++) {
        model->uid[i] = app->uid[i];
    }
    view_commit_model(app->scan_view, true);
}

static void ulc_menu_callback(void* context, uint32_t index) {
    UlcGuideApp* app = context;
    if(index == 0) view_dispatcher_switch_to_view(app->dispatcher, UlcViewScan);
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
    app->scan_view = view_alloc();
    app->nfc = NULL;
    app->scanner = NULL;
    app->scanning = false;
    app->protocol_count = 0;
    app->uid_valid = false;
    app->uid_len = 0;

    submenu_set_header(app->submenu, "UL-C Guide");
    submenu_add_item(app->submenu, "Scan NFC Card", 0, ulc_menu_callback, app);

    view_allocate_model(app->scan_view, ViewModelTypeLockFree, sizeof(UlcScanModel));
    view_set_context(app->scan_view, app);
    view_set_draw_callback(app->scan_view, ulc_scan_draw);
    view_set_enter_callback(app->scan_view, ulc_scan_enter);
    view_set_exit_callback(app->scan_view, ulc_scan_exit);
    view_set_previous_callback(app->scan_view, ulc_scan_previous);

    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, ulc_navigation_callback);
    view_dispatcher_set_tick_event_callback(app->dispatcher, ulc_scan_tick, 100);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_add_view(app->dispatcher, UlcViewMenu, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->dispatcher, UlcViewScan, app->scan_view);

    return app;
}

static void ulc_guide_free(UlcGuideApp* app) {
    ulc_scan_stop(app);
    view_dispatcher_remove_view(app->dispatcher, UlcViewMenu);
    view_dispatcher_remove_view(app->dispatcher, UlcViewScan);
    view_dispatcher_free(app->dispatcher);
    submenu_free(app->submenu);
    view_free(app->scan_view);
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
