#include "./include/main.h"
#include "arena.h"

#define PROF_IMPLEMENTATION
#include "./include/prof.h"

#define STB_IMAGE_IMPLEMENTATION
    #include "./external/include/stb_image.h"
#undef STB_IMAGE_IMPLEMENTATION

#define STB_IMAGE_WRITE_IMPLEMENTATION
    #include "./external/include/stb_image_write.h"
#undef STB_IMAGE_WRITE_IMPLEMENTATION

#define STB_DS_IMPLEMENTATION
    #include "./external/include/stb_ds.h"
#undef STB_DS_IMPLEMENTATION 


context_t gc = {0};

char prof_buf[64][BUFFER_SIZE];
i32 prof_buf_count;

void render_all(void);

void set_dark_mode(GLFWwindow *window)
{
    #ifdef _WIN32
        HWND hwnd = glfwGetWin32Window(window);
        if (!hwnd) return;
        BOOL value = TRUE;
        DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &value, sizeof(value));
        SetWindowTheme(hwnd, L"DarkMode_Explorer", NULL);
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    #endif
}

void set_window_icon(char *path)
{
    GLFWimage icon;
    icon.pixels = stbi_load(path, &icon.width, &icon.height, NULL, 4);
    if (icon.pixels) {
        glfwSetWindowIcon(gc.window, 1, &icon);
        stbi_image_free(icon.pixels);
    } else {
        fprintf(stderr, "Error : Failed to load window icon\n");
    }
}

void prof_record_results(void)
{
    for (int i = 0; i < g_prof_storage.count; i++) 
    {
        if (g_prof_storage.entries[i].hit_count > 0) 
        {
            snprintf(prof_buf[i], BUFFER_SIZE, "[PROFILE] %s[%llu]: %.6f ms (total)", 
                   g_prof_storage.entries[i].label,
                   (u64)g_prof_storage.entries[i].hit_count,
                   g_prof_storage.entries[i].elapsed_ms);

            prof_buf_count++;
        }
    }
}

void render_prof_entries(void)
{
    i32 height = get_line_height(gc.font)*prof_buf_count;
    i32 width = 0;

    for(int i = 0; i < prof_buf_count; i++)
    {
        width = MAX(width, get_string_width(gc.font, prof_buf[i]));
    }

    draw_rect_solid_wh(&gc.draw_buffer, 0, 0, width+10, height+10, HEX_TO_COLOR4(0x282a36));

    for(int i = 0; i < prof_buf_count; i++)
    {
        rendered_text_tt text = {
            .font = gc.font,
            .pos = {.x=0,.y=i*get_line_height(gc.font)},
            .color = COLOR_WHITE,
            .string = prof_buf[i]
        };
        render_text_tt(&gc.draw_buffer, &text);
    }
}

void reset_input_for_frame(void) 
{
    for (i32 i = 0; i < GLFW_KEY_LAST; i++) {
        gc.key_just_pressed[i] = false;
    }
    gc.input_char_count = 0;
}

void framebuffer_size_callback(GLFWwindow* window, int width, int height)
{
    (void)window;
    gc.screen_width  = width;
    gc.screen_height = height;

    glViewport(0, 0, gc.screen_width, gc.screen_height);
}

