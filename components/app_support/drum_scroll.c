#include "drum_scroll.h"

#include <string.h>
#include "drum_rules.h"
#include "esp_heap_caps.h"
#include "src/core/lv_refr_private.h"
#include "src/display/lv_display_private.h"
#include "src/misc/cache/instance/lv_image_cache.h"

#define TALLEST_ENTRY 100
#define SETTLE_MS 100 /* the list may still spring back after the end of a scroll */

/* LVGL can draw the drum itself by transforming the entries, but a frame then takes 84 ms on the
 * board. So while the list moves, a canvas over it shows pictures of the entries, bent by
 * drum_draw(). At rest the real entries show, transformed to the same shape. */
typedef struct {
    uint16_t *pixels;
    int32_t width, height;
} picture_t;

typedef struct {
    lv_obj_t *view, *canvas; /* the canvas exists while the list moves */
    uint16_t *pixels;        /* of the canvas */
    picture_t *pictures;     /* of the entries, made when they come into sight */
    lv_obj_t *first;         /* the first child of the view while the list moves */
    uint32_t count;
    lv_timer_t *settle;
    lv_color_t background;
} drum_t;

/* On the view while the canvas covers it. */
#define MOVING LV_OBJ_FLAG_USER_1

static lv_obj_t *list_of(lv_obj_t *view)
{
    return lv_obj_get_child_count(view) == 1 ? lv_obj_get_child(view, 0) : view;
}

static bool turns(lv_obj_t *view, const lv_obj_t *list)
{
    if (lv_obj_get_scroll_top(view) <= 0 && lv_obj_get_scroll_bottom(view) <= 0) return false;
    const uint32_t count = lv_obj_get_child_count(list);
    for (uint32_t i = 0; i < count; ++i)
        if (lv_obj_get_height(lv_obj_get_child(list, i)) > TALLEST_ENTRY) return false;
    return true;
}

static int offset_of(const lv_area_t *view, const lv_area_t *entry)
{
    return (entry->y1 + entry->y2 + 1) / 2 - (view->y1 + lv_area_get_height(view) / 2);
}

/* A transform only changes the drawing and the touch test. Moving the entries instead would change
 * how far the list can scroll. */
static void put(lv_obj_t *entry, const drum_place_t *place)
{
    const int32_t pivot_x = lv_obj_get_width(entry) / 2, pivot_y = lv_obj_get_height(entry) / 2 + place->pivot_y;
    if (lv_obj_get_style_transform_scale_x(entry, 0) != place->scale_x)
        lv_obj_set_style_transform_scale_x(entry, place->scale_x, 0);
    if (lv_obj_get_style_transform_scale_y(entry, 0) != place->scale_y)
        lv_obj_set_style_transform_scale_y(entry, place->scale_y, 0);
    /* The style of a disabled entry hides this value, so the value itself is compared. */
    lv_style_value_t set;
    if (lv_obj_get_local_style_prop(entry, LV_STYLE_OPA, &set, 0) != LV_STYLE_RES_FOUND || set.num != place->opacity)
        lv_obj_set_style_opa(entry, place->opacity, 0);
    if (place->scale_y == DRUM_SCALE_NONE) return;
    if (lv_obj_get_style_transform_pivot_x(entry, 0) != pivot_x) lv_obj_set_style_transform_pivot_x(entry, pivot_x, 0);
    if (lv_obj_get_style_transform_pivot_y(entry, 0) != pivot_y) lv_obj_set_style_transform_pivot_y(entry, pivot_y, 0);
}

static void put_all(lv_obj_t *view, lv_obj_t *list, bool drum)
{
    lv_area_t area, entry_area;
    lv_obj_get_coords(view, &area);
    const int half_view = lv_area_get_height(&area) / 2;
    const uint32_t count = lv_obj_get_child_count(list);
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *entry = lv_obj_get_child(list, i);
        lv_obj_get_coords(entry, &entry_area);
        const drum_place_t place = drum_place(drum ? offset_of(&area, &entry_area) : 0, half_view);
        put(entry, &place);
    }
}

void drum_scroll_update(lv_obj_t *view)
{
    if (lv_obj_has_flag(view, MOVING)) return;
    lv_obj_update_layout(view);
    lv_obj_t *list = list_of(view);
    put_all(view, list, turns(view, list));
}

static void first_deleted(lv_event_t *e);

