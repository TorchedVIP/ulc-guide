#include <furi.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <nfc/nfc.h>
#include <nfc/nfc_scanner.h>
#include <nfc/nfc_poller.h>
#include <nfc/nfc_device.h>
#include <nfc/protocols/nfc_protocol.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight_poller.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <furi_hal_nfc.h>
#include <stdio.h>
#include <string.h>

#define ULC_EVENT_PROTOCOL_FOUND 1U
#define ULC_EVENT_CARD_UPDATED 2U
#define ULC_MAX_UID_LEN 10

typedef enum {
    UlcViewMenu,
    UlcViewScan,
    UlcViewDetail,
    UlcViewKeyInput,
} UlcViewId;

typedef enum {
    UlcDetailPages,
    UlcDetailDiagnostics,
    UlcDetailFieldMonitor,
    UlcDetailSkimmerSweep,
    UlcDetailSelfTest,
    UlcDetailListenerTest,
} UlcDetailMode;

typedef struct {
    UlcDetailMode mode;
    bool has_card;
    bool page_data_available;
    bool field_active;
    bool field_error;
    bool field_present;
    uint16_t page_index;
    uint16_t pages_read;
    uint16_t pages_total;
    uint32_t field_events;
    uint8_t uid_len;
    uint8_t uid[ULC_MAX_UID_LEN];
    uint8_t atqa[2];
    uint8_t sak;
    uint8_t page[4];
    char page_ascii[5];
    uint8_t lock0;
    uint8_t lock1;
    uint8_t auth0;
    uint8_t access;
    bool config_available;
    uint32_t listener_events;
    uint16_t listener_bits;
    uint8_t listener_len;
    uint8_t listener_data[32];
    bool listener_active;
    bool listener_error;
} UlcDetailModel;

typedef struct {
    bool scanning;
    bool detected;
    bool read_complete;
    bool read_failed;
    bool uid_valid;
    bool is_ultralight_c;
    bool is_ultralight;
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
    TextInput* key_input;
    char key_text[33];
    uint8_t known_key[MF_ULTRALIGHT_C_AUTH_DES_KEY_SIZE];
    bool auth_test_requested;
    bool known_key_sent;
    bool auth_succeeded;
    bool auth_failed;
    bool card_data_valid;
    bool is_ultralight;
    uint8_t atqa[2];
    uint8_t sak;
    View* scan_view;
    View* detail_view;
    MfUltralightData* card_data;
    UlcDetailMode detail_mode;
    bool detail_active;
    bool field_monitor_active;
    bool field_monitor_acquired;
    bool field_monitor_error;
    bool field_last_present;
    uint32_t field_events;
    bool listener_acquired;
    bool listener_active;
    bool listener_error;
    uint32_t listener_events;
    uint16_t listener_bits;
    uint8_t listener_len;
    uint8_t listener_data[32];
    Nfc* nfc;
    NfcScanner* scanner;
    NfcPoller* poller;
    NfcProtocol detected_protocol;
    bool scanning;
    bool protocol_event_pending;
    bool detected;
    bool read_complete;
    bool read_failed;
    bool uid_valid;
    bool is_ultralight_c;
    uint8_t uid_len;
    uint8_t uid[ULC_MAX_UID_LEN];
    uint16_t pages_read;
    uint16_t pages_total;
    char status[24];
} UlcGuideApp;

static void ulc_copy_poller_data(UlcGuideApp* app) {
    NfcDevice* device = nfc_device_alloc();
    nfc_device_set_data(
        device, NfcProtocolMfUltralight, nfc_poller_get_data(app->poller));
    const MfUltralightData* data =
        nfc_device_get_data(device, NfcProtocolMfUltralight);

    if(data && data->iso14443_3a_data) {
        const Iso14443_3aData* base = data->iso14443_3a_data;
        if(base->uid_len > 0 && base->uid_len <= ULC_MAX_UID_LEN) {
            memcpy(app->uid, base->uid, base->uid_len);
            app->uid_len = base->uid_len;
            app->uid_valid = true;
        }
        app->is_ultralight_c = (data->type == MfUltralightTypeMfulC);
        app->is_ultralight = true;
        app->card_data_valid = true;
        memcpy(app->atqa, base->atqa, sizeof(app->atqa));
        app->sak = base->sak;
        app->pages_read = data->pages_read;
        app->pages_total = data->pages_total;
        if(app->card_data) mf_ultralight_copy(app->card_data, data);
    }

    nfc_device_free(device);
}

