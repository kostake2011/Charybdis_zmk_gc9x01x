/*
 * Round status screen for the ZMK dongle (GC9A01, 240x240).
 *
 *   side arcs   : L / R battery, filling from the bottom (green / amber / red)
 *   top         : link bars per half, or a red X if that half is offline
 *   centre      : LAYER caption, layer name in a fixed-size pill (or LINK LOST);
 *                 it follows the highest non-mouse layer only
 *   under name  : small mouse pill (MOUSE / SCROLL / SNIPE), the only thing that
 *                 repaints when the trackball auto-mouse layer toggles
 *   lower row   : L / R battery numbers (kept clear of the arcs)
 *   bottom      : CAPS pill
 *
 * All colours are plain RGB. The GC9A01 byte order is handled once, in
 * zmk_display_status_screen() (CONFIG_DONGLE_ROUND_SCREEN_SWAP_BYTES).
 */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <lvgl.h>

#include <zmk/display.h>
#include <zmk/event_manager.h>
#include <zmk/keymap.h>
#include <zmk/hid_indicators.h>
#include <zmk/activity.h>
#include <zmk/events/activity_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/hid_indicators_changed.h>
#include <zmk/events/battery_state_changed.h>
#if __has_include(<zmk/events/peripheral_battery_state_changed.h>)
#include <zmk/events/peripheral_battery_state_changed.h>
#endif
/* The header zmk/events/split_central_status_changed.h is shipped by third-party
 * modules (prospector / dongle-display) when they are in west.yml, but the event
 * itself is not compiled in without their shields -> undefined reference at link.
 * Connection state is taken from the battery events instead (see batt_get_state). */
#define HAVE_SPLIT_STATUS 0

/* Layer indices — keep in sync with charybdis_layers.h */
#define LY_BASE      0
#define LY_POINTER   1
#define LY_SCROLL    5
#define LY_SNIPING   6
/* Layer 8 is the BOOT service layer (see charybdis.keymap), NOT an auto-mouse layer:
 * it must show up by name in the layer pill. */
#define LY_BOOT      8

/* Mouse state shown by the small pill under the layer name (variant B) */
enum { MM_NONE = 0, MM_MOUSE, MM_SCROLL, MM_SNIPE };

#if defined(LVGL_VERSION_MAJOR) && LVGL_VERSION_MAJOR >= 9
#define OBJ_FLAG_ON(o, f)  lv_obj_add_flag((o), (f))
#define OBJ_FLAG_OFF(o, f) lv_obj_remove_flag((o), (f))
#else
#define OBJ_FLAG_ON(o, f)  lv_obj_add_flag((o), (f))
#define OBJ_FLAG_OFF(o, f) lv_obj_clear_flag((o), (f))
#endif
#define OBJ_SHOW(o) OBJ_FLAG_OFF((o), LV_OBJ_FLAG_HIDDEN)
#define OBJ_HIDE(o) OBJ_FLAG_ON((o), LV_OBJ_FLAG_HIDDEN)

/* ---------- palette (plain 0xRRGGBB) ---------- */
#define COL_BG     0x05080F
#define COL_TRACK  0x1A2438
#define COL_LABEL  0x8C98B0
#define COL_TEXT   0xFFFFFF
#define COL_CYAN   0x00E5FF
#define COL_GREEN  0x2BFF88
#define COL_AMBER  0xFFC400
#define COL_RED    0xFF3B4E
#define COL_VIOLET 0xB388FF
#define COL_ORANGE 0xFF9100
#define COL_PILL   0x2A3A5C /* layer pill background */
#define COL_LOSTBG 0x3A1A22 /* layer pill background while a half is offline */

#define LOW_LEVEL     20
#define MID_LEVEL     45
#define LEVEL_UNKNOWN 255

/* ---------- geometry (240x240 round, centre 120,120) ----------
 * Arc ring: outer r = 112, inner r = 96, so at the vertical middle it
 * occupies x = 8..24 and 216..232. Everything else must stay inside it.
 */
#define ARC_SIZE 224
#define ARC_W    16
#define BAT_DX   50 /* battery column centre, px from screen centre */
#define BAT_W    70 /* fixed label width so text centres on the column */
#define LAYER_BOX_W 164 /* layer pill: fixed size, so a name change never moves anything */
#define LAYER_BOX_H 48

