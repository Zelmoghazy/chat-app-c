#include "../include/main.h"
#include "../include/ui.h"

extern context_t gc;

void ui_new_frame(ui_context_t *ctx)
{
    ctx->blocks = ARENA_ALLOC_ZEROED(gc.frame_arena, MAX_BLOCKS, sizeof(ui_block_t*));
    ctx->block_count = 0;

    ctx->layout_order = ARENA_ALLOC_ZEROED(gc.frame_arena, MAX_BLOCKS, sizeof(ui_block_t*));
    ctx->layout_count = 0;
}

/* Create a block with defaults */
ui_block_t* ui_new_block(ui_context_t *ctx, char *title, i32 x, i32 y, u32 width, u32 height, layout_t layout)
{
    if (ctx->block_count >= MAX_BLOCKS){
        fprintf(stderr, "Error : failed to add a new block, exceeded maximum number of blocks");
        return NULL;
    } 
    
    ui_block_t *block = ARENA_ALLOC_ZEROED(gc.frame_arena, 1, sizeof(ui_block_t));
    
    block->id = djb2_hash(title);
    
    // check for duplicates
    for (i32 i = 0; i < ctx->block_count; i++){
        if (ctx->blocks[i]->id == block->id){
            fprintf(stderr, "Error : failed to add a new block, duplicate ID");
            return NULL;
        }
    }

    block->enabled = true;
    block->visible = true;

    block->title = title;
    block->layout = layout;

    block->x = block->scissor_region.x = x;
    block->y = block->scissor_region.y = y;
    block->w = block->scissor_region.w = width;
    block->h = block->scissor_region.h = height;

    block->content_width  = width;
    block->content_height = height;

    block->bg_color = HEX_TO_COLOR4(0x282a36);
    block->border_color = HEX_TO_COLOR4(0x3a3d4e);
    block->hover_color = HEX_TO_COLOR4(0x363948);

    block->border_width = 5;
    block->child_spacing = 15;
    block->padding_top = block->border_width + block->child_spacing;
    block->padding_bottom = block->padding_left = block->padding_right = block->padding_top;

    block->default_child_height = 50;
    block->default_child_width = 20;

    block->text.font = gc.font;
    block->text.string = block->title;
    block->text.color = HEX_TO_COLOR4(0xf8f8f2);

    ctx->blocks[ctx->block_count++] = block;

    /*
        Load any persistent state from previous frame 
     */
    ui_block_load_state(block);

    // if not hot just reset all interaction states
    if(block->id != ctx->hot_block_id)
    {
        block->hover = false;
        block->released = false;
    }

    if(block->id != ctx->active_block_id)
    {
        block->dragging = false;
        block->resizing = false;
        block->clicked = false;
    }
    
    return block;
}

/* 
    parent<=>child<=>child<=>child...
 */
void ui_add_child(ui_context_t *ctx, ui_block_t *child)
{
    child->parent = ctx->current_block;
    child->next = NULL;
    child->prev = NULL;

    // first child
    if (ctx->current_block->first == NULL)
    {
        ctx->current_block->first = child;
        ctx->current_block->last = child;
    }
    else
    {
        child->prev = ctx->current_block->last;
        ctx->current_block->last->next = child;
        ctx->current_block->last = child;
    }
    ctx->current_block->child_count++;

    // leaf nodes just add them to the layout order
    if(IS_LEAF(child)){
        ctx->layout_order[ctx->layout_count++]=child;
    }
}

void ui_set_block_content_size(ui_block_t *block, i32 content_width, i32 content_height)
{
    block->content_width = content_width;
    block->content_height = content_height;
    
    /* 
        Maximum scroll area is the difference between actual content size 
        and the viewport size so that in a sense maximum scroll = all content
    */
    block->max_scroll_x = ClampBot((content_width - block->w), 0);
    block->max_scroll_y = ClampBot((content_height - block->h), 0);
    
    block->scroll_x = Clamp(0, block->scroll_x, block->max_scroll_x);
    block->scroll_y = Clamp(0, block->scroll_y, block->max_scroll_y);
}

/* 
    any drawing inside a block is in a way relative to it
    you dont want to really think about the absolute position
    of a child element you want to just specify its position
    relative to its parent so we have to find a way to make this
    conversion and calculate its screen position when needed
 */
void ui_block_to_screen_coords(ui_block_t *block, i32 block_x, i32 block_y, i32 *screen_x, i32 *screen_y)
{
    if(!block)
    {
        return;
    }
    
    // offset the scroll 
    // *screen_x = block_x - block->scroll_x;
    // *screen_y = block_y - block->scroll_y;
    *screen_x = block_x;
    *screen_y = block_y;
    
    // Walk up the parent chain
    ui_block_t *current = NULL;
    LIST_FOR_EACH_UP(current, block->parent)
    {
        *screen_x += current->x - current->scroll_x;
        *screen_y += current->y - current->scroll_y;
    }
}

void ui_screen_to_block_coords(ui_block_t *block, i32 screen_x, i32 screen_y, i32 *block_x, i32 *block_y)
{
    *block_x = screen_x;
    *block_y = screen_y;
    
    // Walk up the parent chain to subtract parent offsets
    ui_block_t *current = NULL;
    LIST_FOR_EACH_UP(current, block->parent)
    {
        *block_x -= current->x - current->scroll_x;
        *block_y -= current->y - current->scroll_y;
    }
    
    // Add scroll offset
    *block_x += block->scroll_x;
    *block_y += block->scroll_y;
}

/*
    Get the block absolute screen position 
        - take into account its parent scroll (its own scroll irrelevant)
        - take into account if it is dragged or not
 */
void ui_block_abs_pos(ui_block_t *block, i32 *abs_x, i32 *abs_y)
{
    *abs_x = block->x;
    *abs_y = block->y;

    ui_block_t *current = NULL;

    LIST_FOR_EACH_UP(current, block->parent)
    {
        *abs_x += current->x - current->scroll_x;
        *abs_y += current->y - current->scroll_y;
    }
}

bool ui_point_in_block(ui_block_t *block, i32 screen_x, i32 screen_y)
{
    if (!block->visible)
    {
        return false;
    }
    
    i32 abs_x = 0;
    i32 abs_y = 0;

    ui_block_abs_pos(block, &abs_x, &abs_y);

    rect_t block_screen_rect = {
        .x = abs_x,
        .y = abs_y,
        .w = (i32)block->w,
        .h = (i32)block->h
    };

    return inside_rect(screen_x, screen_y, &block_screen_rect);
}

ui_block_t* ui_block_at_point(ui_context_t *ctx, i32 screen_x, i32 screen_y)
{
    // get the child before the parent
    for (i32 i = ctx->block_count - 1; i >= 0; i--) 
    {
        if (ui_point_in_block(ctx->blocks[i], screen_x, screen_y)) {
            return ctx->blocks[i];
        }
    }
    return NULL;
}

void ui_set_pixel_in_block(ui_block_t *block, i32 block_x, i32 block_y, color4_t color)
{
    i32 screen_x, screen_y;
    ui_block_to_screen_coords(block, block_x, block_y, &screen_x, &screen_y);
    set_pixel_scissored(&gc.draw_buffer, screen_x, screen_y, color);
}

void ui_draw_rect_in_block(ui_block_t *block, i32 block_x, i32 block_y, u32 width, u32 height, color4_t color)
{
    i32 screen_x, screen_y;
    ui_block_to_screen_coords(block, block_x, block_y, &screen_x, &screen_y);
    draw_rect_scissored(&gc.draw_buffer, screen_x, screen_y, width, height, color);
}

void ui_draw_rounded_rect_in_block(ui_block_t *block, i32 block_x, i32 block_y, u32 width, u32 height, color4_t color)
{
    i32 screen_x, screen_y;
    ui_block_to_screen_coords(block, block_x, block_y, &screen_x, &screen_y);
    draw_rounded_rect_scissored(&gc.draw_buffer, screen_x, screen_y, width, height, 25, color);
}

void ui_render_text_in_block(ui_block_t *block)
{
    i32 screen_x, screen_y;
    ui_block_to_screen_coords(block, block->text.pos.x, block->text.pos.y, &screen_x, &screen_y);
    
    block->text.pos.x = screen_x;
    block->text.pos.y = screen_y;

    render_text_tt_scissored(&gc.draw_buffer, &block->text);
}

