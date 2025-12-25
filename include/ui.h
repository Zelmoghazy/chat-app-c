#ifndef _UI_H_
#define _UI_H_

#include "../include/util.h"
#include "../include/base_graphics.h"
#include "../include/font.h"
#include "../include/arena.h"

#define MAX_BLOCKS          256

/*
    Stuff that we wish to retain between frames
*/
typedef struct 
{
    i32 scroll_start_x, scroll_start_y;
    i32 scroll_x, scroll_y;

    f32 drag_start_x, drag_start_y;

    f32  value;
    bool hover;
    bool clicked;
    bool toggled;
    bool released;
    bool dragging;
    bool resizing;
    bool resize_left, resize_right, resize_top, resize_bottom;
} ui_block_state_t;

typedef struct { char *key; ui_block_state_t value; } ui_block_map_t;

typedef enum
{
    NO_LAYOUT,
    VERTICAL_LAYOUT,
    HORIZONTAL_LAYOUT,
}layout_t;

typedef enum 
{
    HIT_REGION_NONE = 0,
    HIT_REGION_LEFT_EDGE,
    HIT_REGION_RIGHT_EDGE,
    HIT_REGION_TOP_EDGE,
    HIT_REGION_BOTTOM_EDGE,
    HIT_REGION_DRAG_HANDLE,
} hit_region_t;

/*
    a block is the basic unit of all widgets
    it should provide all necessary information 
    required to create more complex widgets
*/
typedef struct ui_block_t
{
    // also used to calculate the ID that is used
    // to uniquely identify the block
    // Ensure that it is unique !
    char *title;

    u32 id;

    // Each block has a single layout option 
    // so its easier to calculate later
    layout_t layout;

    i32 x, y;                    
    i32 w, h;

    // Blocks can be scrolled, so they can contain
    // stuff beyond its dimensions we have to keep track
    // of dimensions on screen as well as its overall capacity
    i32 content_width, content_height;

    i32 child_spacing;
    i32 padding_top, padding_bottom, padding_left, padding_right;
    i32 default_child_height, default_child_width;
    i32 border_width;

    // stuff inside the panel should only be drawn inside the panel
    scissor_region_t scissor_region;

    i32 scroll_start_x, scroll_start_y;
    i32 scroll_x, scroll_y; 
    i32 max_scroll_x, max_scroll_y;
    
    color4_t bg_color;
    color4_t hover_color;
    color4_t border_color;

    // all the possible interactions and states block can have
    // stuff not needed can simply be ignored
    bool enabled;
    bool visible;

    bool hover;

    bool clickable;
    bool clicked;
    bool released;

    bool scrollable;

    bool draggable;
    bool dragging;

    bool resizeable;
    bool resizing;
    bool resize_left, resize_right, resize_top, resize_bottom;

    bool toggleable;
    bool toggled;

    f32 drag_start_x, drag_start_y;

    f32 value;
    f32 min_value;
    f32 max_value;

    /* used to animate each has value from 0->1 */
    f32 hot_anim_t;
    f32 active_anim_t;

    rendered_text_tt text;

    // pass functions to control how the block is rendered
    // and wheter you want to do custom update on it
    void (*custom_render)(struct ui_block_t *block);
    void (*custom_update)(struct ui_block_t *block);

    // if you want to add custom stuff
    void *user_data;
    
    // we want to traverse the tree forward and backward
    struct ui_block_t *parent;
    struct ui_block_t *first;
    struct ui_block_t *next;
    struct ui_block_t *prev;
    struct ui_block_t *last;

    i32 child_count;
    
    bool is_leaf; 
}ui_block_t;

#define IS_CONTAINER(b) (!(b)->is_leaf)
#define IS_LEAF(b) ((b)->is_leaf)

#define LIST_FOR_EACH_UP(pos, head) \
    for ((pos) = (head); (pos) != NULL; (pos) = (pos)->parent)

#define LIST_FOR_EACH_UP_REVERSE(pos, tail) \
    for ((pos) = (tail); (pos) != NULL; (pos) = (pos)->prev)

#define LIST_FOR_EACH_DOWN(pos, head) \
    for ((pos) = (head); (pos) != NULL; (pos) = (pos)->next)

typedef struct
{
    ui_block_t *root_block;
    ui_block_t *current_block;          

    ui_block_t *modal_block;
    u32 modal_active;

    ui_block_t **blocks;
    i32 block_count;

    // flatten the post order
    ui_block_t **layout_order;
    i32 layout_count;

    u32 hot_block_id;
    u32 active_block_id;
} ui_context_t;

#define TEXT_BUFFER_MAX 512

typedef struct 
{
    char buffer[TEXT_BUFFER_MAX];
    i32 buffer_len;
    i32 cursor_pos;

    // ---- 
    i32 selection_start;
    i32 selection_end;

    i32 scroll_offset;
    f64 cursor_blink_timer;
    bool cursor_visible;
    bool focused;

    bool mouse_selecting;

    bool dragging;
    f32 drag_start_x;
}text_edit_state_t;

typedef struct { char *key; text_edit_state_t value; } text_edit_map_t;