static NfcCommand ulc_mful_poller_callback(NfcGenericEvent event, void* context) {
    UlcGuideApp* app = context;
    furi_assert(event.protocol == NfcProtocolMfUltralight);

    MfUltralightPollerEvent* mfu_event = event.event_data;

    if(mfu_event->type == MfUltralightPollerEventTypeRequestMode) {
        // A known-key test is still a normal read operation. The poller performs
        // native 3DES authentication through AuthRequest; DictAttack is not used.
        mfu_event->data->poller_mode = MfUltralightPollerModeRead;
    } else if(mfu_event->type == MfUltralightPollerEventTypeAuthRequest) {
        ulc_copy_poller_data(app);
        app->detected = true;
        if(app->auth_test_requested && !app->is_ultralight_c) {
            app->auth_test_requested = false;
            memset(app->known_key, 0, sizeof(app->known_key));
            snprintf(app->status, sizeof(app->status), "Not Ultralight C");
            view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
            return NfcCommandStop;
        }
        if(app->auth_test_requested) {
            // Supply exactly the operator-entered 16-byte UL-C key to the
            // native 3DES authentication context. No key enumeration occurs.
            memcpy(
                &mfu_event->data->auth_context.tdes_key,
                app->known_key,
                sizeof(mfu_event->data->auth_context.tdes_key));
            mfu_event->data->auth_context.skip_auth = false;
            app->known_key_sent = true;
            snprintf(app->status, sizeof(app->status), "Testing supplied key...");
        } else {
            // Ordinary reads never guess keys or bypass access controls.
            mfu_event->data->auth_context.skip_auth = true;
            snprintf(app->status, sizeof(app->status), "Card selected");
        }
        view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
    } else if(mfu_event->type == MfUltralightPollerEventTypeAuthSuccess) {
        app->auth_succeeded = true;
        app->auth_failed = false;
        app->auth_test_requested = false;
        memset(app->known_key, 0, sizeof(app->known_key));
        ulc_copy_poller_data(app);
        snprintf(app->status, sizeof(app->status), "3DES auth OK");
        view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
    } else if(mfu_event->type == MfUltralightPollerEventTypeAuthFailed) {
        app->auth_failed = true;
        app->auth_succeeded = false;
        app->auth_test_requested = false;
        memset(app->known_key, 0, sizeof(app->known_key));
        snprintf(app->status, sizeof(app->status), "3DES auth failed");
        view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
        return NfcCommandStop;
    } else if(mfu_event->type == MfUltralightPollerEventTypeReadSuccess) {
        ulc_copy_poller_data(app);
        app->read_complete = true;
        if(app->auth_test_requested && !app->is_ultralight_c) {
            app->auth_succeeded = false;
            app->auth_failed = true;
            snprintf(app->status, sizeof(app->status), "Not Ultralight C");
        } else if(app->auth_test_requested) {
            // A successful ReadSuccess after AuthRequest is the poller's
            // authentication result; key bytes are never compared with card pages.
            app->auth_succeeded = app->known_key_sent;
            app->auth_failed = !app->auth_succeeded;
            snprintf(app->status, sizeof(app->status), app->auth_succeeded ?
                     "3DES auth OK" : "3DES auth failed");
        } else {
            snprintf(app->status, sizeof(app->status), app->auth_succeeded ?
                     "Auth OK / read done" : "Read finished");
        }
        app->auth_test_requested = false;
        memset(app->known_key, 0, sizeof(app->known_key));
        view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
        return NfcCommandStop;
    } else if(mfu_event->type == MfUltralightPollerEventTypeReadFailed) {
        ulc_copy_poller_data(app);
        app->read_failed = true;
        app->read_complete = false;
        snprintf(app->status, sizeof(app->status), app->auth_succeeded ?
                 "Auth OK; read partial" : "Read incomplete");
        app->auth_test_requested = false;
        memset(app->known_key, 0, sizeof(app->known_key));
        view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
        return NfcCommandStop;
    }

    return NfcCommandContinue;
}