void ui_draw_block_background(ui_block_t *block)
{
    if (!block->visible)
    {
        return;
    }
    
    i32 block_screen_x = 0;
    i32 block_screen_y = 0;

    ui_block_abs_pos(block, &block_screen_x, &block_screen_y);
    
    block->scissor_region.x = block_screen_x;
    block->scissor_region.y = block_screen_y;
    block->scissor_region.w = block->w;  
    block->scissor_region.h = block->h;  

    draw_rect_scissored(&gc.draw_buffer, 
                        block_screen_x, 
                        block_screen_y, 
                        block->w, 
                        block->h, 
                        block->bg_color);

    if(block->draggable || block->resizeable)
    {
        rect_t handle_rect;
        if(is_in_hit_region(block, gc.mouse_x, gc.mouse_y, &handle_rect))
        {
            draw_rect_scissored(&gc.draw_buffer,
                                handle_rect.x,
                                handle_rect.y,
                                handle_rect.w,
                                handle_rect.h,
                                lite(block->bg_color));
        }
    }
    if (block->border_width > 0) 
    {
        draw_rect_scissored(&gc.draw_buffer,
                            block_screen_x,
                            block_screen_y,
                            block->w,
                            block->border_width,
                            block->border_color);
        
        draw_rect_scissored(&gc.draw_buffer,
                            block_screen_x,
                            block_screen_y + block->h - block->border_width,
                            block->w,
                            block->border_width,
                            block->border_color);
        
        draw_rect_scissored(&gc.draw_buffer,
                            block_screen_x,
                            block_screen_y,
                            block->border_width,
                            block->h,
                            block->border_color);
        
        draw_rect_scissored(&gc.draw_buffer,
                            block_screen_x + block->w - block->border_width,
                            block_screen_y,
                            block->border_width,
                            block->h,
                            block->border_color);
    }
}

void ui_scroll_block(ui_block_t *block, i32 delta_x, i32 delta_y)
{
    if (!block->scrollable){
        return;
    }
    
    block->scroll_x += delta_x;
    block->scroll_y += delta_y;
    
    block->scroll_x = Clamp(0, block->scroll_x, block->max_scroll_x);
    block->scroll_y = Clamp(0, block->scroll_y, block->max_scroll_y);

    // save scroll values
    ui_block_map_t *state = shgetp_null(gc.block_map, block->title);
    if(state)
    {
        state->value.scroll_x = block->scroll_x;
        state->value.scroll_y = block->scroll_y;
    }
}

void ui_handle_mouse_move(ui_context_t *ctx, f32 delta_x, f32 delta_y)
{
    (void)delta_x;
    (void)delta_y;

    ui_block_t *target = ui_block_at_point(ctx, (i32)gc.mouse_x, (i32)gc.mouse_y);

    // block interaction not inside the modal block when active
    if (ctx->modal_active && ctx->modal_block) 
    {
        if (!ui_point_in_block(ctx->modal_block, (i32)gc.mouse_x, (i32)gc.mouse_y)) {
            return;
        }
    }
        
    if(target && target->visible)
    {
        ctx->hot_block_id = target->id;

        // was not hot last frame
        if(!target->hover)
        {
            target->hover = true;
            if(!animation_get(target->id, &target->hot_anim_t)){
                animation_start((u64)target->id, 0.0f, 1.0f, 0.2f, EASE_IN_OUT_CUBIC);
            }
        }

        // do custom update if required
        if(target->custom_update)
        {
            target->custom_update(target);
        }
        ui_block_save_state(target);

        glfwSetCursor(gc.window, gc.hand_cursor);
    }
    else
    {
        glfwSetCursor(gc.window, gc.regular_cursor);
        ctx->hot_block_id = 0;
    }
}


hit_region_t is_in_hit_region(ui_block_t *block, i32 mx, i32 my, rect_t *drag_rect_out) 
{
    if (!block->visible) return HIT_REGION_NONE;
    
    i32 ax, ay;
    ui_block_abs_pos(block, &ax, &ay);

    i32 drag_handle_height = block->border_width + block->padding_top;
    i32 resize_width = 10;

    rect_t drag_handle = {.x = ax,.y = ay,.w = block->w,.h = drag_handle_height};
    rect_t left_edge = {.x = ax, .y = ay, .w = resize_width, .h = block->h};
    rect_t right_edge = {.x = ax + block->w - resize_width, .y = ay, .w = resize_width, .h = block->h};
    rect_t top_edge = {.x = ax, .y = ay, .w = block->w, .h = resize_width};
    rect_t bottom_edge = {.x = ax, .y = ay + block->h - resize_width, .w = block->w, .h = resize_width};
    
    if (inside_rect(mx, my, &left_edge)) 
    {
        if (drag_rect_out) {
            *drag_rect_out = left_edge;
        }
        return HIT_REGION_LEFT_EDGE;
    }
    
    if (inside_rect(mx, my, &right_edge)) 
    {
        if (drag_rect_out) {
            *drag_rect_out = right_edge;
        }
        return HIT_REGION_RIGHT_EDGE;
    }
    
    if (inside_rect(mx, my, &top_edge)) 
    {
        if (drag_rect_out) {
            *drag_rect_out = top_edge;
        }
        return HIT_REGION_TOP_EDGE;
    }
    
    if (inside_rect(mx, my, &bottom_edge)) 
    {
        if (drag_rect_out) {
            *drag_rect_out = bottom_edge;
        }
        return HIT_REGION_BOTTOM_EDGE;
    }
    
    if (inside_rect(mx, my, &drag_handle)) 
    {
        if (drag_rect_out) {
            *drag_rect_out = drag_handle;
        }
        return HIT_REGION_DRAG_HANDLE;
    }
    
    return HIT_REGION_NONE;
}

void ui_handle_mouse_button(ui_context_t *ctx)
{
    ui_block_t *target = ui_block_at_point(ctx, (i32)gc.mouse_x, (i32)gc.mouse_y);

    if (target && target->visible)
    {
        if (gc.left_button_down)
        {
            if(target->hover)
            {
                ctx->active_block_id = target->id;

                target->clicked = true;
                printf("Block : %s clicked\n", target->title);

                i32 abs_x, abs_y;
                ui_block_abs_pos(target, &abs_x, &abs_y);

                rect_t drag_rect;
                hit_region_t region = is_in_hit_region(target, gc.mouse_x, gc.mouse_y, &drag_rect);

                switch(region)
                {
                    case HIT_REGION_NONE:
                        break;
                    case HIT_REGION_LEFT_EDGE:
                        if(target->resizeable && !target->resizing)
                        {
                            target->resizing = true;
                            target->resize_left = true;
                            target->drag_start_x = abs_x - gc.mouse_x;
                        }
                        break;
                    case HIT_REGION_RIGHT_EDGE:
                        if(target->resizeable && !target->resizing)
                        {
                            target->resizing = true;
                            target->resize_right = true;
                            target->drag_start_x = (abs_x + target->w) - gc.mouse_x;
                        }
                        break;
                    case HIT_REGION_TOP_EDGE:
                        if(target->resizeable && !target->resizing)
                        {
                            target->resizing = true;
                            target->resize_top = true;
                            target->drag_start_y = abs_y - gc.mouse_y;
                        }
                        break;
                    case HIT_REGION_BOTTOM_EDGE:
                        if(target->resizeable && !target->resizing)
                        {
                            target->resizing = true;
                            target->resize_bottom = true;
                            target->drag_start_y = (abs_y + target->h) - gc.mouse_y;
                        }
                        break;
                    case HIT_REGION_DRAG_HANDLE:
                        if(target->draggable && !target->dragging)
                        {
                            target->dragging = true;
                            target->drag_start_x = abs_x - gc.mouse_x;
                            target->drag_start_y = abs_y - gc.mouse_y;
                        }
                        break;
                }
            }
        }
        else
        {
            // Was clicked and not anymore
            if(ctx->active_block_id == target->id)
            {
                target->released = true;
                printf("Block : %s released\n", target->title);
                if (target->toggleable) {
                    target->toggled = !target->toggled;
                }
            }
            else
            {
                target->released  = false;
            }

            target->clicked = false;
            target->dragging = false;
            target->resizing = false;
            target->resize_left = target->resize_right = false;
            target->resize_top = target->resize_bottom = false;

            ctx->active_block_id = 0;
        }
        
        if (gc.right_button_down) 
        {
        } 
        else 
        {
        }

        ui_block_save_state(target);
    }
    else
    {
        ctx->active_block_id = 0;
    }

}