void error_callback(int error, const char* description) 
{
    fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

void window_refresh_callback(GLFWwindow* window)
{
    glfwSwapBuffers(window);
}

void drop_callback(GLFWwindow* window, int count, const char** paths) 
{
    (void)window;
    for (int i = 0; i < count; i++){
        printf("Dropped file: %s\n", paths[i]);
    }
}

void get_mouse_delta(f32 *xoffset, f32 *yoffset)
{
    if (gc.first_mouse)
    {
        gc.mouse_last_x = gc.mouse_x;
        gc.mouse_last_y = gc.mouse_y;
        gc.first_mouse = false;
    }

    *xoffset = (f32)gc.mouse_x - (f32)gc.mouse_last_x;
    *yoffset = (f32)gc.mouse_last_y - (f32)gc.mouse_y; // reversed since y-coordinates range from bottom to top

    gc.mouse_last_x = gc.mouse_x;
    gc.mouse_last_y = gc.mouse_y;
}

void mouse_callback(GLFWwindow* window, f64 xpos, f64 ypos)
{
    (void)window;

    gc.mouse_x = (u32)xpos;
    gc.mouse_y = (u32)ypos;

    f32 xoffset, yoffset;
    get_mouse_delta(&xoffset, &yoffset);

    gc.mouse_xoffs+=xoffset;
    gc.mouse_yoffs+=xoffset;

    gc.mouse_move = true;
}

void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) 
{
    (void)window;
    (void)xoffset;
    (void)yoffset;

    f32 scroll_sensitivity = 25.0f;
    gc.scroll_x += (f32)xoffset * scroll_sensitivity;
    gc.scroll_y += (f32)yoffset * scroll_sensitivity;

    gc.scroll = true;
}

void mouse_button_callback(GLFWwindow* window, int button, int action, int mods)
{
    (void)window;
    (void)mods;
    
    if (button == GLFW_MOUSE_BUTTON_LEFT)
    {
        gc.left_button_down = (action == GLFW_PRESS);
    }
    else if (button == GLFW_MOUSE_BUTTON_RIGHT)
    {
        gc.right_button_down = (action == GLFW_PRESS);
    }
    gc.mouse_btn = true;
}

void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) 
{
    (void)window;
    (void)scancode;
    (void)mods;

    if (action == GLFW_PRESS) 
    {
        gc.key_pressed[key] = true;
        gc.key_just_pressed[key] = true;
    } 
    else if (action == GLFW_RELEASE) 
    {
        gc.key_pressed[key] = false;
    }

    if (action == GLFW_PRESS || action == GLFW_REPEAT) 
    {
        switch (key) {
            case GLFW_KEY_BACKSPACE:
                break;
            case GLFW_KEY_ENTER:
                break;
            case GLFW_KEY_TAB:
                break;
            case GLFW_KEY_F11:
                gc.profile ^= 1;
                break;
            case GLFW_KEY_F10:
                gc.capture = true;
                break;
            case GLFW_KEY_F8:
                gc.debug ^= 1;
                break;
            case GLFW_KEY_F7:
                gc.dock = !gc.dock;
                if(gc.dock){
                    animation_start((u64)&gc.side_panel_x, gc.side_panel_x, 0.5f, 1, EASE_IN_OUT_CUBIC);
                }else{
                    animation_start((u64)&gc.side_panel_x, gc.side_panel_x, 0.01f, 1, EASE_IN_OUT_CUBIC);
                }
                break;
            case GLFW_KEY_W:
                break;
            case GLFW_KEY_S:
                break;
            case GLFW_KEY_D:
                break;
            case GLFW_KEY_A:
                break;
            case GLFW_KEY_I:
                break;
            case GLFW_KEY_K:
                break;
            case GLFW_KEY_UP:
                gc.side_panel_x += 10;
                break;
                case GLFW_KEY_DOWN:
                gc.side_panel_x -= 10;
                break;
            case GLFW_KEY_1:
                break;
            case GLFW_KEY_2:
                break;
            case GLFW_KEY_3:
                break;
            case GLFW_KEY_4:
                break;
            default:
                break;
        }
    }
}

void char_callback(GLFWwindow* window, unsigned int codepoint) 
{
    (void)window;

    if (codepoint >= 32 && codepoint <= 126) {
        if (gc.input_char_count < 31) {
            gc.input_char_queue[gc.input_char_count++] = (char)codepoint;
        }
    }
}

void poll_events(void)
{
    glfwPollEvents();
    // glfwWaitEvents(); // find a way to make it work with animations
    // glfwWaitEventsTimeout(0.016);
}