static void ulc_scanner_callback(NfcScannerEvent event, void* context) {
    UlcGuideApp* app = context;
    if(!app->scanning || app->protocol_event_pending ||
       event.type != NfcScannerEventTypeDetected || event.data.protocol_num == 0) return;

    app->protocol_event_pending = true;
    NfcProtocol selected = event.data.protocols[0];
    bool has_ultralight = false;
    bool has_iso14443a = false;
    for(size_t i = 0; i < event.data.protocol_num; i++) {
        if(event.data.protocols[i] == NfcProtocolMfUltralight) has_ultralight = true;
        if(event.data.protocols[i] == NfcProtocolIso14443_3a) has_iso14443a = true;
    }
    if(has_ultralight) {
        selected = NfcProtocolMfUltralight;
    } else if(has_iso14443a) {
        selected = NfcProtocolIso14443_3a;
    }

    app->detected_protocol = selected;
    view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_PROTOCOL_FOUND);
}

static NfcCommand ulc_iso14443a_poller_callback(NfcGenericEvent event, void* context) {
    UlcGuideApp* app = context;
    furi_assert(event.protocol == NfcProtocolIso14443_3a);
    Iso14443_3aPollerEvent* poller_event = event.event_data;

    if(poller_event->type == Iso14443_3aPollerEventTypeReady) {
        NfcDevice* device = nfc_device_alloc();
        nfc_device_set_data(
            device, NfcProtocolIso14443_3a, nfc_poller_get_data(app->poller));
        const Iso14443_3aData* data =
            nfc_device_get_data(device, NfcProtocolIso14443_3a);
        if(data && data->uid_len > 0 && data->uid_len <= ULC_MAX_UID_LEN) {
            memcpy(app->uid, data->uid, data->uid_len);
            app->uid_len = data->uid_len;
            app->uid_valid = true;
            memcpy(app->atqa, data->atqa, sizeof(app->atqa));
            app->sak = data->sak;
        }
        nfc_device_free(device);
        app->card_data_valid = false;
        app->is_ultralight = false;
        app->is_ultralight_c = false;
        app->pages_read = 0;
        app->pages_total = 0;
        app->detected = true;
        if(app->auth_test_requested) {
            app->auth_test_requested = false;
            memset(app->known_key, 0, sizeof(app->known_key));
            snprintf(app->status, sizeof(app->status), "Not Ultralight C");
        } else {
            snprintf(app->status, sizeof(app->status), "ISO14443-A keycard");
        }
        view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
        return NfcCommandStop;
    } else if(poller_event->type == Iso14443_3aPollerEventTypeError) {
        app->detected = true;
        snprintf(app->status, sizeof(app->status), "Card activation failed");
        view_dispatcher_send_custom_event(app->dispatcher, ULC_EVENT_CARD_UPDATED);
        return NfcCommandStop;
    }

    return NfcCommandContinue;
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
    app->auth_succeeded = false;
    app->auth_failed = false;
    app->known_key_sent = false;
    app->read_complete = false;
    app->read_failed = false;
    app->uid_valid = false;
    app->uid_len = 0;
    app->pages_read = 0;
    app->pages_total = 0;
    app->is_ultralight_c = false;
    app->is_ultralight = false;
    app->card_data_valid = false;
    memset(app->atqa, 0, sizeof(app->atqa));
    app->sak = 0;
    snprintf(app->status, sizeof(app->status), "Searching...");
    app->scanning = true;
    app->protocol_event_pending = false;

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

static void ulc_draw_back_icon(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_line(canvas, x + 8, y + 3, x + 1, y + 3);
    canvas_draw_line(canvas, x + 1, y + 3, x + 4, y);
    canvas_draw_line(canvas, x + 1, y + 3, x + 4, y + 6);
}

static void ulc_draw_select_icon(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_line(canvas, x, y + 3, x + 3, y + 6);
    canvas_draw_line(canvas, x + 3, y + 6, x + 8, y);
}

static void ulc_scan_draw(Canvas* canvas, void* context) {
    const UlcScanModel* model = context;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "NFC Card Reader");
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
        canvas_draw_str(canvas, 2, 51, model->is_ultralight ?
                        (model->is_ultralight_c ? "MIFARE Ultralight C" : "MIFARE Ultralight") :
                        "ISO14443-A keycard");
        if(model->is_ultralight) {
            char pages[24];
            snprintf(pages, sizeof(pages), "Pages: %u / %u", model->pages_read, model->pages_total);
            canvas_draw_str(canvas, 2, 62, pages);
        } else {
            canvas_draw_str(canvas, 2, 62, "UID captured");
        }
    } else if(model->read_failed) {
        canvas_draw_str(canvas, 2, 40, "Read incomplete");
        canvas_draw_str(canvas, 2, 51, "Keep card still");
        ulc_draw_back_icon(canvas, 3, 56);
        ulc_draw_select_icon(canvas, 116, 56);
    } else if(!model->detected) {
        canvas_draw_str(canvas, 2, 42, "Hold card near back");
        ulc_draw_back_icon(canvas, 3, 56);
    } else {
        canvas_draw_str(canvas, 2, 43, "Card selected");
        canvas_draw_str(canvas, 2, 57, "Reading pages...");
    }
}

