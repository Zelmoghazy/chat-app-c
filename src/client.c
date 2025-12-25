#include "../include/client.h"

chat_client_t g_client = {0};

socket_handle connect_to_server(const char *ip, const char *port)
{
    return socket_connect(ip, port);
}

/*
    Just prefix the message with its size so its easy to check 
    if the full message reached the server
*/
static inline size_t build_packet(void *dst, size_t cap, const void *data, size_t data_len)
{
    size_t total = sizeof(uint32_t) + data_len;
    if (total > cap)
        return 0;

    uint32_t net_len = htonl((uint32_t)data_len);
    memcpy(dst, &net_len, sizeof(net_len));
    memcpy((uint8_t *)dst + sizeof(net_len), data, data_len);

    return total;
}

int send_json(cJSON *json)
{
    char *json_str = cJSON_PrintUnformatted(json);
    size_t json_len = strlen(json_str);
    
    char send_buffer[BUFFER_SIZE];

    size_t total = build_packet(send_buffer, sizeof(send_buffer), json_str, json_len);

    int result = send(g_client.sockfd, send_buffer, total, 0);
    
    free(json_str);
    
    return result > 0 ? 0 : -1;
}

int client_register(const char *username)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "operation", "register");
    cJSON_AddStringToObject(json, "username", username);
    
    int result = send_json(json);
    cJSON_Delete(json);
    
    return result;
}

int client_login(const char *username)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "operation", "login");
    cJSON_AddStringToObject(json, "username", username);
    
    int result = send_json(json);
    cJSON_Delete(json);
    
    if (result == 0) {
        strncpy(g_client.username, username, sizeof(g_client.username) - 1);
    }
    
    return result;
}

int client_list_users(void)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "operation", "list_users");
    
    int result = send_json(json);
    cJSON_Delete(json);
    
    return result;
}

int client_send_message(const char *recipient, const char *message)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "operation", "message");
    cJSON_AddStringToObject(json, "recipient", recipient);
    cJSON_AddStringToObject(json, "message", message);
    
    int result = send_json(json);
    cJSON_Delete(json);
    
    return result;
}

int client_broadcast(const char *message)
{
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "operation", "broadcast");
    cJSON_AddStringToObject(json, "message", message);
    
    int result = send_json(json);
    cJSON_Delete(json);
    
    return result;
}

conversation_t* get_or_create_conversation(const char *username)
{
    // search first if there is a conversation record
    for (int i = 0; i < MAX_CONVERSATIONS; i++) 
    {
        if (g_client.conversations[i].active && 
            strcmp(g_client.conversations[i].username, username) == 0) 
        {
            return &g_client.conversations[i];
        }
    }
    
    // if there is none just create a new conversation
    for (int i = 0; i < MAX_CONVERSATIONS; i++) 
    {
        if (!g_client.conversations[i].active) 
        {
            strncpy(g_client.conversations[i].username, username, MAX_USERNAME - 1);
            g_client.conversations[i].active = true;
            g_client.conversations[i].message_count = 0;
            if (!g_client.conversations[i].messages) {
                g_client.conversations[i].messages = NULL;
            }
            return &g_client.conversations[i];
        }
    }
    
    return NULL;
}

void add_message_to_conversation(const char *username, const char *from, 
                                const char *content, bool is_me, bool is_system)
{
    conversation_t *conv = get_or_create_conversation(username);
    if (!conv) return;
    
    // Add message (using array push pattern)
    chat_message_t msg = {0};
    strncpy_s(msg.from,MAX_USERNAME, from, MAX_USERNAME - 1);
    strncpy_s(msg.content,MAX_MESSAGE, content, MAX_MESSAGE - 1);
    msg.is_me = is_me;
    msg.is_system = is_system;
    
    arrput(conv->messages, msg);
    conv->message_count = arrlen(conv->messages);
}

void handle_registration(cJSON *json)
{
    cJSON *status = cJSON_GetObjectItem(json, "status");
    cJSON *content = cJSON_GetObjectItem(json, "message");
    
    if (status && content) 
    {
        if (strcmp(status->valuestring, "success") == 0) 
        {
            snprintf(g_client.status_message, sizeof(g_client.status_message), "Registration successful!");
            g_client.authenticated = true;
            g_client.status_is_error = false;
            g_client.current_screen = SCREEN_CHAT;

            // Request the users from the server
            client_list_users();
            
            // Create broadcast conversation
            get_or_create_conversation("Broadcast");
        } 
        else 
        {
            snprintf(g_client.status_message, sizeof(g_client.status_message), "Registration failed: %s", content->valuestring);
            g_client.status_is_error = true;
        }
    }
}

void handle_login(cJSON *json)
{
    cJSON *status = cJSON_GetObjectItem(json, "status");
    cJSON *content = cJSON_GetObjectItem(json, "message");
    
    if (status && content) 
    {
        if (strcmp(status->valuestring, "success") == 0) 
        {
            snprintf(g_client.status_message, sizeof(g_client.status_message), "Login successful!");
            g_client.authenticated = true;
            g_client.status_is_error = false;
            g_client.current_screen = SCREEN_CHAT;
            
            client_list_users();
            get_or_create_conversation("Broadcast");
        } 
        else 
        {
            snprintf(g_client.status_message, sizeof(g_client.status_message),
                    "Login failed: %s", content->valuestring);
            g_client.status_is_error = true;
        }
    }
}