/*
    Easiest way I found to blit a an array to screen without 
    having to play with shaders
*/
void blit_to_screen(void *pixels, u32 width, u32 height)
{
    glBindTexture(GL_TEXTURE_2D, gc.texture);

    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 
                    (int)width, (int)height,
                    GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    
    glBindFramebuffer(GL_READ_FRAMEBUFFER, gc.read_fbo); // source
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);           // destination, make the default framebuffer active again ?
    
    // transfer pixel values from one region of a read framebuffer to another region of a draw framebuffer.
    glBlitFramebuffer(0, 0, width, height,  // src
                      0, height, width, 0,  // dst (flipped)    
                      GL_COLOR_BUFFER_BIT,    
                      GL_NEAREST);      
}

void present_frame(image_view_t* view) 
{
    PROFILE("blit_to_screen")
    {
        blit_to_screen(view->pixels, view->width, view->height);
    }
    glfwSwapBuffers((GLFWwindow*)gc.window);
}

void render_frame_history_graph(void)
{
    const i32 graph_height = 60;  
    const i32 graph_width = gc.screen_width;
    const i32 margin = 5;
    
    color4_t bg_color = HEX_TO_COLOR4(0x282a36);
    bg_color.a = 180;
    
    draw_rect_solid_wh(&gc.draw_buffer, 0, 0, graph_width, graph_height, bg_color);
    
    const f64 target_time = 0.01667;//60fps
    
    f64 max_deviation = 0.0;
    for (int i = 0; i < FRAME_HISTORY_SIZE; i++) {
        f64 deviation = fabs(gc.frame_history[i] - target_time);
        if (deviation > max_deviation) {
            max_deviation = deviation;
        }
    }
    
    max_deviation = ClampBot(0.008, max_deviation);
    
    i32 center_y = graph_height / 2;
    i32 available_height = (graph_height - 2 * margin) / 2;
    
    i32 x_step = ClampBot(1, graph_width / FRAME_HISTORY_SIZE);
    
    color4_t line_color = HEX_TO_COLOR4(0x50fa7b); 
    line_color.a = 220; 
    
    for (int i = 1; i < FRAME_HISTORY_SIZE; i++) 
    {
        int prev_idx = (gc.frame_idx + i - 1) % FRAME_HISTORY_SIZE;
        int curr_idx = (gc.frame_idx + i) % FRAME_HISTORY_SIZE;
        
        f64 prev_time = gc.frame_history[prev_idx];
        f64 curr_time = gc.frame_history[curr_idx];
        
        f64 prev_offset = prev_time - target_time;
        f64 curr_offset = curr_time - target_time;
        
        i32 y1 = center_y - (i32)((prev_offset / max_deviation) * available_height);
        i32 y2 = center_y - (i32)((curr_offset / max_deviation) * available_height);
        
        i32 x1 = (i - 1) * x_step + margin;
        i32 x2 = i * x_step + margin;
        
        y1 = Clamp(margin, y1, graph_height - margin);
        y2 = Clamp(margin, y2, graph_height - margin);
        
        draw_line(&gc.draw_buffer, x1, y1, x2, y2, line_color);
    }
    
    color4_t ref_color = HEX_TO_COLOR4(0xffb86c);  
    ref_color.a = 150;
    
    for (i32 x = margin; x < graph_width - margin; x += 4) 
    {
        draw_line(&gc.draw_buffer, x, center_y, x + 2, center_y, ref_color);
    }
}

void render_mouse_stuff(void)
{
    draw_line(&gc.draw_buffer, gc.mouse_x-20, gc.mouse_y, gc.mouse_x+20, gc.mouse_y, gc.left_button_down?COLOR_RED:gc.right_button_down?COLOR_BLUE:COLOR_CYAN);
    draw_line(&gc.draw_buffer, gc.mouse_x, gc.mouse_y-20, gc.mouse_x, gc.mouse_y+20, gc.left_button_down?COLOR_RED:gc.right_button_down?COLOR_BLUE:COLOR_CYAN);
    // draw_circle_filled_aa(&gc.draw_buffer, gc.mouse_x, gc.mouse_y, 100, COLOR_CYAN);
    // draw_circle_aa(&gc.draw_buffer, gc.mouse_x, gc.mouse_y, 100, COLOR_CYAN);
    // draw_rounded_rectangle_filled_aa(&gc.draw_buffer, gc.mouse_x - 100, gc.mouse_y - 50, gc.mouse_x + 100, gc.mouse_y + 50, 20.0f, COLOR_CYAN);
}