static uint8_t ulc_hex_nibble(char c);

static bool ulc_uid_length_valid(uint8_t length) {
    return length == 4 || length == 7 || length == 10;
}

static bool ulc_page_index_valid(uint16_t page, uint16_t pages_read) {
    return pages_read > 0 && page < pages_read;
}

static void ulc_detail_draw(Canvas* canvas, void* context) {
    const UlcDetailModel* model = context;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "UL-C Diagnostics");
    canvas_draw_line(canvas, 0, 14, 127, 14);
    canvas_set_font(canvas, FontSecondary);

    if(model->mode == UlcDetailPages) {
        if(!model->has_card || !model->page_data_available) {
            canvas_draw_str(canvas, 2, 31, "No Ultralight page data");
            canvas_draw_str(canvas, 2, 46, "Run Read Ultralight");
        } else {
            char line[32];
            snprintf(line, sizeof(line), "Page %u / %u", model->page_index, model->pages_total ?
                     (uint16_t)(model->pages_total - 1) : 0);
            canvas_draw_str(canvas, 2, 27, line);
            snprintf(line, sizeof(line), "%02X %02X %02X %02X",
                     model->page[0], model->page[1], model->page[2], model->page[3]);
            canvas_draw_str(canvas, 2, 42, line);
            canvas_draw_str(canvas, 2, 54, model->page_ascii);
            canvas_draw_str(canvas, 2, 63, "UP/DOWN: page  BACK");
        }
    } else if(model->mode == UlcDetailDiagnostics) {
        if(!model->has_card) {
            canvas_draw_str(canvas, 2, 31, "Read a card first");
        } else {
            char line[32] = {0};
            canvas_draw_str(canvas, 2, 25, "UID:");
            size_t pos = 0;
            for(uint8_t i = 0; i < model->uid_len && pos + 3 < sizeof(line); i++) {
                int n = snprintf(line + pos, sizeof(line) - pos, "%02X", model->uid[i]);
                if(n <= 0) break;
                pos += (size_t)n;
            }
            canvas_draw_str(canvas, 29, 25, line);
            snprintf(line, sizeof(line), "ATQA %02X%02X SAK %02X", model->atqa[0], model->atqa[1], model->sak);
            canvas_draw_str(canvas, 2, 37, line);
            if(model->page_data_available) {
                snprintf(line, sizeof(line), "Pages %u/%u", model->pages_read, model->pages_total);
                canvas_draw_str(canvas, 2, 48, line);
            } else {
                canvas_draw_str(canvas, 2, 48, "ISO14443-A / UID only");
            }
            if(!model->page_data_available) {
                canvas_draw_str(canvas, 2, 59, "No Ultralight pages");
            } else if(model->config_available) {
                snprintf(line, sizeof(line), "AUTH0 %02X ACCESS %02X", model->auth0, model->access);
                canvas_draw_str(canvas, 2, 59, line);
            } else {
                snprintf(line, sizeof(line), "Locks %02X %02X", model->lock0, model->lock1);
                canvas_draw_str(canvas, 2, 59, line);
            }
        }
    } else if(model->mode == UlcDetailFieldMonitor || model->mode == UlcDetailSkimmerSweep) {
        canvas_draw_str(canvas, 2, 25, model->field_error ? "Field monitor unavailable" :
                        (model->field_present ? "External RF FIELD: ON" : "External RF field: off"));
        char line[32];
        snprintf(line, sizeof(line), "Field events: %lu", (unsigned long)model->field_events);
        canvas_draw_str(canvas, 2, 39, line);
        canvas_draw_str(canvas, 2, 52, model->mode == UlcDetailSkimmerSweep ?
                        "Sweep around slot slowly" : "Passive RF monitor");
        canvas_draw_str(canvas, 2, 63, "Field != proof of skimmer");
    } else if(model->mode == UlcDetailListenerTest) {
        canvas_draw_str(canvas, 2, 24, model->listener_error ? "Listener init failed" :
                        (model->listener_active ? "Listener active" : "Starting listener..."));
        char line[32];
        snprintf(line, sizeof(line), "Events: %lu", (unsigned long)model->listener_events);
        canvas_draw_str(canvas, 2, 36, line);
        snprintf(line, sizeof(line), "Last RX: %u bits", model->listener_bits);
        canvas_draw_str(canvas, 2, 48, line);
        if(model->listener_len) {
            size_t pos = 0;
            for(uint8_t i = 0; i < model->listener_len && pos + 3 < sizeof(line); i++) {
                int n = snprintf(line + pos, sizeof(line) - pos, "%02X ", model->listener_data[i]);
                if(n <= 0) break;
                pos += (size_t)n;
            }
            canvas_draw_str(canvas, 2, 60, line);
        } else {
            canvas_draw_str(canvas, 2, 60, "Reader commands only");
        }
    } else {
        bool uid_test = ulc_uid_length_valid(4) && ulc_uid_length_valid(7) &&
                        ulc_uid_length_valid(10) && !ulc_uid_length_valid(5);
        bool hex_test = ulc_hex_nibble('0') == 0 && ulc_hex_nibble('9') == 9 &&
                        ulc_hex_nibble('A') == 10 && ulc_hex_nibble('f') == 15 &&
                        ulc_hex_nibble('G') == 0xFF;
        bool bounds_test = ulc_page_index_valid(0, 4) && ulc_page_index_valid(3, 4) &&
                           !ulc_page_index_valid(4, 4) && !ulc_page_index_valid(0, 0);
        canvas_draw_str(canvas, 2, 25, uid_test ? "UID lengths: PASS" : "UID lengths: FAIL");
        canvas_draw_str(canvas, 2, 37, hex_test ? "Hex parser: PASS" : "Hex parser: FAIL");
        canvas_draw_str(canvas, 2, 49, bounds_test ? "Page bounds: PASS" : "Page bounds: FAIL");
        canvas_draw_str(canvas, 2, 63, "Hardware tests: README");
    }
}