static uint32_t level_color(uint8_t lvl)
{
    return lvl < LOW_LEVEL ? COL_RED : (lvl < MID_LEVEL ? COL_AMBER : COL_GREEN);
}

enum { SIDE_L = 0, SIDE_R = 1 };

/* ---------- state ---------- */
static struct {
    uint8_t level[2];
    bool conn[2];
    int layer;
    const char *layer_label;
    bool caps;
    bool idle;
    int mouse_mode;
} st = {
    .level = {LEVEL_UNKNOWN, LEVEL_UNKNOWN},
    .conn = {false, false},
    .layer = 0,
    .layer_label = NULL,
    .caps = false,
    .idle = false,
    .mouse_mode = MM_NONE,
};

static int side_of(uint8_t source)
{
    int side = source;
#ifdef CONFIG_DONGLE_ROUND_SCREEN_SWAP_SIDES
    side = 1 - side;
#endif
    return (side == SIDE_L || side == SIDE_R) ? side : -1;
}

/* ---------- UI ---------- */
static struct {
    lv_obj_t *scr;
    lv_obj_t *arc[2];
    lv_obj_t *side_cap[2]; /* "L" / "R" above the number */
    lv_obj_t *bat[2];
    lv_obj_t *bar[2][3];
    lv_obj_t *lost_x[2];
    lv_obj_t *layer_cap;
    lv_obj_t *layer_box; /* fixed-size pill holding the layer name */
    lv_obj_t *layer;
    lv_obj_t *mode; /* MOUSE / SCROLL / SNIPE pill */
    lv_obj_t *caps; /* CAPS pill */
    lv_obj_t *idle; /* full-screen idle cover */
    lv_obj_t *cat;  /* animated cat inside it */
} ui;

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color,
                            lv_align_t align, int x, int y)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_align(l, align, x, y);
    return l;
}

/* Label with a fixed width and centred text: sits on a column, never drifts. */
static lv_obj_t *make_col_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int dx,
                                int dy)
{
    lv_obj_t *l = make_label(parent, font, color, LV_ALIGN_CENTER, dx, dy);
    lv_obj_set_width(l, BAT_W);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    return l;
}