void render_login_screen(void)
{
    ui_begin_panel(gc.ui_ctx, "login_panel", 0, 0, 
                   gc.screen_width, gc.screen_height, VERTICAL_LAYOUT);
    
        ui_text_label(gc.ui_ctx, "main_title", "Chat Application",
                      0,0,250, HEX_TO_COLOR4(0x20222b));
        
        /* Server Text input */
        ui_begin_panel(gc.ui_ctx, "server_panel", 0, 0,
                       0, 80, HORIZONTAL_LAYOUT);

            ui_text_label(gc.ui_ctx, "server_label", "Server:",
                          0,0, 200, COLOR_TRANSPARENT);

            text_edit_state_t *server_state = ui_text_edit(gc.ui_ctx, "server", 
                                                           0,0,500,"Server IP");
            if (server_state) {
                strncpy(g_client.server_ip, server_state->buffer, sizeof(g_client.server_ip) - 1);
            }
        ui_end_panel(gc.ui_ctx);        

        /* Port Text input */
        ui_begin_panel(gc.ui_ctx, "port_panel", 0, 0,
                       0, 80, HORIZONTAL_LAYOUT);

            ui_text_label(gc.ui_ctx, "port_label", "Port:",
                          0,0, 200, COLOR_TRANSPARENT);

            text_edit_state_t *port_state = ui_text_edit(gc.ui_ctx,"port",
                                                         0,0,500, "Port");
            if (port_state) {
                strncpy(g_client.server_port, port_state->buffer, sizeof(g_client.server_port) - 1);
            }
        ui_end_panel(gc.ui_ctx);        
        
        /* Username Text input */
        ui_begin_panel(gc.ui_ctx, "username_panel", 0, 0,
                       0, 80, HORIZONTAL_LAYOUT);

            ui_text_label(gc.ui_ctx, "username_label", "Username:",
                          0,0, 200, COLOR_TRANSPARENT);
            text_edit_state_t *username_state = ui_text_edit(gc.ui_ctx, "username",
                                                             0,0,500,"Username");
            if (username_state) {
                strncpy(g_client.input_username, username_state->buffer, sizeof(g_client.input_username) - 1);
            }
        ui_end_panel(gc.ui_ctx);        

            
        if (ui_button(gc.ui_ctx, "Login")) 
        {
            g_client.sockfd = connect_to_server(g_client.server_ip, g_client.server_port);

            if (g_client.sockfd != INVALID_SOCKET) 
            {
                g_client.connected = true;
                g_client.running = true;
                
                #ifdef _WIN32
                    CreateThread(NULL, 0, receive_thread, NULL, 0, NULL);
                #endif
                
                strncpy(g_client.username, g_client.input_username,
                        sizeof(g_client.username) - 1);

                client_login(g_client.input_username);
            } 
            else 
            {
                snprintf(g_client.status_message, 
                         sizeof(g_client.status_message), "Connection failed!");
                g_client.status_is_error = true;
            }
        }
        
        if (ui_button(gc.ui_ctx, "Register")) 
        {
            g_client.sockfd = connect_to_server(g_client.server_ip, g_client.server_port);

            if (g_client.sockfd != INVALID_SOCKET) 
            {
                g_client.connected = true;
                g_client.running = true;
                
                CreateThread(NULL, 0, receive_thread, NULL, 0, NULL);

                strncpy(g_client.username, g_client.input_username, sizeof(g_client.username) - 1);
                
                client_register(g_client.input_username);
            } 
            else 
            {
                snprintf(g_client.status_message, sizeof(g_client.status_message), "Connection failed!");
                g_client.status_is_error = true;
            }
        }
        
        if (g_client.status_message[0]) 
        {
            ui_text_label(gc.ui_ctx, "status2", g_client.status_message,
                          0, 0, 300, HEX_TO_COLOR4(0xe74b3c));
        }
    
    ui_end_panel(gc.ui_ctx);
}