static void ulc_detail_tick(UlcGuideApp* app) {
    UlcDetailModel* model = view_get_model(app->detail_view);
    model->mode = app->detail_mode;
    model->has_card = app->uid_valid;
    model->page_data_available = app->card_data_valid;
    model->field_active = app->field_monitor_active;
    model->field_error = app->field_monitor_error;
    model->field_present = app->field_monitor_active && furi_hal_nfc_field_is_present();
    if(model->field_present && !app->field_last_present) app->field_events++;
    app->field_last_present = model->field_present;
    model->field_events = app->field_events;
    model->listener_active = app->listener_active;
    model->listener_error = app->listener_error;
    model->listener_events = app->listener_events;
    model->listener_bits = app->listener_bits;
    model->listener_len = app->listener_len;
    memcpy(model->listener_data, app->listener_data, sizeof(model->listener_data));
    if(app->listener_active) {
        FuriHalNfcEvent ev = furi_hal_nfc_listener_wait_event(0);
        if(ev & FuriHalNfcEventRxEnd) {
            uint8_t frame[32] = {0};
            size_t bits = 0;
            FuriHalNfcError rx = furi_hal_nfc_listener_rx(frame, sizeof(frame), &bits);
            app->listener_events++;
            if(rx == FuriHalNfcErrorNone) {
                app->listener_bits = bits > UINT16_MAX ? UINT16_MAX : (uint16_t)bits;
                app->listener_len = (uint8_t)((bits + 7U) / 8U);
                if(app->listener_len > sizeof(app->listener_data)) app->listener_len = sizeof(app->listener_data);
                memcpy(app->listener_data, frame, app->listener_len);
            }
            furi_hal_nfc_listener_enable_rx();
        } else if(ev & (FuriHalNfcEventFieldOn | FuriHalNfcEventListenerActive)) {
            app->listener_events++;
        }
    }
    model->pages_read = app->pages_read;
    model->pages_total = app->pages_total;
    model->uid_len = app->uid_len;
    memcpy(model->uid, app->uid, sizeof(model->uid));

    if(model->mode == UlcDetailPages) {
        memset(model->page, 0, sizeof(model->page));
        memset(model->page_ascii, 0, sizeof(model->page_ascii));
    }
    if(!model->page_data_available) {
        model->lock0 = 0;
        model->lock1 = 0;
        model->auth0 = 0;
        model->access = 0;
        model->config_available = false;
    }
    if(model->has_card && app->card_data) {
        memcpy(model->atqa, app->atqa, sizeof(model->atqa));
        model->sak = app->sak;
        if(model->page_data_available && model->mode == UlcDetailPages &&
           ulc_page_index_valid(model->page_index, app->pages_read)) {
            memcpy(model->page, app->card_data->page[model->page_index].data, 4);
            for(size_t i = 0; i < 4; i++) {
                uint8_t c = model->page[i];
                model->page_ascii[i] = (c >= 32 && c <= 126) ? (char)c : '.';
            }
            model->page_ascii[4] = '\0';
        }
        if(model->page_data_available && app->card_data->pages_read > 2) {
            model->lock0 = app->card_data->page[2].data[2];
            model->lock1 = app->card_data->page[2].data[3];
        }
        model->config_available = false;
        MfUltralightConfigPages* config = NULL;
        uint16_t config_page = model->page_data_available ?
                               mf_ultralight_get_config_page_num(app->card_data->type) : 0;
        uint16_t config_pages = sizeof(MfUltralightConfigPages) / MF_ULTRALIGHT_PAGE_SIZE;
        if(model->page_data_available && config_page > 0 &&
           app->card_data->pages_read >= config_page + config_pages &&
           mf_ultralight_get_config_page(app->card_data, &config)) {
            model->auth0 = config->auth0;
            model->access = config->access.value;
            model->config_available = true;
        }
    }
    view_commit_model(app->detail_view, true);
}