void ui_handle_scroll(ui_context_t *ctx, f32 scroll_x, f32 scroll_y)
{
    ui_block_t *target = ui_block_at_point(ctx, (i32)gc.mouse_x, (i32)gc.mouse_y);

    if(target && target->visible)
    {
        // traverse upwards until you find a scrollable block
        ui_block_t *current = NULL;
        LIST_FOR_EACH_UP(current, target)
        {
            if (current && current->scrollable) {
                ui_scroll_block(current, (i32)(scroll_x), (i32)(scroll_y));
                // scrolling will change cursor position relative to the blocks
                ui_handle_mouse_move(ctx, 0.0f, 0.0f);
                return;
            }
        }
    }
}

void ui_layout_constraints(ui_block_t *block)
{
    if (block) 
    {
        // leaf blocks nothing to layout
        if(IS_LEAF(block) || !block->first)
            return;

        i32 default_item_height = 0;
        i32 default_item_width = 0;

        f32 text_width = 0;
        f32 text_height = 0;

        switch(block->layout)
        {
            case VERTICAL_LAYOUT:
            {
                // fill the entire block width and use the height in vertical layout
                default_item_width = block->w - block->padding_left - block->padding_right;
                default_item_height = block->default_child_height;

                ui_block_t *child = NULL;
                LIST_FOR_EACH_DOWN(child, block->first)
                {                        
                    if (IS_LEAF(child) && child->text.string){
                        text_height = get_line_height(child->text.font);
                    }
                    // zero dimensions -> default
                    child->w  = (child->w > 0) ? MIN(default_item_width, child->w) : default_item_width;
                    child->h  = (child->h > 0) ? child->h : MAX(default_item_height, text_height);
                }
                break;
            }
            case HORIZONTAL_LAYOUT:
            {
                // fill the entire block height when horizontal layout
                default_item_height = block->h - block->padding_top - block->padding_bottom;
                default_item_width = block->default_child_width;

                ui_block_t *child = NULL;
                LIST_FOR_EACH_DOWN(child,block->first)
                {
                    if (IS_LEAF(child) && child->text.string){
                        text_width = get_string_width(child->text.font, child->text.string);
                    }
                    child->h = (child->h > 0) ? MIN(child->h, default_item_height) : default_item_height;  
                    child->w = (child->w > 0) ? child->w : MAX(default_item_width,text_width);
                }

                break;
            }
            case NO_LAYOUT:
                break;
        }
    }
}

bool is_block_visible(ui_block_t *child, ui_block_t *parent)
{
    if(!parent || !child)
        return true;

    i32 abs_x, abs_y;
    ui_block_abs_pos(child, &abs_x, &abs_y);

    rect_t child_rect = {
        .x = abs_x,
        .y = abs_y,
        .w = child->w,
        .h = child->h
    };

    ui_block_abs_pos(parent, &abs_x, &abs_y);
    rect_t parent_scissor = {
        .x = abs_x,
        .y = abs_y,
        .w = parent->w,
        .h = parent->h
    };

    rect_t intersection = intersect_rects(&child_rect, &parent_scissor);

    return (intersection.x || intersection.y || intersection.w || intersection.h);
}

void ui_block_layout(ui_context_t *ctx, ui_block_t *block)
{
    if (block) 
    {
        // leaf blocks nothing to layout
        if(IS_LEAF(block) || !block->first)
            return;

        const i32 item_spacing = block->child_spacing;
        const i32 padding_top = block->padding_top;
        const i32 padding_bottom = block->padding_bottom;
        const i32 padding_left = block->padding_left;
        const i32 padding_right = block->padding_right;

        i32 default_item_height = block->default_child_height;
        i32 default_item_width = block->default_child_width;

        i32 content_height = 0;
        i32 content_width = 0;

        switch(block->layout)
        {
            case VERTICAL_LAYOUT:
            {
                /* 
                    First pass calculate the size of the content
                 */
                ui_block_t *child = NULL;
                LIST_FOR_EACH_DOWN(child, block->first)
                {
                    i32 child_width  = child->w;
                    i32 child_height = child->h;

                    content_width = MAX(child_width, content_width);
                    content_height += child_height;
                    
                    if (child->next) {
                        content_height += item_spacing;
                    }
                }

                content_height += padding_top + padding_bottom;
                content_width += padding_left + padding_right;

                i32 current_y = padding_top;
                i32 base_x = padding_left;

                /* 
                    Second pass position stuff in the right place
                 */
                child = NULL;
                LIST_FOR_EACH_DOWN(child,block->first)
                {
                    child->x = base_x + child->x;
                    child->y = current_y;
                    
                    // Only leaf block can have a text item
                    if (IS_LEAF(child) && child->text.string)
                    {
                        f32 text_width = get_string_width(child->text.font, child->text.string);
                        f32 text_height = get_line_height(child->text.font);
                        
                        i32 center_x = (base_x + (child->w - text_width)/2);
                        i32 center_y = current_y + (default_item_height-text_height)/2;

                        child->text.pos.x =
                            center_x < 0 ? child->x + 10 : center_x;
                        child->text.pos.y = center_y < 0 ? current_y + 10 : center_y;
                    }

                    current_y += child->h + item_spacing;
                }
                break;
            }
            case HORIZONTAL_LAYOUT:
            {
                ui_block_t *child = NULL;
                LIST_FOR_EACH_DOWN(child,block->first)
                {
                    i32 child_width  = child->w;
                    i32 child_height = child->h;  

                    content_width += child_width;
                    content_height = MAX(child_height, content_height);

                    if (child->next) {
                        content_width += item_spacing;
                    }
                }

                content_height += padding_top + padding_bottom;
                content_width += padding_left + padding_right;

                i32 current_x = padding_left;
                i32 base_y = padding_top;

                /* 
                    Second pass position stuff in the right place
                 */
                child = NULL;
                LIST_FOR_EACH_DOWN(child,block->first)
                {
                    child->x = current_x;
                    child->y = base_y;

                    if (IS_LEAF(child) && child->text.string)
                    {
                        f32 text_width = get_string_width(child->text.font, child->text.string);
                        f32 text_height = get_line_height(child->text.font);

                        child->text.pos.x = current_x + (child->w - text_width)/2;
                        child->text.pos.y = base_y + (default_item_height-text_height)/2;
                    }

                    current_x += child->w + item_spacing;
                }

                break;
            }
            case NO_LAYOUT:
                break;
        }

        ui_set_block_content_size(block, content_width, content_height);
    }
}

void draw_scroll_bar(ui_block_t *block)
{
    if (block->max_scroll_y <= 0) {
        return;
    }
    
    i32 gap = block->border_width * 4;
    i32 scroll_thumb_width = block->border_width * 2;
    
    i32 scroll_bar_x = block->x + block->w - gap + block->border_width;
    
    i32 content_height = block->max_scroll_y + block->h;

    if (content_height <= 0){
        return;
    }
    
    f32 visible_ratio = Clamp(((f32)block->h / (f32)content_height), 0.1f, 1.0f);
    
    i32 scroll_thumb_height = (i32)(block->h * visible_ratio);
    scroll_thumb_height = MAX(scroll_thumb_height, scroll_thumb_width * 2);

    i32 scroll_bar_min_y = block->y;
    i32 scroll_bar_max_y = scroll_bar_min_y + block->h - scroll_thumb_height;
    
    f32 scroll_bar_ratio = fabsf((f32)(block->scroll_y)/(f32)(block->max_scroll_y));

    i32 scroll_bar_y = LERP_F32(scroll_bar_min_y, scroll_bar_max_y, scroll_bar_ratio);
    
    ui_draw_rect_in_block(block, scroll_bar_x, scroll_bar_y, scroll_thumb_width, scroll_thumb_height, HEX_TO_COLOR4(0x525356));
}

void ui_begin_panel(ui_context_t *ctx, char *title, i32 x, i32 y, u32 width, u32 height, layout_t layout)
{
    ui_block_t *panel = CHECK_PTR(ui_new_block(ctx, title, x, y, width, height, layout));

    if(!panel){
        return;
    }

    panel->is_leaf = false;
    panel->scrollable = true;

    if(ctx->current_block)
    {
        ui_add_child(ctx, panel);
    }
    ctx->current_block = panel;
}