void render_chat_screen(void)
{
    int side_panel_width = 250;
    
    ui_begin_panel(gc.ui_ctx, "side_panel", 0, 0,
                   side_panel_width, gc.screen_height, VERTICAL_LAYOUT);
    
        ui_text_label(gc.ui_ctx, "online_users", "Online Users",
                      0, 0, 300, HEX_TO_COLOR4(0x20222b));
        
        for (int i = 0; i < g_client.user_count; i++) {
            ui_radio(gc.ui_ctx, g_client.user_list[i], 
                     &g_client.selected_user, i); 
        }

        if (g_client.selected_user >= 0) {
            g_client.active_conversation = g_client.selected_user;
            get_or_create_conversation(g_client.user_list[g_client.active_conversation]);
        }

        if (ui_button(gc.ui_ctx, "Broadcast")) {
            g_client.active_conversation = -1;
            g_client.selected_user = -1; 
        }
        
        if (ui_button(gc.ui_ctx, "Refresh Users")){
            client_list_users();
        }
    
    ui_end_panel(gc.ui_ctx);
    
    ui_begin_panel(gc.ui_ctx, "chat_panel", side_panel_width, 0, 
                   gc.screen_width - side_panel_width, gc.screen_height, VERTICAL_LAYOUT);
    
        char *status = ARENA_ALLOC(gc.frame_arena, 256);
        snprintf(status, 256, "Logged in as: %s", g_client.username);
        ui_text_label(gc.ui_ctx, "status", status,
                      0, 0, 300, HEX_TO_COLOR4(0x20222b));
        
        if (g_client.active_conversation == -1) 
        {
            ui_text_label(gc.ui_ctx, "conv_label1", "Broadcasting to all users",
                          0,0,300, HEX_TO_COLOR4(0x2b3d4f));
        } 
        else if (g_client.active_conversation >= 0 &&
                 g_client.active_conversation < g_client.user_count) 
        {
            char *conv_label = ARENA_ALLOC(gc.frame_arena, 256);
            snprintf(conv_label, 256, "Chatting with: %s", 
                    g_client.user_list[g_client.active_conversation]);
            ui_text_label(gc.ui_ctx, "conv_label2", conv_label, 
                         0,0,300, COLOR_TRANSPARENT);
        }
        
        conversation_t *current_conv = NULL;
        if (g_client.active_conversation == -1) 
        {
            current_conv = get_or_create_conversation("Broadcast");
        } 
        else if (g_client.active_conversation >= 0 &&
                 g_client.active_conversation < g_client.user_count) 
        {
            current_conv = get_or_create_conversation(g_client.user_list[g_client.active_conversation]);
        }
        
        if (current_conv) 
        {
            ui_begin_panel(gc.ui_ctx, "conv_panel", 0, 0, 0,gc.screen_height-275,VERTICAL_LAYOUT);

                for (int i = 0; i < current_conv->message_count; i++) 
                {
                    chat_message_t *msg = &current_conv->messages[i];
                    char *display = ARENA_ALLOC(gc.frame_arena, MAX_MESSAGE + MAX_USERNAME + 20);

                    color4_t col = COLOR_TRANSPARENT;
                    int x = 0;

                    if (msg->is_me) 
                    {
                        sprintf_s(display, MAX_MESSAGE + MAX_USERNAME + 20, "You: %s", msg->content);
                        col = HEX_TO_COLOR4(0x344545);
                        x = gc.screen_width - 400 - side_panel_width;

                    } 
                    else if (msg->is_system) 
                    {
                        sprintf_s(display, MAX_MESSAGE + MAX_USERNAME + 20, "* %s", msg->content);
                        col = HEX_TO_COLOR4(0x006b11);
                    } 
                    else 
                    {
                        sprintf_s(display, MAX_MESSAGE + MAX_USERNAME + 20, "%s: %s", msg->from, msg->content);
                        col = HEX_TO_COLOR4(0x2f2f2f);
                    }
                    char *label = ARENA_ALLOC(gc.frame_arena, 64);
                    sprintf_s(label, 64,"mes%d",i);
                    ui_text_label(gc.ui_ctx, label, display,
                                x, 0, 300, col);
                }
            ui_end_panel(gc.ui_ctx);
        }
        
        text_edit_state_t *msg_state = ui_text_edit(gc.ui_ctx, "message_input",
                                                    0,0,0,"Type message...");
        if (msg_state) {
            strncpy(g_client.input_message, msg_state->buffer, sizeof(g_client.input_message) - 1);
        }
        
        if (ui_button(gc.ui_ctx, "Send")) 
        {
            if (g_client.input_message[0]) 
            {
                if (g_client.active_conversation == -1) 
                {
                    client_broadcast(g_client.input_message);
                    add_message_to_conversation("Broadcast", "You", 
                                                g_client.input_message, true, false);
                } 
                else if (g_client.active_conversation >= 0) 
                {
                    client_send_message(g_client.user_list[g_client.active_conversation], 
                                       g_client.input_message);
                    add_message_to_conversation(g_client.user_list[g_client.active_conversation],
                                               "You", g_client.input_message, true, false);
                }
                g_client.input_message[0] = '\0';
            }
        }
    ui_end_panel(gc.ui_ctx);
}

