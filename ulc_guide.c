#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <nfc/nfc.h>
#include <nfc/nfc_scanner.h>
#include <nfc/nfc_poller.h>
#include <nfc/nfc_device.h>
#include <nfc/protocols/nfc_protocol.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight_poller.h>
#include <stdio.h>
#include <string.h>

#define ULC_EVENT_PROTOCOL_FOUND 1U
#define ULC_EVENT_CARD_UPDATED 2U
#define ULC_MAX_UID_LEN 10

typedef enum {
    UlcViewMenu,
    UlcViewScan,
} UlcViewId;

typedef struct {
    bool scanning;
    bool detected;
    bool read_complete;
    bool uid_valid;
    bool is_ultralight_c;
    uint8_t uid_len;
    uint8_t uid[ULC_MAX_UID_LEN];
    uint16_t pages_read;
    uint16_t pages_total;
    char status[24];
} UlcScanModel;

typedef struct {
    Gui* gui;
    ViewDispatcher* dispatcher;
    Submenu* submenu;
    View* scan_view;
    Nfc* nfc;
    NfcScanner* scanner;
    NfcPoller* poller;
    NfcProtocol detected_protocol;
    bool scanning;
    bool detected;
    bool read_complete;
    bool uid_valid;
    bool is_ultralight_c;
    uint8_t uid_len;
    uint8_t uid[ULC_MAX_UID_LEN];
    uint16_t pages_read;
    uint16_t pages_total;
    char status[24];
} UlcGuideApp;

static void ulc_copy_uid(UlcGuideApp* app, const MfUltralightData* data) {
    if(!data || !data->iso14443_3a_data) return;

    const Iso14443_3aData* base = data->iso14443_3a_data;
    if(base->uid_len == 0 || base->uid_len > ULC_MAX_UID_LEN) return;

    memcpy(app->uid, base->uid, base->uid_len);
    app->uid_len = base->uid_len;
    app->uid_valid = true;
    app->is_ultralight_c = (data->type == MfUltralightTypeMfulC);
}

static NfcCommand ulc_mful_poller_callback(NfcGenericEvent event, void* context) {
    UlcGuideApp* app = context;
    furi_assert(event.protocol == NfcProtocolMfUltralight);

    MfUltralightPollerEvent* mfu_event = event.event_data;

    if(mfu_event->type == MfUltralightPollerEventTypeAuthRequest) {
        // Read only pages that the card exposes without authentication.
        // Do not guess keys or attempt to defeat access controls.
        mfu_event->data->auth_context.skip_auth = true;

        const MfUltralightData* data =
            (const MfUltralightData*)nfc_poller_get_data(app->poller);
        ulc_copy_uid(app, data);
        if(data) {
            app->pages_read = data->pages_read;
            app->pages_total = data->pages_total;
        }
        app->detected = true;
        snprintf(app->status, sizeof(app->status), "Card selected");
        view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
    } else if(mfu_event->type == MfUltralightPollerEventTypeReadSuccess) {
        const MfUltralightData* data =
            (const MfUltralightData*)nfc_poller_get_data(app->poller);
        ulc_copy_uid(app, data);
        if(data) {
            app->pages_read = data->pages_read;
            app->pages_total = data->pages_total;
        }
        app->read_complete = true;
        snprintf(app->status, sizeof(app->status), "Read finished");
        view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
        return NfcCommandStop;
    } else if(mfu_event->type == MfUltralightPollerEventTypeReadFailed) {
        snprintf(app->status, sizeof(app->status), "Read incomplete");
        view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
        return NfcCommandStop;
    }

    return NfcCommandContinue;
}

static void ulc_scanner_callback(NfcScannerEvent event, void* context) {
    UlcGuideApp* app = context;
    if(event.type != NfcScannerEventTypeDetected || event.data.protocol_num == 0) return;

    NfcProtocol selected = event.data.protocols[0];
    for(size_t i = 0; i < event.data.protocol_num; i++) {
        if(event.data.protocols[i] == NfcProtocolMfUltralight) {
            selected = NfcProtocolMfUltralight;
            break;
        }
    }

    app->detected_protocol = selected;
    view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_PROTOCOL_FOUND);
}

static void ulc_scan_stop_worker(UlcGuideApp* app) {
    if(app->scanner) {
        nfc_scanner_stop(app->scanner);
        nfc_scanner_free(app->scanner);
        app->scanner = NULL;
    }
    app->scanning = false;
}

static void ulc_scan_start(UlcGuideApp* app) {
    app->detected = false;
    app->read_complete = false;
    app->uid_valid = false;
    app->uid_len = 0;
    app->pages_read = 0;
    app->pages_total = 0;
    app->is_ultralight_c = false;
    snprintf(app->status, sizeof(app->status), "Searching...");
    app->scanning = true;

    app->nfc = nfc_alloc();
    app->scanner = nfc_scanner_alloc(app->nfc);
    nfc_scanner_start(app->scanner, ulc_scanner_callback, app);
}