static void stop(drum_t *drum)
{
    if (!lv_obj_has_flag(drum->view, MOVING)) return;
    lv_obj_remove_flag(drum->view, MOVING);
    lv_obj_remove_local_style_prop(drum->view, LV_STYLE_OPA_LAYERED, 0);
    lv_timer_pause(drum->settle);
    lv_obj_remove_event_cb_with_user_data(drum->first, first_deleted, drum);
    lv_obj_delete(drum->canvas);
    drum->canvas = NULL;
    heap_caps_free(drum->pixels);
    for (uint32_t i = 0; i < drum->count; ++i) heap_caps_free(drum->pictures[i].pixels);
    heap_caps_free(drum->pictures);
}

/* lv_obj_clean() scrolls the empty view before it reports that the entries are gone. */
static void first_deleted(lv_event_t *e)
{
    stop(lv_event_get_user_data(e));
}

static void settled(lv_timer_t *timer)
{
    drum_t *drum = lv_timer_get_user_data(timer);
    stop(drum);
    drum_scroll_update(drum->view);
}

static lv_color_t background_of(lv_obj_t *obj)
{
    while (lv_obj_get_style_bg_opa(obj, 0) < LV_OPA_COVER && lv_obj_get_parent(obj)) obj = lv_obj_get_parent(obj);
    return lv_obj_get_style_bg_color(obj, 0);
}