void render_debug_overlay(void)
{
    render_frame_history_graph();

    char *frametime = ARENA_ALLOC(gc.frame_arena, BUFFER_SIZE);
    snprintf(frametime, BUFFER_SIZE, "%.2f ms", gc.average_frame_time*1000);
    rendered_text_tt frame_time = {
        .font = gc.font,
        .pos = {.x=gc.screen_width - (10+get_string_width(gc.font, frametime)), .y=0},
        .color = COLOR_WHITE,
        .string = frametime
    };
    render_text_tt(&gc.draw_buffer, &frame_time);
    
    if(gc.profile)
    {
        render_prof_entries();
    }

    for(i32 i = gc.ui_ctx->block_count-1 ; i >= 0; i--)
    {
        if(gc.ui_ctx->blocks[i]->id == gc.ui_ctx->hot_block_id)
        {
            i32 screen_x, screen_y;
            ui_block_to_screen_coords(gc.ui_ctx->blocks[i], gc.ui_ctx->blocks[i]->x, gc.ui_ctx->blocks[i]->y, &screen_x, &screen_y);
            draw_rect_outline_wh(&gc.draw_buffer,screen_x , screen_y, gc.ui_ctx->blocks[i]->w, gc.ui_ctx->blocks[i]->h, (gc.ui_ctx->blocks[i]->id == gc.ui_ctx->active_block_id) ? COLOR_GREEN:COLOR_RED);
            draw_rect_outline_wh(&gc.draw_buffer,screen_x , screen_y, gc.ui_ctx->blocks[i]->scissor_region.w, gc.ui_ctx->blocks[i]->scissor_region.h, (gc.ui_ctx->blocks[i]->id == gc.ui_ctx->active_block_id) ? COLOR_LIME:COLOR_YELLOW);
            // draw_aaline(&gc.draw_buffer, screen_x, screen_y, gc.mouse_x, gc.mouse_y, COLOR_GREEN);
            // draw_aaline(&gc.draw_buffer, screen_x+gc.ui_ctx->blocks[i]->w, screen_y+gc.ui_ctx->blocks[i]->h, gc.mouse_x, gc.mouse_y, COLOR_GREEN);
            // draw_aaline(&gc.draw_buffer, screen_x+gc.ui_ctx->blocks[i]->w, screen_y, gc.mouse_x, gc.mouse_y, COLOR_GREEN);
            // draw_aaline(&gc.draw_buffer, screen_x, screen_y+gc.ui_ctx->blocks[i]->h, gc.mouse_x, gc.mouse_y, COLOR_GREEN);
        }
    }

    for(i32 i = gc.ui_ctx->block_count-1 ; i >= 0; i--)
    {
        if(gc.ui_ctx->blocks[i]->id == gc.ui_ctx->active_block_id)
        {
            i32 screen_x, screen_y;
            ui_block_to_screen_coords(gc.ui_ctx->blocks[i], gc.ui_ctx->blocks[i]->x, gc.ui_ctx->blocks[i]->y, &screen_x, &screen_y);
            draw_rect_outline_wh(&gc.draw_buffer,screen_x , screen_y, gc.ui_ctx->blocks[i]->w, gc.ui_ctx->blocks[i]->h, COLOR_LIME);
        }
    }

    render_mouse_stuff();
}