static bool ulc_detail_input(InputEvent* event, void* context) {
    UlcGuideApp* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    UlcDetailModel* model = view_get_model(app->detail_view);
    if(model->mode != UlcDetailPages || !app->uid_valid) return false;
    if(event->key == InputKeyDown &&
       ulc_page_index_valid(model->page_index + 1, app->pages_read)) {
        model->page_index++;
        view_commit_model(app->detail_view, true);
        return true;
    }
    if(event->key == InputKeyUp && model->page_index > 0) {
        model->page_index--;
        view_commit_model(app->detail_view, true);
        return true;
    }
    return false;
}

static void ulc_detail_enter(void* context) {
    UlcGuideApp* app = context;
    app->detail_active = true;
    if(app->detail_mode == UlcDetailPages) {
        UlcDetailModel* model = view_get_model(app->detail_view);
        model->page_index = 0;
        view_commit_model(app->detail_view, true);
    }
    if(app->detail_mode == UlcDetailListenerTest) {
        app->listener_events = 0;
        app->listener_bits = 0;
        app->listener_len = 0;
        memset(app->listener_data, 0, sizeof(app->listener_data));
        app->listener_acquired = furi_hal_nfc_acquire() == FuriHalNfcErrorNone;
        app->listener_error = !app->listener_acquired;
        if(app->listener_acquired) {
            furi_hal_nfc_low_power_mode_stop();
            app->listener_error =
                furi_hal_nfc_set_mode(FuriHalNfcModeListener, FuriHalNfcTechIso14443a) != FuriHalNfcErrorNone;
            if(!app->listener_error) {
                app->listener_error =
                    furi_hal_nfc_listener_enable_rx() != FuriHalNfcErrorNone;
            }
            app->listener_active = !app->listener_error;
        }
    }
    if(app->detail_mode == UlcDetailFieldMonitor || app->detail_mode == UlcDetailSkimmerSweep) {
        app->field_events = 0;
        app->field_monitor_acquired =
            furi_hal_nfc_acquire() == FuriHalNfcErrorNone;
        app->field_monitor_error = !app->field_monitor_acquired;
        if(app->field_monitor_acquired) {
            furi_hal_nfc_low_power_mode_stop();
            app->field_monitor_error =
                furi_hal_nfc_field_detect_start() != FuriHalNfcErrorNone;
            app->field_monitor_active = !app->field_monitor_error;
        }
        app->field_last_present = false;
    }
}

static void ulc_detail_exit(void* context) {
    UlcGuideApp* app = context;
    app->detail_active = false;
    if(app->listener_active) {
        furi_hal_nfc_reset_mode();
        app->listener_active = false;
    }
    if(app->listener_acquired) {
        furi_hal_nfc_low_power_mode_start();
        furi_hal_nfc_release();
        app->listener_acquired = false;
    }
    if(app->field_monitor_active) {
        furi_hal_nfc_field_detect_stop();
        app->field_monitor_active = false;
    }
    if(app->field_monitor_acquired) {
        furi_hal_nfc_low_power_mode_start();
        furi_hal_nfc_release();
        app->field_monitor_acquired = false;
    }
}