/* Text on a rounded filled background (dark text on a bright pill). */
static void style_pill(lv_obj_t *l, uint32_t bg)
{
    lv_obj_set_style_bg_color(l, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(l, 12, 0);
    lv_obj_set_style_pad_hor(l, 12, 0);
    lv_obj_set_style_pad_ver(l, 3, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(COL_BG), 0);
}

/* Thick side arcs: left 135..225 deg, right 315..45 deg (fill from bottom). */
static lv_obj_t *make_arc(lv_obj_t *parent, bool left)
{
    lv_obj_t *a = lv_arc_create(parent);
    lv_obj_set_size(a, ARC_SIZE, ARC_SIZE);
    lv_obj_center(a);
    lv_arc_set_bg_angles(a, left ? 135 : 315, left ? 225 : 45);
    lv_arc_set_angles(a, left ? 135 : 315, left ? 225 : 45);
    lv_arc_set_rotation(a, 0);
    lv_arc_set_mode(a, left ? LV_ARC_MODE_NORMAL : LV_ARC_MODE_REVERSE);
    lv_arc_set_range(a, 0, 100);
    lv_arc_set_value(a, 0);

    lv_obj_remove_style(a, NULL, LV_PART_KNOB);
    OBJ_FLAG_OFF(a, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_set_style_arc_width(a, ARC_W, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, ARC_W, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(COL_TRACK), LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, lv_color_hex(COL_GREEN), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(a, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_INDICATOR);
    return a;
}

static void update_side(int side)
{
    bool conn = st.conn[side];
    uint8_t lvl = st.level[side];

    if (!conn) {
        lv_arc_set_value(ui.arc[side], 0);
        lv_obj_set_style_arc_opa(ui.arc[side], LV_OPA_TRANSP, LV_PART_INDICATOR);
        lv_label_set_text(ui.bat[side], "--%");
        lv_obj_set_style_text_color(ui.bat[side], lv_color_hex(COL_LABEL), 0);
        lv_obj_set_style_text_color(ui.side_cap[side], lv_color_hex(COL_LABEL), 0);
        for (int i = 0; i < 3; i++) {
            OBJ_HIDE(ui.bar[side][i]);
        }
        OBJ_SHOW(ui.lost_x[side]);
        return;
    }

    OBJ_HIDE(ui.lost_x[side]);
    for (int i = 0; i < 3; i++) {
        OBJ_SHOW(ui.bar[side][i]);
    }

    if (lvl == LEVEL_UNKNOWN) {
        lv_arc_set_value(ui.arc[side], 0);
        lv_obj_set_style_arc_opa(ui.arc[side], LV_OPA_TRANSP, LV_PART_INDICATOR);
        lv_label_set_text(ui.bat[side], "--%");
        lv_obj_set_style_text_color(ui.bat[side], lv_color_hex(COL_TEXT), 0);
        lv_obj_set_style_text_color(ui.side_cap[side], lv_color_hex(COL_LABEL), 0);
        return;
    }

    uint32_t c = level_color(lvl);
    lv_arc_set_value(ui.arc[side], lvl);
    lv_obj_set_style_arc_opa(ui.arc[side], LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(ui.arc[side], lv_color_hex(c), LV_PART_INDICATOR);
    lv_label_set_text_fmt(ui.bat[side], "%d%%", lvl);
    lv_obj_set_style_text_color(ui.bat[side], lv_color_hex(c), 0);
    lv_obj_set_style_text_color(ui.side_cap[side], lv_color_hex(COL_LABEL), 0);
}

static const lv_font_t *font_for_len(size_t n)
{
    if (n <= 5) {
        return &lv_font_montserrat_36;
    }
    return n <= 8 ? &lv_font_montserrat_24 : &lv_font_montserrat_18;
}

#if defined(CONFIG_DONGLE_ROUND_SCREEN_IDLE_CAT)
LV_IMAGE_DECLARE(idle_cat_none);
LV_IMAGE_DECLARE(idle_cat_left1);
LV_IMAGE_DECLARE(idle_cat_left2);
LV_IMAGE_DECLARE(idle_cat_right1);
LV_IMAGE_DECLARE(idle_cat_right2);

static const void *cat_frames[] = {
    &idle_cat_left2, &idle_cat_left1, &idle_cat_none,
    &idle_cat_right2, &idle_cat_right1, &idle_cat_none,
};

static void render_idle(void)
{
    if (ui.idle == NULL) {
        return;
    }
    if (st.idle) {
        OBJ_SHOW(ui.idle);
        lv_animimg_start(ui.cat);
    } else {
        lv_anim_delete(ui.cat, NULL);
        OBJ_HIDE(ui.idle);
    }
}
#endif

static void render(void)
{
    if (ui.scr == NULL) {
        return;
    }

    bool lost_l = !st.conn[SIDE_L];
    bool lost_r = !st.conn[SIDE_R];

    /* Touch LVGL only for what really changed: every lv_label_set_text / arc update
     * invalidates its area, and the side arcs' bounding boxes cover the whole screen,
     * so needless updates make the software renderer redraw a lot for nothing. */
    static struct {
        bool valid;
        bool lost_l, lost_r;
        int layer;
        const char *label;
    } hdr;
    static struct {
        bool valid;
        bool conn;
        uint8_t lvl;
    } side_drawn[2];
    static struct {
        bool valid;
        bool on;
    } caps_drawn;
    static struct {
        bool valid;
        int mm;
    } mode_drawn;

    bool hdr_changed = !hdr.valid || hdr.lost_l != lost_l || hdr.lost_r != lost_r ||
                       hdr.layer != st.layer || hdr.label != st.layer_label;
    hdr.valid = true;
    hdr.lost_l = lost_l;
    hdr.lost_r = lost_r;
    hdr.layer = st.layer;
    hdr.label = st.layer_label;

    if (!hdr_changed) {
        /* nothing in the layer pill to redraw */
    } else if (lost_l || lost_r) {
        const char *msg = (lost_l && lost_r) ? "LINK LOST\nL + R"
                        : lost_l             ? "LINK LOST\nLEFT"
                                             : "LINK LOST\nRIGHT";
        lv_obj_set_style_bg_color(ui.layer_box, lv_color_hex(COL_LOSTBG), 0);
        lv_obj_set_style_text_font(ui.layer, &lv_font_montserrat_18, 0);
        lv_label_set_text(ui.layer, msg);
        lv_obj_set_style_text_color(ui.layer, lv_color_hex(COL_RED), 0);
        OBJ_HIDE(ui.layer_cap);
    } else {
        char name[24] = {0};
        const char *label = st.layer_label;
        if (label != NULL && label[0] != '\0') {
            size_t i = 0;
            for (; label[i] != '\0' && i < sizeof(name) - 1; i++) {
                name[i] = (char)toupper((unsigned char)label[i]);
            }
            name[i] = '\0';
        } else {
            snprintf(name, sizeof(name), "%d", st.layer);
        }
        lv_obj_set_style_bg_color(ui.layer_box, lv_color_hex(COL_PILL), 0);
        lv_obj_set_style_text_font(ui.layer, font_for_len(strlen(name)), 0);
        lv_label_set_text(ui.layer, name);
        lv_obj_set_style_text_color(ui.layer, lv_color_hex(COL_TEXT), 0);
        OBJ_SHOW(ui.layer_cap);
    }

    /* Mouse pill: independent of the layer pill above. The auto-mouse layer toggling
     * on every trackball burst only repaints this small pill (~80x22 px). */
    int mm = (lost_l || lost_r) ? MM_NONE : st.mouse_mode;
    if (!mode_drawn.valid || mode_drawn.mm != mm) {
        mode_drawn.valid = true;
        mode_drawn.mm = mm;

        const char *mode = NULL;
        uint32_t mode_col = COL_CYAN;
        if (mm == MM_SCROLL) {
            mode = "SCROLL";
            mode_col = COL_VIOLET;
        } else if (mm == MM_SNIPE) {
            mode = "SNIPE";
            mode_col = COL_ORANGE;
        } else if (mm == MM_MOUSE) {
            mode = "MOUSE";
        }
        if (mode) {
            lv_label_set_text(ui.mode, mode);
            lv_obj_set_style_bg_color(ui.mode, lv_color_hex(mode_col), 0);
            OBJ_SHOW(ui.mode);
        } else {
            OBJ_HIDE(ui.mode);
        }
    }

    for (int i = 0; i < 2; i++) {
        if (!side_drawn[i].valid || side_drawn[i].conn != st.conn[i] ||
            side_drawn[i].lvl != st.level[i]) {
            side_drawn[i].valid = true;
            side_drawn[i].conn = st.conn[i];
            side_drawn[i].lvl = st.level[i];
            update_side(i);
        }
    }

    if (!caps_drawn.valid || caps_drawn.on != st.caps) {
        caps_drawn.valid = true;
        caps_drawn.on = st.caps;
        if (st.caps) {
            OBJ_SHOW(ui.caps);
        } else {
            OBJ_HIDE(ui.caps);
        }
    }
}

/* Deferred drawing: events only mark the state dirty; the screen is redrawn at most
 * once per CONFIG_DONGLE_ROUND_SCREEN_RENDER_DELAY_MS (runs on the display queue,
 * the same one the widget callbacks use, so LVGL is still touched from one thread). */
static void render_work_cb(struct k_work *work)
{
    render();
}
static K_WORK_DELAYABLE_DEFINE(render_dwork, render_work_cb);

static void schedule_render(void)
{
    /* k_work_schedule keeps the earliest pending deadline, so a burst of events
     * (trackball toggling the automouse layer) collapses into one redraw. */
    k_work_schedule_for_queue(zmk_display_work_q(), &render_dwork,
                              K_MSEC(CONFIG_DONGLE_ROUND_SCREEN_RENDER_DELAY_MS));
}

/* ---------- ZMK listeners ---------- */
struct upd_state {
    uint8_t unused;
};

static struct upd_state batt_get_state(const zmk_event_t *eh)
{
    const struct zmk_peripheral_battery_state_changed *ev =
        as_zmk_peripheral_battery_state_changed(eh);
    if (ev != NULL) {
        int side = side_of(ev->source);
        if (side >= 0) {
            if (ev->state_of_charge == 0) {
                /* a half that was switched off is reported as 0%: treat as no link */
                st.conn[side] = false;
                st.level[side] = LEVEL_UNKNOWN;
            } else {
                st.level[side] = ev->state_of_charge;
                st.conn[side] = true;
            }
        }
    }
    return (struct upd_state){0};
}
static void batt_cb(struct upd_state s) { schedule_render(); }
ZMK_DISPLAY_WIDGET_LISTENER(widget_batt, struct upd_state, batt_cb, batt_get_state)
ZMK_SUBSCRIPTION(widget_batt, zmk_peripheral_battery_state_changed);

static bool is_mouse_layer(int idx)
{
    return idx == LY_POINTER || idx == LY_SCROLL || idx == LY_SNIPING;
}

/* The layer pill shows the highest active NON-mouse layer; POINTER (auto-mouse),
 * SCROLL and SNIPING only drive the small mouse pill. */
static struct upd_state layer_get_state(const zmk_event_t *eh)
{
    int base = LY_BASE;
    bool base_found = false;
    bool has_ptr = false, has_scroll = false, has_snipe = false;

    for (int i = ZMK_KEYMAP_LAYERS_LEN - 1; i >= 0; i--) {
        if (!zmk_keymap_layer_active(zmk_keymap_layer_index_to_id(i))) {
            continue;
        }
        if (i == LY_SNIPING) {
            has_snipe = true;
        } else if (i == LY_SCROLL) {
            has_scroll = true;
        } else if (i == LY_POINTER) {
            has_ptr = true;
        } else if (!base_found) {
            base = i;
            base_found = true;
        }
    }

    st.layer = base;
    st.layer_label = zmk_keymap_layer_name(zmk_keymap_layer_index_to_id(base));
    st.mouse_mode = has_snipe ? MM_SNIPE : (has_scroll ? MM_SCROLL : (has_ptr ? MM_MOUSE : MM_NONE));
    return (struct upd_state){0};
}
static void layer_cb(struct upd_state s) { schedule_render(); }
ZMK_DISPLAY_WIDGET_LISTENER(widget_layer, struct upd_state, layer_cb, layer_get_state)
ZMK_SUBSCRIPTION(widget_layer, zmk_layer_state_changed);

static struct upd_state caps_get_state(const zmk_event_t *eh)
{
    zmk_hid_indicators_t ind = zmk_hid_indicators_get_current_profile();
    st.caps = (ind & BIT(1)) != 0;
    return (struct upd_state){0};
}
static void caps_cb(struct upd_state s) { schedule_render(); }
ZMK_DISPLAY_WIDGET_LISTENER(widget_caps, struct upd_state, caps_cb, caps_get_state)
ZMK_SUBSCRIPTION(widget_caps, zmk_hid_indicators_changed);

#if defined(CONFIG_DONGLE_ROUND_SCREEN_IDLE_CAT)
static struct upd_state idle_get_state(const zmk_event_t *eh)
{
    st.idle = (zmk_activity_get_state() != ZMK_ACTIVITY_ACTIVE);
    return (struct upd_state){0};
}
static void idle_cb(struct upd_state s)
{
    render_idle();
}
ZMK_DISPLAY_WIDGET_LISTENER(widget_idle, struct upd_state, idle_cb, idle_get_state)
ZMK_SUBSCRIPTION(widget_idle, zmk_activity_state_changed);
#endif

#if HAVE_SPLIT_STATUS
static struct upd_state conn_get_state(const zmk_event_t *eh)
{
    const struct zmk_split_central_status_changed *ev = as_zmk_split_central_status_changed(eh);
    if (ev != NULL) {
        int side = side_of(ev->slot);
        if (side >= 0) {
            st.conn[side] = ev->connected;
            if (!ev->connected) {
                st.level[side] = LEVEL_UNKNOWN;
            }
        }
    }
    return (struct upd_state){0};
}
static void conn_cb(struct upd_state s) { schedule_render(); }
ZMK_DISPLAY_WIDGET_LISTENER(widget_conn, struct upd_state, conn_cb, conn_get_state)
ZMK_SUBSCRIPTION(widget_conn, zmk_split_central_status_changed);
#endif

#if defined(CONFIG_DONGLE_ROUND_SCREEN_SWAP_BYTES)
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>

#ifndef LV_DRAW_BUF_STRIDE_ALIGN
#define LV_DRAW_BUF_STRIDE_ALIGN 1
#endif

static void swap_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    static const struct device *const dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
    uint16_t w = lv_area_get_width(area);
    uint16_t h = lv_area_get_height(area);
    uint16_t pitch = ROUND_UP(w * 2U, LV_DRAW_BUF_STRIDE_ALIGN) / 2U;
    uint16_t *p = (uint16_t *)px_map;

    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint16_t v = p[y * pitch + x];
            p[y * pitch + x] = (uint16_t)((v << 8) | (v >> 8));
        }
    }

    struct display_buffer_descriptor desc = {
        .buf_size = pitch * 2U * h,
        .width = w,
        .height = h,
        .pitch = pitch,
    };
    display_write(dev, area->x1, area->y1, &desc, px_map);
    lv_display_flush_ready(disp);
}
#endif

lv_obj_t *zmk_display_status_screen(void)
{
#if defined(CONFIG_DONGLE_ROUND_SCREEN_SWAP_BYTES)
    /* Panel wants high byte first; the driver sends LVGL's RGB565 as-is.
     * Replace the flush callback with one that swaps bytes first. */
    lv_display_t *disp = lv_display_get_default();
    if (disp != NULL) {
        lv_display_set_flush_cb(disp, swap_flush_cb);
    }
#endif

    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_border_width(scr, 0, 0);
    OBJ_FLAG_OFF(scr, LV_OBJ_FLAG_SCROLLABLE);

    ui.arc[SIDE_L] = make_arc(scr, true);
    ui.arc[SIDE_R] = make_arc(scr, false);

    /* link bars: 3 ticks per half, bottoms aligned, at the top */
    for (int i = 0; i < 3; i++) {
        int h = 6 + i * 4;
        int y = 22 + (14 - h);

        lv_obj_t *bl = lv_obj_create(scr);
        lv_obj_remove_style_all(bl);
        lv_obj_set_size(bl, 4, h);
        lv_obj_align(bl, LV_ALIGN_TOP_MID, -24 + i * 6, y);
        lv_obj_set_style_bg_color(bl, lv_color_hex(COL_GREEN), 0);
        lv_obj_set_style_bg_opa(bl, LV_OPA_COVER, 0);
        ui.bar[SIDE_L][i] = bl;

        lv_obj_t *br = lv_obj_create(scr);
        lv_obj_remove_style_all(br);
        lv_obj_set_size(br, 4, h);
        lv_obj_align(br, LV_ALIGN_TOP_MID, 12 + i * 6, y);
        lv_obj_set_style_bg_color(br, lv_color_hex(COL_GREEN), 0);
        lv_obj_set_style_bg_opa(br, LV_OPA_COVER, 0);
        ui.bar[SIDE_R][i] = br;
    }

    ui.lost_x[SIDE_L] =
        make_label(scr, &lv_font_montserrat_18, COL_RED, LV_ALIGN_TOP_MID, -18, 18);
    ui.lost_x[SIDE_R] =
        make_label(scr, &lv_font_montserrat_18, COL_RED, LV_ALIGN_TOP_MID, 18, 18);
    lv_label_set_text(ui.lost_x[SIDE_L], "X");
    lv_label_set_text(ui.lost_x[SIDE_R], "X");
    OBJ_HIDE(ui.lost_x[SIDE_L]);
    OBJ_HIDE(ui.lost_x[SIDE_R]);

    /* centre: LAYER caption + big name */
    ui.layer_cap = make_label(scr, &lv_font_montserrat_14, COL_LABEL, LV_ALIGN_CENTER, 0, -58);
    lv_obj_set_style_text_letter_space(ui.layer_cap, 3, 0);
    lv_label_set_text(ui.layer_cap, "LAYER");

    /* layer pill: fixed size; only changes when a deliberate layer changes */
    ui.layer_box = lv_obj_create(scr);
    lv_obj_remove_style_all(ui.layer_box);
    lv_obj_set_size(ui.layer_box, LAYER_BOX_W, LAYER_BOX_H);
    lv_obj_align(ui.layer_box, LV_ALIGN_CENTER, 0, -26);
    lv_obj_set_style_bg_color(ui.layer_box, lv_color_hex(COL_PILL), 0);
    lv_obj_set_style_bg_opa(ui.layer_box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ui.layer_box, 20, 0);
    OBJ_FLAG_OFF(ui.layer_box, LV_OBJ_FLAG_SCROLLABLE);
    OBJ_FLAG_OFF(ui.layer_box, LV_OBJ_FLAG_CLICKABLE);

    ui.layer = make_label(ui.layer_box, &lv_font_montserrat_36, COL_TEXT, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_width(ui.layer, LAYER_BOX_W - 16);
    lv_obj_set_style_text_align(ui.layer, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(ui.layer, LV_LABEL_LONG_DOT);
    lv_label_set_text(ui.layer, "-");

    /* mode pill (MOUSE / SCROLL / SNIPE) */
    ui.mode = make_label(scr, &lv_font_montserrat_14, COL_BG, LV_ALIGN_CENTER, 0, 10);
    style_pill(ui.mode, COL_CYAN);
    lv_label_set_text(ui.mode, "");
    OBJ_HIDE(ui.mode);

    /* L / R battery columns: caption on top, number below, clear of the arcs */
    ui.side_cap[SIDE_L] =
        make_col_label(scr, &lv_font_montserrat_14, COL_LABEL, -BAT_DX, 32);
    lv_label_set_text(ui.side_cap[SIDE_L], "L");
    ui.bat[SIDE_L] = make_col_label(scr, &lv_font_montserrat_18, COL_TEXT, -BAT_DX, 50);
    lv_label_set_text(ui.bat[SIDE_L], "--%");

    ui.side_cap[SIDE_R] = make_col_label(scr, &lv_font_montserrat_14, COL_LABEL, BAT_DX, 32);
    lv_label_set_text(ui.side_cap[SIDE_R], "R");
    ui.bat[SIDE_R] = make_col_label(scr, &lv_font_montserrat_18, COL_TEXT, BAT_DX, 50);
    lv_label_set_text(ui.bat[SIDE_R], "--%");

    /* CAPS pill at the bottom */
    ui.caps = make_label(scr, &lv_font_montserrat_14, COL_BG, LV_ALIGN_CENTER, 0, 80);
    style_pill(ui.caps, COL_AMBER);
    lv_label_set_text(ui.caps, "CAPS");
    OBJ_HIDE(ui.caps);

#if defined(CONFIG_DONGLE_ROUND_SCREEN_IDLE_CAT)
    /* idle cover: black full-screen layer with the tapping cat, created last (on top) */
    ui.idle = lv_obj_create(scr);
    lv_obj_remove_style_all(ui.idle);
    lv_obj_set_size(ui.idle, 240, 240);
    lv_obj_center(ui.idle);
    lv_obj_set_style_bg_color(ui.idle, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(ui.idle, LV_OPA_COVER, 0);
    OBJ_FLAG_OFF(ui.idle, LV_OBJ_FLAG_SCROLLABLE);

    ui.cat = lv_animimg_create(ui.idle);
    lv_animimg_set_src(ui.cat, (const void **)cat_frames, ARRAY_SIZE(cat_frames));
    lv_animimg_set_duration(ui.cat, 1200);
    lv_animimg_set_repeat_count(ui.cat, LV_ANIM_REPEAT_INFINITE);
    lv_obj_align(ui.cat, LV_ALIGN_CENTER, 0, -6);

    lv_obj_t *zz = make_label(ui.idle, &lv_font_montserrat_14, COL_LABEL, LV_ALIGN_CENTER, 0, 62);
    lv_obj_set_style_text_letter_space(zz, 3, 0);
    lv_label_set_text(zz, "IDLE");
    OBJ_HIDE(ui.idle);
#endif

    ui.scr = scr;

    widget_batt_init();
    widget_layer_init();
    widget_caps_init();
#if defined(CONFIG_DONGLE_ROUND_SCREEN_IDLE_CAT)
    widget_idle_init();
#endif
#if HAVE_SPLIT_STATUS
    widget_conn_init();
#endif

    render();
    return scr;
}