void render_all(void)
{
    gc.draw_buffer.height = gc.screen_height;
    gc.draw_buffer.width  = gc.screen_width;

    u32 height  = gc.draw_buffer.height;
    u32 width   = gc.draw_buffer.width;

    gc.draw_buffer.pixels = ARENA_ALLOC(gc.frame_arena, height * width * sizeof(color4_t));
    
    PROFILE("Clearing the screen")
    {
        clear_screen(&gc.draw_buffer, HEX_TO_COLOR4(0x282a36));
        // clear_screen_radial_gradient(&gc.draw_buffer, HEX_TO_COLOR4(0x6272a4),HEX_TO_COLOR4(0x282a36));
    }
    
    ui_new_frame(gc.ui_ctx);

    switch (g_client.current_screen) 
    {
        case SCREEN_LOGIN:
            render_login_screen();
            break;
        case SCREEN_CHAT:
            render_chat_screen();
            break;
    }

    PROFILE("UI Layout")
    {
        ui_layout(gc.ui_ctx);
    }
    PROFILE("UI Rendering")
    {
        ui_render(gc.ui_ctx);
    }
    reset_input_for_frame(); 
 
    if(gc.debug)
    {
        render_debug_overlay();
    }

    prof_buf_count = 0;
    
    if(gc.capture)
    {
        export_image(&gc.draw_buffer, "capture.tga");
        gc.capture = false;
    }
}

void update_time()
{
    gc.dt = get_time_difference(&gc.last_frame_start);
    
    gc.frame_history[gc.frame_idx] = gc.dt;
    
    gc.frame_idx = INC_WRAP(gc.frame_idx, FRAME_HISTORY_SIZE);
    
    // Calculate average frame time to not look crazy when printed
    f64 totalTime = 0.0;
    for (int i = 0; i < FRAME_HISTORY_SIZE; i++) {
        totalTime += gc.frame_history[i];
    }
    gc.average_frame_time = totalTime / FRAME_HISTORY_SIZE;
    gc.current_fps = (gc.average_frame_time > 0.0) ? (1.0 / gc.average_frame_time) : 0.0;
}

void update_all()
{
    update_time();
    animation_update(gc.dt);
    animation_get((u64)&gc.side_panel_x, &gc.side_panel_x);
    ui_update(gc.ui_ctx);
}

void cleanup_all()
{
    arena_reset(gc.frame_arena);

    ui_end_frame(gc.ui_ctx);

    prof_sort_results();
    prof_record_results();
    // prof_print_results();
    prof_reset();
}