void ui_update_floating_panel(ui_block_t *block)
{
    static bool first_update = true;
    static rect_t new_pos ={0};

    if(first_update){
        new_pos.x = block->x;
        new_pos.y = block->y;
        new_pos.w = block->w;
        new_pos.h = block->h;
        first_update=false;
    }

    if(block->id && gc.ui_ctx->active_block_id)
    {
        if(block->dragging)
        {   
            new_pos.x = (f32)gc.mouse_x + block->drag_start_x;
            new_pos.y = (f32)gc.mouse_y + block->drag_start_y;
        }
        if (block->resizing)
        {
            if (block->resize_left) {
                i32 delta = gc.mouse_x + block->drag_start_x - new_pos.x;
                new_pos.x += delta;
                new_pos.w -= delta;
            }
            if (block->resize_right) {
                new_pos.w = gc.mouse_x + block->drag_start_x - new_pos.x;
            }
            if (block->resize_top) {
                i32 delta = gc.mouse_y + block->drag_start_y - new_pos.y;
                new_pos.y += delta;
                new_pos.h -= delta;
            }
            if (block->resize_bottom) {
                new_pos.h = gc.mouse_y + block->drag_start_y - new_pos.y;
            }
            
            if (new_pos.w < 100) new_pos.w = 100;
            if (new_pos.h < 100) new_pos.h = 100;
        }
    }

    block->x=new_pos.x;
    block->y=new_pos.y;
    block->w=new_pos.w;
    block->h=new_pos.h;
}

void ui_begin_panel_floating(ui_context_t *ctx, char *title, i32 x, i32 y, u32 width, u32 height)
{
    ui_block_t *panel = CHECK_PTR(ui_new_block(ctx, title, x, y, width, height, NO_LAYOUT));

    if(!panel){
        return;
    }

    panel->is_leaf    = false;
    panel->scrollable = true;
    panel->draggable  = true;
    panel->resizeable = true;

    panel->custom_update = ui_update_floating_panel;

    if(ctx->current_block)
    {
        ui_add_child(ctx, panel);
    }
    ctx->current_block = panel;
}

void ui_end_panel(ui_context_t *ctx)
{
    ctx->layout_order[ctx->layout_count++] = ctx->current_block;
    ctx->current_block = ctx->current_block->parent;
}

void ui_layout(ui_context_t *ctx)
{
    for (i32 i = ctx->layout_count - 1; i >= 0; i--)
    {
        ui_block_t *block = ctx->layout_order[i];
        ui_layout_constraints(block);
    }

    for (i32 i = 0; i < ctx->layout_count; i++)
    {
        ui_block_t *block = ctx->layout_order[i];
        ui_block_layout(ctx, block); 
    }

    /* Mark non-visible blocks */
    for (i32 i = ctx->layout_count - 1; i >= 0; i--)
    {
        ui_block_t *block = ctx->layout_order[i];
        
        if (!block->parent) {
            block->visible = true;
            continue;
        }
        
        block->visible = true;
        
        ui_block_t *ancestor;
        LIST_FOR_EACH_UP(ancestor, block->parent)
        {
            if (!ancestor->visible) {
                block->visible = false;
                break;
            }
            
            if (!is_block_visible(block, ancestor)) {
                block->visible = false;
                break;
            }
        }
    }
}

void ui_update(ui_context_t *ctx)
{
    if(gc.mouse_move)
    {
        ui_handle_mouse_move(ctx, gc.mouse_xoffs, gc.mouse_yoffs);
        gc.mouse_move = false;
        gc.mouse_xoffs=0;
        gc.mouse_yoffs=0;
    }

    if(gc.scroll)
    {
        ui_handle_scroll(ctx, gc.scroll_x, -gc.scroll_y);
        gc.scroll = false;
        gc.scroll_x = 0;
        gc.scroll_y = 0;
    }

    if(gc.mouse_btn)
    {
        ui_handle_mouse_button(ctx);
        gc.mouse_btn = false;
    }
}

void ui_render(ui_context_t *ctx)
{
    for (i32 i = 0; i < ctx->block_count; i++)
    {
        if (ctx->blocks[i]->parent == NULL)
        {
            ui_render_block(ctx->blocks[i]);
        }
    }
    // always rendered last
    ui_render_modal(ctx);
}

void ui_block_load_state(ui_block_t *block)
{
    ui_block_map_t *state = shgetp_null(gc.block_map, block->title);

    if(state)
    {
        block->value = state->value.value;
        block->hover = state->value.hover;
        block->clicked = state->value.clicked;
        block->toggled = state->value.toggled;
        block->released = state->value.released;
        block->dragging = state->value.dragging;
        block->resizing = state->value.resizing;
        block->resize_left = state->value.resize_left;
        block->resize_right = state->value.resize_right;
        block->resize_top = state->value.resize_top;
        block->resize_bottom = state->value.resize_bottom;
        block->drag_start_x = state->value.drag_start_x; 
        block->drag_start_y = state->value.drag_start_y;
        block->scroll_y = state->value.scroll_y;
        block->scroll_x = state->value.scroll_x;
    }
    else
    {
        ui_block_state_t state = {0};
        shput(gc.block_map, block->title, state);
    }
}

void ui_block_save_state(ui_block_t *block)
{
    ui_block_state_t state = {
        .value = block->value,
        .hover = block->hover,
        .clicked = block->clicked,
        .toggled = block->toggled,
        .released = block->released,
        .dragging = block->dragging,
        .resizing   = block->resizing,
        .resize_left = block->resize_left,
        .resize_right = block->resize_right,
        .resize_top   = block->resize_top,
        .resize_bottom = block->resize_bottom,
        .drag_start_x = block->drag_start_x,
        .drag_start_y = block->drag_start_y,
        .scroll_y = block->scroll_y,
        .scroll_x = block->scroll_x,
    };

    shput(gc.block_map, block->title, state);
}

void ui_update_block_interaction(ui_block_t *block)
{
    if (!block->enabled) 
    {
        return;
    }

    if (block->custom_update) 
    {
        block->custom_update(block);
    }

    ui_block_save_state(block);
}

void ui_render_block(ui_block_t *block)
{
    if(!block || !block->visible){
        return;
    }
    
    ui_update_block_interaction(block);

    if (block->custom_render) 
    {
        block->custom_render(block);
    }
    else
    {
        // default way to render a block
        if(IS_CONTAINER(block))
        {
            ui_draw_block_background(block);
        }
        else
        {
            color4_t color = block->hover?block->hover_color:block->bg_color;
            ui_draw_rect_in_block(block, block->x, block->y, block->w, block->h, color);
            if (block->text.string) {
                ui_render_text_in_block(block);
            }
        }
    }

    push_scissor(block->scissor_region.x + block->border_width,
                block->scissor_region.y + block->border_width,
                block->scissor_region.w - 2 * block->border_width,
                block->scissor_region.h - 2 *  block->border_width);


        ui_block_t *child = NULL;
        LIST_FOR_EACH_DOWN(child, block->first)
        {
            ui_render_block(child);
        }

        if(block->scrollable)
        {
            draw_scroll_bar(block);
        }
    pop_scissor();
}

void reset_block_interaction(ui_block_t *block)
{
    block->hover = false;
    // block->released = false;
    // block->clicked = false;
}

/* -------------- Checkbox Widget Stuff -------------- */

void ui_render_checkbox(ui_block_t *block)
{
    color4_t color = block->hover?block->hover_color:block->bg_color;

    ui_draw_rect_in_block(block, block->x, block->y, block->w, block->h, color);

    i32 box_size = 20;
    i32 box_x = block->x + 10;
    i32 box_y = block->y + ((block->h - box_size)/2);

    color4_t box_color = {200, 200, 200, 255};
    ui_draw_rect_in_block(block, box_x, box_y, box_size, box_size, box_color);

    if (block->toggled) 
    {
        i32 padding = 4;
        color4_t check_color = {100, 200, 100, 255};
        ui_draw_rect_in_block(block, 
                          box_x + padding, 
                          box_y + padding,
                          box_size - padding * 2, 
                          box_size - padding * 2,
                          check_color);
    }
    
    if (block->text.string) 
    {
        block->text.pos.x = box_x + box_size + 10;
        block->text.pos.y = block->y + (block->h - get_line_height(block->text.font)) / 2;
        ui_render_text_in_block(block);

        rendered_text_tt icon = {
            .font = gc.icon_font,
            .pos = {.x = block->text.pos.x+get_string_width(gc.font, block->text.string)+10, .y = block->text.pos.y},
            .color = {.r = 255, .g = 184, .b = 108, .a = 255},
            .string = EDIT_ICON
        };

        render_string_unicode(&gc.draw_buffer, &icon);
    }
}