static uint32_t ulc_detail_previous(void* context) {
    UNUSED(context);
    return UlcViewMenu;
}

static void ulc_scan_enter(void* context) {
    ulc_scan_start(context);
}

static void ulc_scan_exit(void* context) {
    UlcGuideApp* app = context;
    ulc_scan_stop(app);
    app->auth_test_requested = false;
    app->known_key_sent = false;
    memset(app->known_key, 0, sizeof(app->known_key));
}

static uint32_t ulc_scan_previous(void* context) {
    UNUSED(context);
    return UlcViewMenu;
}

static bool ulc_scan_input(InputEvent* event, void* context) {
    UlcGuideApp* app = context;
    if(event->type != InputTypeShort) return false;
    if(event->key == InputKeyOk && app->read_failed) {
        ulc_scan_stop(app);
        ulc_scan_start(app);
        return true;
    }
    return false;
}

static void ulc_scan_tick(void* context) {
    UlcGuideApp* app = context;
    UlcScanModel* model = view_get_model(app->scan_view);
    model->scanning = app->scanning;
    model->detected = app->detected;
    model->read_complete = app->read_complete;
    model->read_failed = app->read_failed;
    model->uid_valid = app->uid_valid;
    model->is_ultralight_c = app->is_ultralight_c;
    model->is_ultralight = app->is_ultralight;
    model->uid_len = app->uid_len;
    model->pages_read = app->pages_read;
    model->pages_total = app->pages_total;
    memcpy(model->uid, app->uid, sizeof(model->uid));
    memcpy(model->status, app->status, sizeof(model->status));
    view_commit_model(app->scan_view, true);
    if(app->detail_active) ulc_detail_tick(app);
}

static uint8_t ulc_hex_nibble(char c) {
    if(c >= '0' && c <= '9') return (uint8_t)(c - '0');
    if(c >= 'a' && c <= 'f') return (uint8_t)(c - 'a' + 10);
    if(c >= 'A' && c <= 'F') return (uint8_t)(c - 'A' + 10);
    return 0xFF;
}

static bool ulc_key_input_validator(const char* text, FuriString* error, void* context) {
    UNUSED(context);
    if(strlen(text) != 32) {
        furi_string_set(error, "Enter exactly 32 hex characters");
        return false;
    }
    for(size_t i = 0; i < 32; i++) {
        if(ulc_hex_nibble(text[i]) == 0xFF) {
            furi_string_set(error, "Only hexadecimal characters");
            return false;
        }
    }
    return true;
}

static void ulc_key_input_done(void* context) {
    UlcGuideApp* app = context;
    for(size_t i = 0; i < sizeof(app->known_key); i++) {
        app->known_key[i] = (uint8_t)(
            (ulc_hex_nibble(app->key_text[i * 2]) << 4) |
            ulc_hex_nibble(app->key_text[i * 2 + 1]));
    }
    app->auth_test_requested = true;
    app->known_key_sent = false;
    app->auth_succeeded = false;
    app->auth_failed = false;
    view_dispatcher_switch_to_view(app->dispatcher, UlcViewScan);
}

static uint32_t ulc_key_input_previous(void* context) {
    UlcGuideApp* app = context;
    memset(app->key_text, 0, sizeof(app->key_text));
    memset(app->known_key, 0, sizeof(app->known_key));
    app->auth_test_requested = false;
    return UlcViewMenu;
}

static void ulc_menu_callback(void* context, uint32_t index) {
    UlcGuideApp* app = context;
    if(index == 0) {
        app->auth_test_requested = false;
        view_dispatcher_switch_to_view(app->dispatcher, UlcViewScan);
    } else if(index == 5) {
        app->detail_mode = UlcDetailListenerTest;
        view_dispatcher_switch_to_view(app->dispatcher, UlcViewDetail);
    } else if(index == 4) {
        memset(app->key_text, 0, sizeof(app->key_text));
        text_input_set_header_text(app->key_input, "UL-C 3DES key (32 hex)");
        text_input_set_result_callback(
            app->key_input, ulc_key_input_done, app, app->key_text, sizeof(app->key_text), true);
        view_dispatcher_switch_to_view(app->dispatcher, UlcViewKeyInput);
    } else {
        app->detail_mode = (index == 3) ? UlcDetailSelfTest : (UlcDetailMode)(index - 1);
        view_dispatcher_switch_to_view(app->dispatcher, UlcViewDetail);
    }
}