void *create_window(u32 width, u32 height, char *title)
{
    if (!glfwInit()) {
        fprintf(stderr, "Error : Failed to initialize GLFW\n");
        return NULL;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RESIZABLE, GL_TRUE);
    // glfwWindowHint(GLFW_SAMPLES, 8); // Enable multisampling for smoother edges
    
    GLFWwindow *window = CHECK_PTR(glfwCreateWindow((int)width, (int)height, title, NULL, NULL));
    
    glfwMakeContextCurrent(window);

    glfwSwapInterval(1);
    
    glViewport(0, 0, (int)width, (int)height);
    
    glfwSetKeyCallback(window, key_callback);
    glfwSetCharCallback(window, char_callback);
    glfwSetErrorCallback(error_callback);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetWindowRefreshCallback(window, window_refresh_callback);
    glfwSetCursorPosCallback(window, mouse_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetDropCallback(window, drop_callback);

    glewExperimental = GL_TRUE;
    GLenum err = glewInit();
    if (err != GLEW_OK) {
        fprintf(stderr, "Error : GLEW initialization failed: %s\n", glewGetErrorString(err));
        return NULL;
    }

    printf("OpenGL Version: %s\n", glGetString(GL_VERSION));
    printf("GLSL Version: %s\n", glGetString(GL_SHADING_LANGUAGE_VERSION));

    return window;
}

void init_framebuffer(i32 max_width, i32 max_height)
{
    glGenTextures(1, &gc.texture);
    glBindTexture(GL_TEXTURE_2D, gc.texture);

    // Generate a full screen texture
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 
                 max_width, max_height,
                 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glGenFramebuffers(1, &gc.read_fbo);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, gc.read_fbo);

    // attach the texture to the framebuffer
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, gc.texture, 0);

    if(glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) 
    {
        fprintf(stderr, "Framebuffer not complete!\n");
        exit(1);
    }
}

void init_time(void)
{
    get_time(&gc.last_frame_start);

    for (i32 i = 0; i < FRAME_HISTORY_SIZE; i++) {
        gc.frame_history[i] = 1.0 / 60.0; 
    }
    gc.frame_idx = 0;
    gc.current_fps = 60.0;
}

void chat_client_init(void)
{
    Socket sock;
    socket_init(&sock);
    (void) sock;
    
    memset(&g_client, 0, sizeof(g_client));
    g_client.current_screen = SCREEN_LOGIN;
    strcpy(g_client.server_ip, "127.0.0.1");
    strcpy(g_client.server_port, "9090");
    g_client.active_conversation = -1;
    g_client.selected_user = -1;
}

bool init_all(void)
{
    gc.screen_width  = 1100;
    gc.screen_height = 800;

    gc.window = CHECK_PTR(create_window(gc.screen_width, gc.screen_height, "UI"));

    if(!gc.window){
        return false;
    }

    gc.frame_arena = arena_reserve(MB(10));

    init_framebuffer(1920, 1080);

    prof_init();

    gc.font = load_font_from_file("..\\Font\\Lato.ttf", 32.0f);
    gc.icon_font = load_font_from_file("..\\Font\\Icons.ttf", 32.0f);

    if(!(gc.font && gc.icon_font)){
        return false;
    }
    
    gc.ui_ctx = CHECK_PTR(ui_new_ctx());

    if(!(gc.ui_ctx)){
        return false;
    }
    
    gc.running     = true;
    gc.resize      = true;
    gc.rescale     = true;
    gc.render      = true;
    gc.dock        = false;
    gc.profile     = false;
    gc.changed     = true;
    
    init_time();
    
    gc.hand_cursor    = CHECK_PTR(glfwCreateStandardCursor(GLFW_HAND_CURSOR));
    gc.regular_cursor = CHECK_PTR(glfwCreateStandardCursor(GLFW_ARROW_CURSOR));
    
    set_dark_mode(gc.window);
    set_window_icon("..\\Resources\\icon.png");

    gc.side_panel_x = 0.3;

    chat_client_init();
    
    return true;
}

int main(void)
{   
    if(!init_all())
    {
        fprintf(stderr, "Error : Failed to initialize application");
        exit(EXIT_FAILURE);
    }

    while(!glfwWindowShouldClose((GLFWwindow*)gc.window))
    {
        PROFILE("Updating All")
        {
            update_all();
        }
        
        PROFILE("Rendering all")
        {
            render_all();
        }
        
        PROFILE("Events")
        {
            poll_events();
        }
        
        cleanup_all();

        present_frame(&gc.draw_buffer);
    }
    return 0;
}