static void ulc_scan_stop(UlcGuideApp* app) {
    ulc_scan_stop_worker(app);

    if(app->poller) {
        nfc_poller_stop(app->poller);
        nfc_poller_free(app->poller);
        app->poller = NULL;
    }
    if(app->nfc) {
        nfc_free(app->nfc);
        app->nfc = NULL;
    }
}

static void ulc_scan_draw(Canvas* canvas, void* context) {
    const UlcScanModel* model = context;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "UL-C Card Reader");
    canvas_draw_line(canvas, 0, 14, 127, 14);
    canvas_set_font(canvas, FontSecondary);

    canvas_draw_str(canvas, 2, 26, model->status);

    if(model->uid_valid) {
        char uid_text[ULC_MAX_UID_LEN * 3 + 1] = {0};
        size_t offset = 0;
        for(uint8_t i = 0; i < model->uid_len; i++) {
            int written = snprintf(
                uid_text + offset,
                sizeof(uid_text) - offset,
                i == 0 ? "%02X" : " %02X",
                model->uid[i]);
            if(written <= 0 || (size_t)written >= sizeof(uid_text) - offset) break;
            offset += (size_t)written;
        }
        canvas_draw_str(canvas, 2, 39, "UID:");
        canvas_draw_str(canvas, 27, 39, uid_text);
        canvas_draw_str(canvas, 2, 51, model->is_ultralight_c ? "MIFARE Ultralight C" :
                                                               "MIFARE Ultralight");
        char pages[24];
        snprintf(pages, sizeof(pages), "Pages: %u / %u", model->pages_read, model->pages_total);
        canvas_draw_str(canvas, 2, 62, pages);
    } else if(!model->detected) {
        canvas_draw_str(canvas, 2, 42, "Hold card near back");
        canvas_draw_str(canvas, 2, 57, "BACK: cancel");
    } else {
        canvas_draw_str(canvas, 2, 43, "Card selected");
        canvas_draw_str(canvas, 2, 57, "Reading public pages");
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
    model->detected = app->detected;
    model->read_complete = app->read_complete;
    model->uid_valid = app->uid_valid;
    model->is_ultralight_c = app->is_ultralight_c;
    model->uid_len = app->uid_len;
    model->pages_read = app->pages_read;
    model->pages_total = app->pages_total;
    memcpy(model->uid, app->uid, sizeof(model->uid));
    memcpy(model->status, app->status, sizeof(model->status));
    view_commit_model(app->scan_view, true);
}

static void ulc_menu_callback(void* context, uint32_t index) {
    UlcGuideApp* app = context;
    if(index == 0) view_dispatcher_switch_to_view(app->dispatcher, UlcViewScan);
}

static bool ulc_custom_event_callback(void* context, uint32_t event) {
    UlcGuideApp* app = context;

    if(event == ULC_EVENT_PROTOCOL_FOUND) {
        ulc_scan_stop_worker(app);

        if(app->detected_protocol == NfcProtocolMfUltralight) {
            app->poller = nfc_poller_alloc(app->nfc, NfcProtocolMfUltralight);
            snprintf(app->status, sizeof(app->status), "Selecting card...");
            nfc_poller_start(app->poller, ulc_mful_poller_callback, app);
        } else {
            app->detected = true;
            snprintf(app->status, sizeof(app->status), "Unsupported card type");
        }
        return true;
    } else if(event == ULC_EVENT_CARD_UPDATED) {
        return true;
    }

    return false;
}

static bool ulc_navigation_callback(void* context) {
    UlcGuideApp* app = context;
    view_dispatcher_stop(app->dispatcher);
    return true;
}

static UlcGuideApp* ulc_guide_alloc(void) {
    UlcGuideApp* app = malloc(sizeof(UlcGuideApp));
    furi_check(app);
    memset(app, 0, sizeof(UlcGuideApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->dispatcher = view_dispatcher_alloc();
    app->submenu = submenu_alloc();
    app->scan_view = view_alloc();

    submenu_set_header(app->submenu, "UL-C Guide");
    submenu_add_item(app->submenu, "Read Ultralight Card", 0, ulc_menu_callback, app);

    view_allocate_model(app->scan_view, ViewModelTypeLockFree, sizeof(UlcScanModel));
    view_set_context(app->scan_view, app);
    view_set_draw_callback(app->scan_view, ulc_scan_draw);
    view_set_enter_callback(app->scan_view, ulc_scan_enter);
    view_set_exit_callback(app->scan_view, ulc_scan_exit);
    view_set_previous_callback(app->scan_view, ulc_scan_previous);

    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, ulc_custom_event_callback);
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