bool ui_checkbox(ui_context_t *ctx, char *title)
{
    
    ui_block_t *checkbox = CHECK_PTR(ui_new_block(ctx, title, 0, 0, 0, 40, NO_LAYOUT));

    checkbox->is_leaf = true;
    checkbox->clickable = true;
    checkbox->toggleable = true;

    checkbox->bg_color = HEX_TO_COLOR4(0x47a777);
    checkbox->hover_color = lite(HEX_TO_COLOR4(0x47a777));
    checkbox->custom_render = ui_render_checkbox;
    
    ui_add_child(ctx, checkbox);

    return checkbox->toggled;
}

/* -------------- Button Widget Stuff -------------- */

void ui_render_button(ui_block_t *block)
{
    // color4_t color = block->hover?block->hover_color:block->bg_color;
    color4_t color = color4_lerp(block->bg_color,HEX_TO_COLOR4(0x47c179), block->hot_anim_t);

    ui_draw_rounded_rect_in_block(block, block->x, block->y, block->w, block->h, color);
    ui_render_text_in_block(block);
}

bool ui_button(ui_context_t *ctx, char *title)
{
    if (!ctx->current_block) return false;
    
    ui_block_t *button = CHECK_PTR(ui_new_block(ctx, title, 0,0,0,0,NO_LAYOUT));

    button->is_leaf = true;
    button->clickable = true;

    button->bg_color = HEX_TO_COLOR4(0xbd93f9);
    button->hover_color = lite(HEX_TO_COLOR4(0xbd93f9));
    button->custom_render = ui_render_button;

    if(!animation_get(button->id, &button->hot_anim_t))
    {
        button->hot_anim_t = button->hover;
    }

    bool release = button->released;

    if(release){
        button->released = false;
    }

    ui_add_child(ctx, button);

    return release;
}

/* -------------- Radio Button Widget Stuff -------------- */

void ui_render_radio(ui_block_t *block)
{
    color4_t color = block->hover?block->hover_color:block->bg_color;

    ui_draw_rect_in_block(block, block->x, block->y, block->w, block->h, color);

    bool selected = block->user_data;

    i32 box_size = 20;
    i32 box_x = block->x + 10;
    i32 box_y = block->y + ((block->h - box_size)/2);


    color4_t box_color = {200, 200, 200, 255};
    ui_draw_rect_in_block(block, box_x, box_y, box_size, box_size, box_color);

    if (selected) 
    {
        i32 padding = 4;
        color4_t check_color = {100, 200, 100, 255};
        ui_draw_rect_in_block(block, 
                          box_x + padding, 
                          box_y + padding,
                          box_size - padding * 2, 
                          box_size - padding * 2,
                          check_color);
    }
    
    // Draw label to the right
    if (block->text.string) 
    {
        block->text.pos.x = box_x + box_size + 10;
        block->text.pos.y = block->y + (block->h - get_line_height(block->text.font)) / 2;
        ui_render_text_in_block(block);
        
        /*         
        if (selected)
        {
            rendered_text_tt icon = {
                .font = gc.icon_font,
                .pos = {.x = block->text.pos.x+get_string_width(gc.font, block->text.string)+10, .y = block->text.pos.y},
                .color = HEX_TO_COLOR4(0xe7f8f2),
                .string = CHECK_ICON
            };
            render_string_unicode(&gc.draw_buffer, &icon);
        } */
    }
}

void ui_radio(ui_context_t *ctx, char *title, i32 *var, i32 val)
{
    ui_block_t *radio = CHECK_PTR(ui_new_block(ctx, title, 0, 0, 0, 40, NO_LAYOUT));

    radio->is_leaf = true;
    radio->clickable = true;
    radio->toggleable = true;

    radio->user_data = (void *)(intptr_t)(*var == val ? 1 : 0);

    radio->bg_color = HEX_TO_COLOR4(0xf378c6);
    radio->hover_color = lite(HEX_TO_COLOR4(0xf378c6));
    radio->custom_render = ui_render_radio;

    ui_add_child(ctx, radio);

    if(radio->clicked)
    {
        *var = val;
    }
}

/* -------------- Slider Widget stuff -------------- */

void ui_render_slider(ui_block_t *block)
{
    ui_draw_rect_in_block(block, block->x, block->y, block->w, block->h, block->bg_color);
    
    i32 track_height = 4;
    i32 track_y = block->y + (block->h - track_height) / 2;

    f32 normalized = NORMALIZE(block->value, block->min_value, block->max_value);
    i32 handle_x = block->x + (i32)(normalized * block->w);
    i32 handle_y = block->y + block->h / 2;
    i32 handle_size = 16;

    ui_draw_rect_in_block(block, block->x, track_y, handle_x-handle_size, track_height, HEX_TO_COLOR4(0x6200ee));
    ui_draw_rect_in_block(block, block->x+handle_x-handle_size, track_y, block->w-handle_x, track_height, HEX_TO_COLOR4(0xcab6e6));
    
    color4_t handle_color = block->clicked ?  HEX_TO_COLOR4(0x6200ee) : dark(HEX_TO_COLOR4(0x6200ee));

    i32 screen_x, screen_y;
    ui_block_to_screen_coords(block, handle_x, handle_y, &screen_x, &screen_y);
    
    rect_t handle = {
        screen_x-handle_size/2.0f,screen_y-handle_size/2.0f,handle_size, handle_size
    };

    if(inside_rect(gc.mouse_x, gc.mouse_y, &handle))
    {
        handle_color =  HEX_TO_COLOR4(0x3149c7);
    }

    draw_circle_filled_aa(&gc.draw_buffer, screen_x, screen_y, handle_size/2.0, handle_color);
    // draw_rounded_rect_scissored(&gc.draw_buffer, screen_x, screen_y, handle_size, handle_size*2, 25, handle_color);

    
    if (block->text.string) {
        // render_text_in_block(block);
    }
}

void ui_update_slider(ui_block_t *block) 
{
    block->value = block->value < block->min_value?block->min_value:block->value;
    
    if(block->id != gc.ui_ctx->active_block_id)
    {
        block->clicked = false;
        return;
    }

    if(block->clicked)
    {
        i32 abs_x, abs_y;
        ui_block_abs_pos(block, &abs_x, &abs_y);
        
        f32 normalized = ((f32)gc.mouse_x - abs_x) / (f32)block->w;
        normalized = Clamp(0.0f, normalized, 1.0f);
        
        block->value = LERP_F32(block->min_value, block->max_value, normalized);
    }

}

f32 ui_slider(ui_context_t *ctx, f32 min, f32 max, char *title)
{
    ui_block_t *slider = CHECK_PTR(ui_new_block(ctx, title, 0, 0, 0, 40, NO_LAYOUT));

    slider->is_leaf = true;
    slider->clickable = true;
    slider->toggleable = true;
    slider->draggable = true;
    
    slider->min_value = min;
    slider->max_value = max;

    slider->bg_color = HEX_TO_COLOR4(0xbd93f9);
    slider->hover_color = lite(HEX_TO_COLOR4(0xbd93f9));

    slider->custom_render = ui_render_slider;
    slider->custom_update = ui_update_slider;

    ui_add_child(ctx, slider);

    return slider->value;
}

/* -------------- Modal Widget stuff -------------- */

void ui_begin_modal(ui_context_t *ctx, char *title, i32 width, i32 height)
{
    i32 x = (gc.screen_width - width) / 2;
    i32 y = (gc.screen_height - height) / 2;
    
    ui_block_t *modal = CHECK_PTR(ui_new_block(ctx, title, x, y, width, height, VERTICAL_LAYOUT));
    
    modal->is_leaf = false;
    modal->scrollable = false;
    
    // Make it visually distinct
    modal->bg_color = HEX_TO_COLOR4(0x2e3440);
    modal->border_width = 2;
    modal->border_color = HEX_TO_COLOR4(0x88c0d0);
    
    ctx->modal_block  = modal;
    ctx->modal_active = true;

    ctx->current_block = modal;
}