static bool start(drum_t *drum)
{
    lv_obj_t *view = drum->view, *list = list_of(view);
    const int32_t width = lv_obj_get_width(view), height = lv_obj_get_height(view);
    /* drum_draw() writes whole rows without a gap between them. */
    if (!turns(view, list) || lv_draw_buf_width_to_stride(width, LV_COLOR_FORMAT_RGB565) != width * 2u) return false;
    drum->count = lv_obj_get_child_count(list);
    drum->pixels = heap_caps_malloc(width * height * 2, MALLOC_CAP_SPIRAM);
    drum->pictures = heap_caps_malloc(drum->count * sizeof(*drum->pictures), MALLOC_CAP_SPIRAM);
    if (!drum->pixels || !drum->pictures) {
        heap_caps_free(drum->pixels);
        heap_caps_free(drum->pictures);
        return false;
    }
    memset(drum->pictures, 0, drum->count * sizeof(*drum->pictures));
    drum->background = background_of(view);
    /* The pictures show the entries flat, and moving transformed ones would only cost time. */
    put_all(view, list, false);
    lv_obj_t *parent = lv_obj_get_parent(view);
    drum->canvas = lv_canvas_create(parent);
    lv_canvas_set_buffer(drum->canvas, drum->pixels, width, height, LV_COLOR_FORMAT_RGB565);
    lv_obj_add_flag(drum->canvas, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_pos(drum->canvas, lv_obj_get_x(view), lv_obj_get_y(view));
    lv_obj_move_to_index(drum->canvas, lv_obj_get_index(view) + 1);
    drum->first = lv_obj_get_child(view, 0);
    lv_obj_add_event_cb(drum->first, first_deleted, LV_EVENT_DELETE, drum);
    /* The covered list stays in place for the finger, but is not drawn. */
    lv_obj_set_style_opa_layered(view, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(view, MOVING);
    return true;
}

/* The canvas is only a means to draw into the picture. */
static uint16_t *picture_of(lv_obj_t *entry, const lv_area_t *area, lv_color_t background)
{
    const int32_t width = lv_area_get_width(area), height = lv_area_get_height(area);
    if (lv_draw_buf_width_to_stride(width, LV_COLOR_FORMAT_RGB565) != width * 2u) return NULL;
    uint16_t *pixels = heap_caps_malloc(width * height * 2, MALLOC_CAP_SPIRAM);
    if (!pixels) return NULL;
    lv_obj_t *canvas = lv_canvas_create(lv_layer_sys());
    lv_obj_add_flag(canvas, LV_OBJ_FLAG_HIDDEN);
    lv_canvas_set_buffer(canvas, pixels, width, height, LV_COLOR_FORMAT_RGB565);
    lv_canvas_fill_bg(canvas, background, LV_OPA_COVER);
    lv_layer_t layer;
    lv_canvas_init_layer(canvas, &layer);
    /* Entries draw at their place on the screen. */
    layer.buf_area = layer._clip_area = layer.phy_clip_area = *area;
    layer.opa = lv_obj_get_style_opa(entry, 0); /* lv_obj_redraw() leaves it out: a disabled entry is dim */
    /* As lv_snapshot does: the display draws the layers of the parts that need their own. Without
     * this lv_canvas_finish_layer() would wait for them forever. */
    lv_display_t *display = lv_obj_get_display(entry), *refreshing = lv_refr_get_disp_refreshing();
    lv_layer_t *head = display->layer_head;
    display->layer_head = &layer;
    lv_refr_set_disp_refreshing(display);
    lv_obj_redraw(&layer, entry);
    lv_canvas_finish_layer(canvas, &layer);
    display->layer_head = head;
    lv_refr_set_disp_refreshing(refreshing);
    lv_obj_delete(canvas);
    return pixels;
}

static void draw(drum_t *drum)
{
    lv_obj_t *list = list_of(drum->view);
    if (lv_obj_get_child_count(list) != drum->count) {
        stop(drum);
        return;
    }
    lv_area_t view, area;
    lv_obj_get_coords(drum->view, &view);
    const int32_t width = lv_area_get_width(&view), height = lv_area_get_height(&view);
    lv_canvas_fill_bg(drum->canvas, drum->background, LV_OPA_COVER);
    const uint16_t background = lv_color_to_u16(drum->background);
    for (uint32_t i = 0; i < drum->count; ++i) {
        lv_obj_t *entry = lv_obj_get_child(list, i);
        if (lv_obj_has_flag(entry, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_obj_get_coords(entry, &area);
        const int offset = offset_of(&view, &area);
        if (drum_place(offset, height / 2).opacity == 0) continue;
        picture_t *kept = &drum->pictures[i];
        /* A new text can change the size of an entry while the list moves. */
        if (kept->width != lv_area_get_width(&area) || kept->height != lv_area_get_height(&area)) {
            heap_caps_free(kept->pixels);
            kept->pixels = NULL;
        }
        if (!kept->pixels) {
            kept->pixels = picture_of(entry, &area, drum->background);
            kept->width = lv_area_get_width(&area);
            kept->height = lv_area_get_height(&area);
        }
        if (!kept->pixels) continue;
        const drum_picture_t picture = {kept->pixels, kept->width, kept->height, area.x1 - view.x1, offset};
        drum_draw(drum->pixels, width, height, &picture, background);
    }
    lv_image_cache_drop(lv_canvas_get_draw_buf(drum->canvas));
    lv_obj_invalidate(drum->canvas);
}

static bool finger_scrolls(const lv_obj_t *view)
{
    lv_indev_t *input = lv_indev_active();
    return input && lv_indev_get_scroll_obj(input) == view;
}

static void event(lv_event_t *e)
{
    drum_t *drum = lv_event_get_user_data(e);
    if (lv_event_get_target_obj(e) != drum->view) return;
    switch (lv_event_get_code(e)) {
    case LV_EVENT_SCROLL:
        if (lv_obj_has_flag(drum->view, MOVING) || (finger_scrolls(drum->view) && start(drum))) {
            lv_timer_pause(drum->settle);
            draw(drum);
        } else {
            drum_scroll_update(drum->view);
        }
        break;
    case LV_EVENT_SCROLL_END:
    case LV_EVENT_INDEV_RESET:
        if (!lv_obj_has_flag(drum->view, MOVING)) break;
        lv_timer_reset(drum->settle);
        lv_timer_resume(drum->settle);
        break;
    case LV_EVENT_CHILD_CREATED:
    case LV_EVENT_CHILD_DELETED:
        stop(drum); /* the pictures are of a list that is gone */
        break;
    case LV_EVENT_DELETE:
        stop(drum);
        lv_timer_delete(drum->settle);
        lv_free(drum);
        break;
    default:
        break;
    }
}

void drum_scroll_attach(lv_obj_t *view)
{
    drum_t *drum = lv_malloc_zeroed(sizeof(*drum));
    if (!drum) return;
    drum->view = view;
    drum->settle = lv_timer_create(settled, SETTLE_MS, drum);
    if (!drum->settle) {
        lv_free(drum);
        return;
    }
    lv_timer_pause(drum->settle);
    lv_obj_add_event_cb(view, event, LV_EVENT_ALL, drum);
    drum_scroll_update(view);
}