void handle_user_list(cJSON *json)
{
    cJSON *content = cJSON_GetObjectItem(json, "message");
    
    if (content && cJSON_IsString(content)) 
    {
        for (int i = 0; i < g_client.user_count; i++) {
            free(g_client.user_list[i]);
        }
        g_client.user_count = 0;
        
        /*
            parse the list didnt want to mess with json arrays
            they are commas seperated
        */   
        char *users = strdup(content->valuestring);
        char *token = strtok(users, ",");
        
        while (token && g_client.user_count < MAX_USERS) 
        {
            g_client.user_list[g_client.user_count++] = strdup(token);
            token = strtok(NULL, ",");
        }
        
        free(users);
    }
}

void handle_message(cJSON *json)
{
    cJSON *from = cJSON_GetObjectItem(json, "from");
    cJSON *content = cJSON_GetObjectItem(json, "message");
    
    if (from && content) {
        char msg[MAX_MESSAGE + MAX_USERNAME + 10];
        snprintf(msg, sizeof(msg), "%s: %s", from->valuestring, content->valuestring);
        add_message_to_conversation(from->valuestring, from->valuestring, 
                                   content->valuestring, false, false);
    }
}

void handle_broadcast(cJSON *json)
{
    cJSON *from = cJSON_GetObjectItem(json, "from");
    cJSON *content = cJSON_GetObjectItem(json, "message");
    
    if (from && content) 
    {
        char msg[MAX_MESSAGE + MAX_USERNAME + 10];
        snprintf(msg, sizeof(msg), "[%s]: %s", from->valuestring, content->valuestring);
        add_message_to_conversation("Broadcast", from->valuestring, 
                                   content->valuestring, false, false);
    }
}

void handle_send_status(cJSON *json)
{
    cJSON *content = cJSON_GetObjectItem(json, "message");
    if (content) 
    {
        snprintf(g_client.status_message, sizeof(g_client.status_message),
                "%s", content->valuestring);
    }
}

void handle_error(cJSON *json)
{
    cJSON *content = cJSON_GetObjectItem(json, "message");
    if (content) {
        snprintf(g_client.status_message, sizeof(g_client.status_message),
                "Error: %s", content->valuestring);
        g_client.status_is_error = true;
    }
}

void process_received_message(const char *data, size_t len)
{
    cJSON *json = cJSON_ParseWithLength(data, len);
    if (!json) return;
    
    cJSON *type = cJSON_GetObjectItem(json, "operation");
    if (!type || !cJSON_IsString(type)) {
        cJSON_Delete(json);
        return;
    }
    
    if (strcmp(type->valuestring, "register_response") == 0) 
    {
        handle_registration(json);
    }
    else if (strcmp(type->valuestring, "login_response") == 0) 
    {
        handle_login(json);
    }
    else if (strcmp(type->valuestring, "users_list") == 0) 
    {
        handle_user_list(json);
    }
    else if (strcmp(type->valuestring, "message") == 0) 
    {
        handle_message(json);
    }
    else if (strcmp(type->valuestring, "broadcast") == 0) 
    {
        handle_broadcast(json);
    }
    else if (strcmp(type->valuestring, "send_status") == 0) 
    {
        handle_send_status(json);
    }
    else if (strcmp(type->valuestring, "error") == 0) 
    {
        handle_error(json);
    }
    
    cJSON_Delete(json);
}

static int buf_append(char *buffer, size_t len, size_t cap, 
                      const char *data, size_t data_len)
{
    if(len + data_len > cap)
        return -1;

    memcpy(buffer + len, data, data_len);
    len += data_len;

    return len;
}

static int peek_packet_length(char *buf, size_t len)
{
    if (len < sizeof(uint32_t))
        return 0;

    uint32_t msg_len = 0;
    memcpy(&msg_len, buf, sizeof(uint32_t));

    msg_len = ntohl(msg_len);

    return msg_len;
}

static bool is_packet_complete(size_t buf_len, uint32_t msg_len)
{
    return buf_len >= sizeof(uint32_t) + msg_len;
}

static int buf_consume_packet(char *buf, size_t len, size_t packet_len)
{
    size_t remaining = len - packet_len;
    // shift the rest
    if (remaining > 0) 
    {
        memmove(buf, buf + packet_len, remaining);
    }

    return remaining;
}

#ifdef _WIN32
DWORD WINAPI receive_thread(LPVOID arg)
{
    char buffer[BUFFER_SIZE];
    
    while (g_client.running) 
    {
        int bytes = recv(g_client.sockfd, buffer, sizeof(buffer), 0);
        
        if (bytes <= 0) {
            g_client.running = false;
            g_client.connected = false;
            break;
        }

        g_client.recv_len = buf_append(g_client.recv_buffer, g_client.recv_len, sizeof(g_client.recv_buffer), buffer, bytes);

        if(g_client.recv_len < 0)
        {
            g_client.running = false;
            break;
        }
        
        while (g_client.recv_len >= sizeof(uint32_t)) 
        {
            uint32_t msg_len = peek_packet_length(g_client.recv_buffer, g_client.recv_len);
            
            if (msg_len > 8000) {
                g_client.running = false;
                break;
            }
            
            if(!is_packet_complete(g_client.recv_len,  msg_len))
            {
                break;
            }

            process_received_message(g_client.recv_buffer + sizeof(uint32_t), msg_len);
            
            size_t remaining =  buf_consume_packet(g_client.recv_buffer,  g_client.recv_len, (sizeof(uint32_t) + msg_len));
            g_client.recv_len = remaining;
        }
    }
    
    return 0;
}
#endif

