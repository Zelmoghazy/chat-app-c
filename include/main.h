#ifndef _MAIN_H_
#define _MAIN_H_

#define WIN32_LEAN_AND_MEAN 
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>

#include <stdio.h>
#include <stdlib.h>

#include "../include/util.h"
#include "../include/arena.h"
#include "../include/base_graphics.h"
#include "../include/font.h"
#include "../include/client.h"
#include "../include/ui.h"

#define FRAME_HISTORY_SIZE  64
#define BUFFER_SIZE         512

typedef struct 
{
    u32 start_x, end_x;
    u32 start_y, end_y;
    u32 width, height;
} tile_data_t;

typedef struct 
{
    void               *window;

    image_view_t        draw_buffer;
    u32                 screen_width;
    u32                 screen_height;

    GLuint              texture;
    GLuint              read_fbo;
    GLuint              shader;
    GLuint              quad_vao;
    GLuint              quad_vbo;

    GLFWcursor          *hand_cursor;
    GLFWcursor          *regular_cursor;

    i32                 mouse_x;
    i32                 mouse_last_x;
    i32                 mouse_y;
    i32                 mouse_last_y;
    bool                first_mouse;
    bool                left_button_down;
    bool                right_button_down;

    bool                key_pressed[GLFW_KEY_LAST];
    bool                key_just_pressed[GLFW_KEY_LAST];

    char                input_char_queue[32];
    i32                 input_char_count;

    ui_context_t        *ui_ctx;
    ui_block_map_t      *block_map;
    text_edit_map_t     *text_map;

    char                *focused_text_edit;

    f32                 side_panel_x;
    i32                 curr_list;

    /* Text */
    font_tt             *font;
    font_tt             *icon_font;

    /* FLAGS */
    bool                running;
    bool                resize;
    bool                rescale;
    bool                render;
    bool                dock;
    bool                capture;
    bool                profile;
    bool                changed;
    bool                debug;

    bool                scroll;
    f32                 scroll_x;
    f32                 scroll_y;

    bool                mouse_move;
    f32                 mouse_xoffs;
    f32                 mouse_yoffs;

    bool                mouse_btn;


    /* TIME */
    i32                 start_time;
    f64                 dt;
    #ifdef _WIN32
        LARGE_INTEGER   last_frame_start;
    #else
        struct timespec last_frame_start;
    #endif
    f64                 frame_history[FRAME_HISTORY_SIZE];
    i32                 frame_idx;
    f64                 average_frame_time;
    f64                 current_fps;

    arena_t             *frame_arena;
    arena_t             *persistent_arena;  // Survives reloads
}context_t;

#endif