typedef struct 
{
    char *label;
    void (*on_select)(void *user_data);
    void *user_data;
    color4_t color;
    color4_t hover_color;
    bool selected;
} radial_menu_item_t;

typedef struct 
{
    radial_layout_t layout;
    radial_menu_item_t *items;  // Dynamic array
    i32 hovered_index;
    i32 selected_index;
    bool active;
} radial_menu_state_t;

typedef struct { char *key; radial_menu_state_t value; } radial_menu_map_t;


void ui_new_frame(ui_context_t *ctx);
ui_block_t* ui_new_block(ui_context_t *ctx, char *title, i32 x, i32 y, u32 width, u32 height, layout_t layout);
void ui_add_child(ui_context_t *ctx, ui_block_t *child);
void ui_set_block_content_size(ui_block_t *block, i32 content_width, i32 content_height);
void ui_block_to_screen_coords(ui_block_t *block, i32 block_x, i32 block_y, i32 *screen_x, i32 *screen_y);
void ui_screen_to_block_coords(ui_block_t *block, i32 screen_x, i32 screen_y, i32 *block_x, i32 *block_y);
void ui_block_abs_pos(ui_block_t *block, i32 *abs_x, i32 *abs_y);
bool ui_point_in_block(ui_block_t *block, i32 screen_x, i32 screen_y);
ui_block_t* ui_block_at_point(ui_context_t *ctx, i32 screen_x, i32 screen_y);
void ui_set_pixel_in_block(ui_block_t *block, i32 block_x, i32 block_y, color4_t color);
void ui_draw_rect_in_block(ui_block_t *block, i32 block_x, i32 block_y, u32 width, u32 height, color4_t color);
void ui_draw_rounded_rect_in_block(ui_block_t *block, i32 block_x, i32 block_y, u32 width, u32 height, color4_t color);
void ui_render_text_in_block(ui_block_t *block);
void ui_draw_block_background(ui_block_t *block);
void ui_scroll_block(ui_block_t *block, i32 delta_x, i32 delta_y);
void ui_handle_mouse_move(ui_context_t *ctx, f32 delta_x, f32 delta_y);
hit_region_t is_in_hit_region(ui_block_t *block, i32 mx, i32 my, rect_t *drag_rect_out) ;
void ui_handle_mouse_button(ui_context_t *ctx);
void ui_handle_scroll(ui_context_t *ctx, f32 scroll_x, f32 scroll_y);
void ui_layout_constraints(ui_block_t *block);
bool is_block_visible(ui_block_t *child, ui_block_t *parent);
void ui_block_layout(ui_context_t *ctx, ui_block_t *block);
void draw_scroll_bar(ui_block_t *block);
void ui_begin_panel(ui_context_t *ctx, char *title, i32 x, i32 y, u32 width, u32 height, layout_t layout);
void ui_update_floating_panel(ui_block_t *block);
void ui_begin_panel_floating(ui_context_t *ctx, char *title, i32 x, i32 y, u32 width, u32 height);
void ui_end_panel(ui_context_t *ctx);
void ui_layout(ui_context_t *ctx);
void ui_render(ui_context_t *ctx);
void ui_update(ui_context_t *ctx);
void ui_block_load_state(ui_block_t *block);
void ui_block_save_state(ui_block_t *block);
void ui_update_block_interaction(ui_block_t *block);
void ui_render_block(ui_block_t *block);
void reset_block_interaction(ui_block_t *block);
void ui_render_checkbox(ui_block_t *block);
bool ui_checkbox(ui_context_t *ctx, char *title);
void ui_render_button(ui_block_t *block);
bool ui_button(ui_context_t *ctx, char *title);
void ui_render_radio(ui_block_t *block);
void ui_radio(ui_context_t *ctx, char *title, i32 *var, i32 val);
void ui_render_slider(ui_block_t *block);
void ui_update_slider(ui_block_t *block); 
f32 ui_slider(ui_context_t *ctx, f32 min, f32 max, char *title);
void ui_begin_modal(ui_context_t *ctx, char *title, i32 width, i32 height);
void ui_render_modal(ui_context_t *ctx);
void ui_update_radial_menu(ui_block_t *block);
void ui_render_radial_menu(ui_block_t *block) ;
void radial_menu_add_item(radial_menu_state_t *menu, char *label, void (*callback)(void*), void *user_data);
radial_menu_map_t *ui_radial_menu(ui_context_t *ctx, char *title, f32 x, f32 y, f32 radius);

void ui_text_edit_update(ui_block_t *block);
void ui_render_text_edit(ui_block_t *block) ;
text_edit_state_t *ui_text_edit(ui_context_t *ctx, char *title, i32 x, i32 y, i32 width, char *initial_text);
void ui_render_text_label (ui_block_t *block);
void ui_text_label(ui_context_t *ctx, char *title, const char *text, i32 x, i32 y, i32 max_width, color4_t bg_color);
void ui_end_frame(ui_context_t *ctx);
ui_block_t *ui_block_find_by_id(ui_context_t *ctx, u32 block_id);
ui_context_t* ui_new_ctx(void);


#endif