void ui_render_modal(ui_context_t *ctx)
{
    if (ctx->modal_active && ctx->modal_block)
    {
        color4_t dim_color = {0, 0, 0, 180};
        draw_rect_solid_wh(&gc.draw_buffer, 0, 0, 
                          gc.screen_width, gc.screen_height, 
                          dim_color);
        
        ui_render_block(ctx->modal_block);
    }
}

/* -------------- Radial menu stuff -------------- */


radial_menu_map_t *g_radial_menu_map = NULL;

void ui_update_radial_menu(ui_block_t *block) 
{
    radial_menu_map_t *map_entry = shgetp_null(g_radial_menu_map, block->title);
    if (!map_entry) return;
    
    radial_menu_state_t *menu = &map_entry->value;
    if (!menu->active) return;
    
    i32 abs_x, abs_y;
    ui_block_abs_pos(block, &abs_x, &abs_y);
    
    menu->layout.center_x = abs_x + block->w / 2.0f;
    menu->layout.center_y = abs_y + block->h / 2.0f;
    
    f32 mouse_x = (f32)gc.mouse_x;
    f32 mouse_y = (f32)gc.mouse_y;
    
    menu->hovered_index = -1;
    
    for (i32 i = 0; i < arrlen(menu->items); i++) 
    {
        radial_segment_t seg = radial_get_segment(&menu->layout, i, 1.0f);
        
        if (point_in_radial_segment(mouse_x, mouse_y, &menu->layout, &seg)) 
        {
            menu->hovered_index = i;
            break;
        }
    }

    bool release = block->released;

    if(release){
        block->released = false;
    }
    
    if (release && menu->hovered_index >= 0) 
    {
        menu->selected_index = menu->hovered_index;
        
        radial_menu_item_t *item = &menu->items[menu->selected_index];
        item->selected = true;
        
        if (item->on_select) {
            item->on_select(item->user_data);
        }
        
    }
}

void ui_render_radial_menu(ui_block_t *block) 
{
    radial_menu_map_t *map_entry = shgetp_null(g_radial_menu_map, block->title);
    if (!map_entry) return;
    
    radial_menu_state_t *menu = &map_entry->value;
    if (!menu->active) return;
    
    for (i32 i = 0; i < arrlen(menu->items); i++) 
    {
        radial_menu_item_t *item = &menu->items[i];
        radial_segment_t seg = radial_get_segment(&menu->layout, i, 1.0f);
        
        color4_t color = item->color;
        if (i == menu->hovered_index) 
        {
            color = item->hover_color;
        }
        if (i == menu->selected_index) 
        {
            color = lite(color);
        }
        
        draw_radial_segment_filled(&gc.draw_buffer, &menu->layout, &seg, color);
        
        if (item->label) 
        {
            f32 mid_angle = (seg.angle_start + seg.angle_end) / 2.0f;
            f32 mid_radius = (seg.inner_radius + seg.outer_radius) / 2.0f;
            
            polar_t text_pos = { .radius = mid_radius, .angle = mid_angle };
            f32 text_x, text_y;
            polar_to_cartesian(text_pos, menu->layout.center_x, menu->layout.center_y,
                              menu->layout.scale_x, menu->layout.scale_y,
                              &text_x, &text_y);
            
            f32 text_width = get_string_width(block->text.font, item->label);
            f32 text_height = get_line_height(block->text.font);
            
            rendered_text_tt icon = {
                .font = gc.icon_font,
                .pos = {.x = text_x-10, .y = text_y-10},
                .color = HEX_TO_COLOR4(0xe7f8f2),
                .string = NOTE_ICON
            };
            render_string_unicode(&gc.draw_buffer, &icon);
        }
    }
}

void radial_menu_add_item(radial_menu_state_t *menu, char *label, void (*callback)(void*), void *user_data) 
{
    radial_menu_item_t item = {
        .label = label,
        .on_select = callback,
        .user_data = user_data,
        .color = {80, 80, 120, 255},
        .hover_color = {120, 120, 180, 255},
        .selected = false
    };
    
    arrput(menu->items, item);
    menu->layout.num_segments = arrlen(menu->items);
}

radial_menu_map_t *ui_radial_menu(ui_context_t *ctx, char *title, f32 x, f32 y, f32 radius)
{
    radial_menu_map_t *map_entry = shgetp_null(g_radial_menu_map, title);
    if (!map_entry) 
    {
        radial_menu_state_t state = {
            .layout = {
                .center_x = x,
                .center_y = y,
                .scale_x = 1.0f,
                .scale_y = 1.0f,
                .num_segments = 0,
                .inner_radius = radius * 0.3f,
                .outer_radius = radius,
                .rotation = -M_PI / 2.0f, 
                .gap_factor = 0.1f
            },
            .items = NULL,
            .hovered_index = -1,
            .selected_index = -1,
            .active = true
        };
        shput(g_radial_menu_map, title, state);
    }

    ui_block_t *radial = CHECK_PTR(ui_new_block(ctx, title, x - radius, y - radius, radius * 2, radius * 2, NO_LAYOUT));

    radial->is_leaf = true;
    radial->clickable = true;
    radial->toggleable = true;
    radial->draggable = true;
    
    radial->bg_color = HEX_TO_COLOR4(0xbd93f9);
    radial->hover_color = lite(HEX_TO_COLOR4(0xbd93f9));

    radial->custom_render = ui_render_radial_menu;
    radial->custom_update = ui_update_radial_menu;

    ui_add_child(ctx, radial);

    return map_entry;
} 

/* -------------- Text Edit Widget Stuff -------------- */

static void buffer_ripple_remove(text_edit_state_t *state, size_t position, size_t count) 
{
    memmove(&state->buffer[position], &state->buffer[position + count], 
            state->buffer_len - (position + count));
    state->buffer_len -= count;
}

static void buffer_ripple_remove_slice(text_edit_state_t* state, size_t start, size_t end) 
{
    buffer_ripple_remove(state, start, end - start);
}

static void buffer_ripple_remove_char(text_edit_state_t* state, size_t position) 
{
    buffer_ripple_remove(state, position, 1);
}

static void buffer_make_room(text_edit_state_t* state, size_t position, size_t count) 
{
    memmove(&state->buffer[position + count], 
            &state->buffer[position], 
            state->buffer_len - position);
    state->buffer_len += count;
}

static i32 text_edit_get_char_at_x(ui_block_t *block, text_edit_state_t *state, i32 mouse_x)
{
    i32 abs_x, abs_y = 0;

    ui_block_abs_pos(block, &abs_x, &abs_y);

    // we are now in the block space
    i32 local_x = mouse_x - abs_x;
    // acount for scroll
    local_x += state->scroll_offset;

    f32 cumulative_width = 5;

    for (i32 i = 0; i < state->buffer_len; i++) 
    {
        f32 char_width = get_char_width(block->text.font, state->buffer[i]);

        // inside the char area
        if(local_x < (cumulative_width + (char_width/2)))
        {
            // found it
            return i;
        }
        cumulative_width += char_width;
    }

    // not inside it
    return state->buffer_len;
}

static void text_edit_remove_selection(text_edit_state_t *state)
{
    if(state->selection_start >= 0)
    {
        if(state->selection_start > state->selection_end)
        {
            SWAP(state->selection_start, state->selection_end, i32);
        }
        i32 start = state->selection_start;
        i32 end = state->selection_end;

        buffer_ripple_remove_slice(state, start, end);

        state->cursor_pos = start;
        // reset selection
        state->selection_start = -1;
    }
}

static void text_edit_insert_char(text_edit_state_t *state, char c)
{
    if(state->buffer_len > (TEXT_BUFFER_MAX - 1))
        return;

    // if we have selection remove it
    text_edit_remove_selection(state);

    // make room for one character
    buffer_make_room(state, state->cursor_pos, 1);

    state->buffer[state->cursor_pos] = c;
    // make sure we are null terminated
    state->buffer[state->buffer_len] = '\0';
    // advance the cursor
    state->cursor_pos++;
}