static bool ulc_custom_event_callback(void* context, uint32_t event) {
    UlcGuideApp* app = context;

    if(event == ULC_EVENT_PROTOCOL_FOUND) {
        if(!app->scanning) return true;
        ulc_scan_stop_worker(app);
        app->protocol_event_pending = false;

        if(app->detected_protocol == NfcProtocolMfUltralight) {
            app->poller = nfc_poller_alloc(app->nfc, NfcProtocolMfUltralight);
            snprintf(app->status, sizeof(app->status), "Selecting card...");
            nfc_poller_start(app->poller, ulc_mful_poller_callback, app);
        } else if(app->detected_protocol == NfcProtocolIso14443_3a) {
            app->poller = nfc_poller_alloc(app->nfc, NfcProtocolIso14443_3a);
            snprintf(app->status, sizeof(app->status), "Reading keycard UID...");
            nfc_poller_start(app->poller, ulc_iso14443a_poller_callback, app);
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
    app->key_input = text_input_alloc();
    app->scan_view = view_alloc();
    app->detail_view = view_alloc();

    submenu_set_header(app->submenu, "UL-C Guide");
    submenu_add_item(app->submenu, "Read NFC Card", 0, ulc_menu_callback, app);
    submenu_add_item(app->submenu, "Page Viewer", 1, ulc_menu_callback, app);
    submenu_add_item(app->submenu, "Card Diagnostics", 2, ulc_menu_callback, app);
    submenu_add_item(app->submenu, "Self-Test", 3, ulc_menu_callback, app);
    submenu_add_item(app->submenu, "3DES Known-Key Test", 4, ulc_menu_callback, app);
    submenu_add_item(app->submenu, "Listener Test (one-way)", 5, ulc_menu_callback, app);
    view_set_previous_callback(text_input_get_view(app->key_input), ulc_key_input_previous);
    text_input_set_minimum_length(app->key_input, 32);
    text_input_set_validator(app->key_input, ulc_key_input_validator, app);
    app->card_data = mf_ultralight_alloc();

    view_allocate_model(app->scan_view, ViewModelTypeLockFree, sizeof(UlcScanModel));
    view_set_context(app->scan_view, app);
    view_set_draw_callback(app->scan_view, ulc_scan_draw);
    view_set_input_callback(app->scan_view, ulc_scan_input);
    view_set_enter_callback(app->scan_view, ulc_scan_enter);
    view_set_exit_callback(app->scan_view, ulc_scan_exit);
    view_set_previous_callback(app->scan_view, ulc_scan_previous);

    view_allocate_model(app->detail_view, ViewModelTypeLockFree, sizeof(UlcDetailModel));
    view_set_context(app->detail_view, app);
    view_set_draw_callback(app->detail_view, ulc_detail_draw);
    view_set_input_callback(app->detail_view, ulc_detail_input);
    view_set_enter_callback(app->detail_view, ulc_detail_enter);
    view_set_exit_callback(app->detail_view, ulc_detail_exit);
    view_set_previous_callback(app->detail_view, ulc_detail_previous);

    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, ulc_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, ulc_navigation_callback);
    view_dispatcher_set_tick_event_callback(app->dispatcher, ulc_scan_tick, 100);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_add_view(app->dispatcher, UlcViewMenu, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->dispatcher, UlcViewScan, app->scan_view);
    view_dispatcher_add_view(app->dispatcher, UlcViewDetail, app->detail_view);
    view_dispatcher_add_view(app->dispatcher, UlcViewKeyInput, text_input_get_view(app->key_input));

    return app;
}

static void ulc_guide_free(UlcGuideApp* app) {
    ulc_scan_stop(app);
    view_dispatcher_remove_view(app->dispatcher, UlcViewMenu);
    view_dispatcher_remove_view(app->dispatcher, UlcViewScan);
    view_dispatcher_remove_view(app->dispatcher, UlcViewDetail);
    view_dispatcher_remove_view(app->dispatcher, UlcViewKeyInput);
    view_dispatcher_free(app->dispatcher);
    submenu_free(app->submenu);
    text_input_free(app->key_input);
    view_free(app->scan_view);
    view_free(app->detail_view);
    mf_ultralight_free(app->card_data);
    memset(app->known_key, 0, sizeof(app->known_key));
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