static void text_edit_delete_char(text_edit_state_t *state)
{
    text_edit_remove_selection(state);

    if(state->cursor_pos == 0){
        return;
    }

    buffer_ripple_remove_slice(state, state->cursor_pos - 1, state->cursor_pos);

    state->buffer[state->buffer_len] = '\0';
    // advance the cursor
    state->cursor_pos--;
}

static void text_edit_delete_slice(text_edit_state_t *state, i32 count)
{
    assert(state->cursor_pos >= count);

    text_edit_remove_selection(state);

    if(state->cursor_pos == 0){
        return;
    }

    buffer_ripple_remove_slice(state, state->cursor_pos - count, state->cursor_pos);

    state->buffer[state->buffer_len] = '\0';
    // advance the cursor
    state->cursor_pos-=count;
}

static void text_edit_delete_char_forward(text_edit_state_t *state)
{
    text_edit_remove_selection(state);

    if (state->cursor_pos >= state->buffer_len) return;

    buffer_ripple_remove_slice(state, state->cursor_pos, state->cursor_pos+1);

    state->buffer[state->buffer_len] = '\0';
}

static void text_edit_delete_slice_forward(text_edit_state_t *state, i32 count)
{
    text_edit_remove_selection(state);

    if (state->cursor_pos >= state->buffer_len) return;

    buffer_ripple_remove_slice(state, state->cursor_pos, state->cursor_pos+count);

    state->buffer[state->buffer_len] = '\0';
}

static void text_edit_clamp_cursor(text_edit_state_t *state)
{
    state->cursor_pos = Clamp(0, state->cursor_pos, state->buffer_len);
}

static void ui_text_edit_shortcuts(text_edit_state_t *state)
{
    if (gc.key_just_pressed[GLFW_KEY_BACKSPACE]) 
    {
        if (gc.key_pressed[GLFW_KEY_LEFT_CONTROL] ||
            gc.key_pressed[GLFW_KEY_RIGHT_CONTROL]) 
        {
            i32 start = 0;            
            for(i32 i = state->cursor_pos-1; i > 0; i--)
            {
                if(state->buffer[i] == ' ')
                {
                    start = i;
                    break;
                }
            }

            text_edit_delete_slice(state,state->cursor_pos-start);
            state->cursor_visible = true;
            state->cursor_blink_timer = 0.0;
        }
        else
        {
            text_edit_delete_char(state);
            state->cursor_visible = true;
            state->cursor_blink_timer = 0.0;
        }
    }

    if (gc.key_just_pressed[GLFW_KEY_DELETE]) 
    {
        if (gc.key_pressed[GLFW_KEY_LEFT_CONTROL] ||
            gc.key_pressed[GLFW_KEY_RIGHT_CONTROL]) 
        {
            i32 end = state->buffer_len-1;

            for(i32 i = state->cursor_pos; i < state->buffer_len; i++)
            {
                if(state->buffer[i] == ' ' || state->buffer[i] == '\0')
                {
                    end = i;
                    break;
                }
            }
            text_edit_delete_slice_forward(state,end-state->cursor_pos);
            state->cursor_visible = true;
            state->cursor_blink_timer = 0.0;
        }
        else
        {
            text_edit_delete_char_forward(state);
            state->cursor_visible = true;
            state->cursor_blink_timer = 0.0;
        }
    }

    if (gc.key_just_pressed[GLFW_KEY_LEFT]) 
    {
        if (gc.key_pressed[GLFW_KEY_LEFT_SHIFT] ||
            gc.key_pressed[GLFW_KEY_RIGHT_SHIFT]) 
        {
            if (state->selection_start < 0) {
                state->selection_start = state->cursor_pos;
            }
            state->cursor_pos--;
            text_edit_clamp_cursor(state);
            state->selection_end = state->cursor_pos;
        }
        else if (gc.key_pressed[GLFW_KEY_LEFT_CONTROL] ||
                gc.key_pressed[GLFW_KEY_RIGHT_CONTROL]) 
        {
            for(i32 i = state->cursor_pos-1; i > 0; i--)
            {
                if(state->buffer[i] == ' ')
                {
                    state->cursor_pos = i;
                    break;
                }
            }
            text_edit_clamp_cursor(state);
            state->selection_start = -1; // Clear selection
        } 
        else 
        {
            state->cursor_pos--;
            text_edit_clamp_cursor(state);
            state->selection_start = -1; // Clear selection
        }
        state->cursor_visible = true;
        state->cursor_blink_timer = 0.0;
    }

    if (gc.key_just_pressed[GLFW_KEY_RIGHT]) 
    {
        if (gc.key_pressed[GLFW_KEY_LEFT_SHIFT] ||
            gc.key_pressed[GLFW_KEY_RIGHT_SHIFT]) 
        {
            if (state->selection_start < 0) {
                state->selection_start = state->cursor_pos;
            }
            state->cursor_pos++;
            text_edit_clamp_cursor(state);
            state->selection_end = state->cursor_pos;
        }
        else if (gc.key_pressed[GLFW_KEY_LEFT_CONTROL] ||
                gc.key_pressed[GLFW_KEY_RIGHT_CONTROL]) 
        {
            for(i32 i = state->cursor_pos; i < state->buffer_len; i++)
            {
                if(state->buffer[i] == ' ' || state->buffer[i] == '\0')
                {
                    state->cursor_pos = i;
                    break;
                }
            }
            state->cursor_pos++;
            text_edit_clamp_cursor(state);
            state->selection_start = -1; // Clear selection
        }  
        else 
        {
            state->cursor_pos++;
            text_edit_clamp_cursor(state);
            state->selection_start = -1; // Clear selection
        }
        state->cursor_visible = true;
        state->cursor_blink_timer = 0.0;
    }

    if (gc.key_just_pressed[GLFW_KEY_HOME]) {
        state->cursor_pos = 0;
        state->selection_start = -1;
        state->cursor_visible = true;
        state->cursor_blink_timer = 0.0;
    }
    
    if (gc.key_just_pressed[GLFW_KEY_END]) {
        state->cursor_pos = state->buffer_len;
        state->selection_start = -1;
        state->cursor_visible = true;
        state->cursor_blink_timer = 0.0;
    }

    if (gc.key_pressed[GLFW_KEY_LEFT_CONTROL] && gc.key_just_pressed[GLFW_KEY_A]) 
    {
        state->selection_start = 0;
        state->selection_end = state->buffer_len;
        state->cursor_pos = state->buffer_len;
    }
}

void ui_text_edit_update(ui_block_t *block)
{
    text_edit_map_t *map_entry = shgetp_null(gc.text_map, block->title);
    if (!map_entry) return;
    
    text_edit_state_t *state = &map_entry->value;

    // blinking cursor animation
    state->cursor_blink_timer += gc.dt;
    if (state->cursor_blink_timer > 0.5) {
        state->cursor_visible = !state->cursor_visible;
        state->cursor_blink_timer = 0.0;
    }

    if(block->clicked)
    {
        // gain focus
        gc.focused_text_edit = block->title;
        state->focused =  true;

        state->cursor_pos = text_edit_get_char_at_x(block, state, gc.mouse_x);
        state->selection_start = -1;
        state->cursor_visible = true;
        state->cursor_blink_timer = 0.0;
    }
    else if (gc.left_button_down && !block->hover && state->focused)
    {
        // clicked outside lose focus
        if (gc.focused_text_edit && strcmp(gc.focused_text_edit, block->title) == 0) {
            gc.focused_text_edit = NULL;
        }
        state->focused = false;
        state->selection_start = -1;
    }

    if (gc.left_button_down)
    {
        if(block->hover)
        {
            if(!state->dragging)
            {
                state->dragging = true;
                block->drag_start_x = gc.mouse_x;
            }
        }
    }
    else
    {
        state->dragging = false;
    }

    if(state->focused && state->dragging)
    {
        if(!state->mouse_selecting)
        {
            state->mouse_selecting = true;
            state->drag_start_x = text_edit_get_char_at_x(block, state, block->drag_start_x);
            state->selection_start = state->drag_start_x;
        }

        i32 current_pos = text_edit_get_char_at_x(block, state, gc.mouse_x);
        state->selection_end = current_pos;
        state->cursor_pos = current_pos;

        if (state->selection_start == state->selection_end) {
            state->selection_start = -1;
        }
    }

    if (!block->dragging)
    {
        state->mouse_selecting = false;
    }

    if(!state->focused)
        return;

    ui_text_edit_shortcuts(state);

    for (i32 i = 0; i < gc.input_char_count; i++) 
    {
        text_edit_insert_char(state, gc.input_char_queue[i]);
        state->cursor_visible = true;
        state->cursor_blink_timer = 0.0;
    }
    gc.input_char_count = 0;

    f32 cursor_x = 5; // Left padding
    for (i32 i = 0; i < state->cursor_pos; i++) 
    {
        cursor_x += get_char_width(block->text.font, state->buffer[i]);
    }
    
    i32 visible_width = block->w - 10; // Account for padding
    if (cursor_x - state->scroll_offset > visible_width) {
        state->scroll_offset = (i32)(cursor_x - visible_width);
    }
    if (cursor_x - state->scroll_offset < 0) {
        state->scroll_offset = (i32)cursor_x;
    }
}

void ui_render_text_edit(ui_block_t *block) 
{
    text_edit_map_t *map_entry = shgetp_null(gc.text_map, block->title);
    if (!map_entry) return;
    
    text_edit_state_t *state = &map_entry->value;
    
    color4_t bg_color = state->focused ? (color4_t){60, 60, 80, 255} : (color4_t){40, 42, 54, 255};
    
    ui_draw_rect_in_block(block, block->x, block->y, block->w, block->h, bg_color);
    
    color4_t border_color = state->focused ? (color4_t){100, 150, 255, 255} : (color4_t){100, 100, 100, 255};
    
    i32 border = 2;
    ui_draw_rect_in_block(block, block->x, block->y, block->w, border, border_color);
    ui_draw_rect_in_block(block, block->x, block->y + block->h - border, block->w, border, border_color);
    ui_draw_rect_in_block(block, block->x, block->y, border, block->h, border_color);
    ui_draw_rect_in_block(block, block->x + block->w - border, block->y, border, block->h, border_color);
    
    i32 abs_x, abs_y;
    ui_block_abs_pos(block, &abs_x, &abs_y);
    
    push_scissor(abs_x + border, abs_y + border, 
                 block->w - border * 2, block->h - border * 2);
    
        if (state->selection_start >= 0) 
        {
            i32 start = MIN(state->selection_start, state->selection_end);
            i32 end = MAX(state->selection_start, state->selection_end);
            
            f32 sel_start_x = 5;
            for (i32 i = 0; i < start; i++) {
                sel_start_x += get_char_width(block->text.font, state->buffer[i]);
            }
            
            f32 sel_width = 0;
            for (i32 i = start; i < end; i++) {
                sel_width += get_char_width(block->text.font, state->buffer[i]);
            }
            
            i32 sel_x = block->x + (i32)sel_start_x - state->scroll_offset;
            i32 sel_y = block->y + 5;
            i32 sel_h = block->h - 10;
            
            color4_t selection_color = {100, 150, 200, 128};
            ui_draw_rect_in_block(block, sel_x, sel_y, (i32)sel_width, sel_h, selection_color);
        }
        
        if (state->buffer_len > 0) 
        {
            rendered_text_tt text = {
                .font = block->text.font,
                .pos = {
                    .x = block->x + 5 - state->scroll_offset,
                    .y = block->y + (block->h - get_line_height(block->text.font)) / 2
                },
                .color = {255, 255, 255, 255},
                .string = state->buffer
            };
            block->text = text;
            ui_render_text_in_block (block);
        }
        
        if (state->focused && state->cursor_visible) 
        {
            f32 cursor_x = 5;
            for (i32 i = 0; i < state->cursor_pos; i++) {
                cursor_x += get_char_width(block->text.font, state->buffer[i]);
            }
            
            i32 cx = block->x + (i32)cursor_x - state->scroll_offset;
            i32 cy = block->y + 5;
            i32 ch = block->h - 10;
            
            color4_t cursor_color = {255, 255, 255, 255};
            ui_draw_rect_in_block(block, cx, cy, 2, ch, cursor_color);
        }
    
    pop_scissor();
}

text_edit_state_t *ui_text_edit(ui_context_t *ctx, char *title, i32 x, i32 y, i32 width, char *initial_text)
{
    text_edit_map_t *map_entry = shgetp_null(gc.text_map, title);

    if (!map_entry) 
    {
        text_edit_state_t state = {0};
        if (initial_text) {
            strncpy(state.buffer, initial_text, TEXT_BUFFER_MAX-1);
            state.buffer_len = (i32)strlen(state.buffer);
        }
        state.selection_start = -1;
        shput(gc.text_map, title, state);
    }

    ui_block_t *block = CHECK_PTR(ui_new_block(ctx, title, x, y, width, 40, NO_LAYOUT));

    block->is_leaf = true;
    block->clickable = true;
    block->toggleable = true;

    block->custom_render = ui_render_text_edit;
    block->custom_update = ui_text_edit_update;

    ui_add_child(ctx, block);

    return &shgetp_null(gc.text_map, title)->value;
}

/* Multiline text label stuff */
void ui_render_text_label (ui_block_t *block)
{
    text_edit_map_t *map_entry = shgetp_null(gc.text_map, block->title);
    if(!map_entry){
        return;
    }
    text_edit_state_t *state = &map_entry->value;

    if(block->bg_color.a > 0){
        ui_draw_rounded_rect_in_block(block, block->x, block->y, block->w, block->h, block->bg_color);
    }

    i32 abs_x, abs_y;
    ui_block_abs_pos(block, &abs_x, &abs_y);
    
    i32 padding = 5;
    push_scissor(abs_x + padding, abs_y + padding, 
                 block->w - padding * 2, block->h - padding * 2);
                 
        i32 line_height = get_line_height(block->text.font);
        
        i32 current_line = 0;
        i32 line_start = 0;
        
        for (i32 i = 0; i <= state->buffer_len; i++) 
        {
            bool is_newline = (i < state->buffer_len && state->buffer[i] == '\n');
            bool is_end = (i == state->buffer_len);
            
            // render line by line
            if (is_newline || is_end) 
            {
                i32 line_len = i - line_start;
                
                if (line_len > 0) 
                {
                    char line_buffer[TEXT_BUFFER_MAX];
                    strncpy(line_buffer, &state->buffer[line_start], line_len);
                    line_buffer[line_len] = '\0';
                    
                    rendered_text_tt text = 
                    {
                        .font = block->text.font,
                        .pos = {
                            .x = block->x + padding,
                            .y = block->y + padding + current_line * line_height
                        },
                        .color = COLOR_WHITE,
                        .string = line_buffer
                    };
                    
                    block->text = text;
                    ui_render_text_in_block(block);
                }
                
                current_line++;
                line_start = i + 1;
            }
        }
    pop_scissor();
}

void ui_text_label(ui_context_t *ctx, char *title, const char *text, i32 x, i32 y, i32 max_width, color4_t bg_color)
{
    text_edit_map_t *map_entry = shgetp_null(gc.text_map, title);

    if (!map_entry) 
    {
        text_edit_state_t state = {0};
        shput(gc.text_map, title, state);
        map_entry = shgetp_null(gc.text_map, title);
    }
    
    text_edit_state_t *state = &map_entry->value;

    // Wrap the text into buffer
    i32 line_count = 1;
    f32 max_line_width = 0;
    
    wrap_text(gc.font, text, (float)(max_width - 10), 
                state->buffer, TEXT_BUFFER_MAX, 
                &line_count, &max_line_width);
    
    state->buffer_len = (i32)strlen(state->buffer);

    i32 line_height = get_line_height(gc.font);
    
    i32 total_height = line_count * line_height + 10;

    ui_block_t *block = CHECK_PTR(ui_new_block(ctx, title, x, y, max_width, total_height, NO_LAYOUT));

    block->bg_color = bg_color;
    block->is_leaf = true;
    block->custom_render = ui_render_text_label;

    ui_add_child(ctx, block);
}

void ui_end_frame(ui_context_t *ctx)
{
}

ui_block_t *ui_block_find_by_id(ui_context_t *ctx, u32 block_id)
{
    for(i32 i = ctx->block_count-1 ; i >= 0; i--)
    {
        if(ctx->blocks[i]->id == block_id)
        {
            return ctx->blocks[i];
        }
    }
    return NULL;
}

ui_context_t* ui_new_ctx(void)
{
    ui_context_t *ctx = (ui_context_t*)calloc(1, sizeof(ui_context_t));
    gc.block_map = NULL;

    return ctx;
}