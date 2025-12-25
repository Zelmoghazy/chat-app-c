#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "./include/socket.h"
#include "./src/socket.c"

#include "./include/event_poll.h"
#include "./src/event_poll.c"

#include "./external/include/cJSON.h"
#include "./external/src/cJSON.c"

#include <signal.h>

#define MAX_BUF 8192

#define MAX_CLIENTS 1000
#define MAX_USERNAME 64

typedef struct 
{
    socket_handle fd;
    char username[MAX_USERNAME];
    char recv_buffer[MAX_BUF];
    size_t recv_len;
    bool authenticated;
} client_info_t;

typedef struct {
    char *key;            
    client_info_t value;  
} client_map_t;

typedef struct {
    event_poll_t *ep;
    client_map_t *clients_map; 
    client_info_t *pending; 
} chat_server_t;

chat_server_t g_server = {0};

static client_info_t *find_client_by_fd(chat_server_t *server, socket_handle fd)
{
    for (int i = 0; i < shlen(server->clients_map); i++) 
    {
        if (server->clients_map[i].value.fd == fd) 
        {
            return &server->clients_map[i].value;
        }
    }

    for (int i = 0; i < arrlen(server->pending); i++)
    {
        if (server->pending[i].fd == fd) {
            return &server->pending[i];
        }
    }
    return NULL;
}

static client_info_t *find_client_by_username(chat_server_t *server, const char *username)
{
    ptrdiff_t idx = shgeti(server->clients_map, username);
    if(idx >= 0)
    {
        return &server->clients_map[idx].value;
    }
    return NULL;
}

static void add_or_update_client(chat_server_t *server, const char *username, client_info_t *client)
{
    shput(server->clients_map, username, *client);
}

static void remove_client_by_username(chat_server_t *server, const char *username)
{
    shdel(server->clients_map, username);
}

static void remove_client_by_fd(chat_server_t *server , socket_handle fd)
{
    for(int i = 0; i < shlen(server->clients_map); i++)
    {
        if(server->clients_map[i].value.fd == fd)
        {
            shdel(server->clients_map, server->clients_map[i].key);
            break;
        }
    }

    // Try to remove from pending clients
    for (int i = 0; i < arrlen(server->pending); i++)
    {
        if (server->pending[i].fd == fd) {
            arrdel(server->pending, i);
            return;
        }
    }
}

/*
    prefix the actual data with its length 
    the easiest way I could think of to check if we recieved the entire thing

    a problem arises of how to send this number
    - we can convert it to text and the receiver can parse it 
        2,147,483,647 -> 10 bytes (wasteful) it gets worse with fp numbers in addition to the cost 
        of always converting it 
    - what would happen if i just send it ? not portable big/small endian will mess stuff up
    the htons()-class of functions can help keep things portable by transforming the numbers 
    into Network Byte Order and convert it back to Host Byte Order when we receive it and let
    it handle this stuff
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

static void send_json_message(chat_server_t *server, socket_handle fd, 
                              const char *operation, const char *from, 
                              const char *message, const char *status)
{
    cJSON *json = cJSON_CreateObject();

    cJSON_AddStringToObject(json, "operation", operation);

    if (from) 
    {
        cJSON_AddStringToObject(json, "from", from);
    }

    if (message)
    {
        cJSON_AddStringToObject(json, "message", message);

    }

    if (status) 
    {
        cJSON_AddStringToObject(json, "status", status);
    }

    char *json_str = cJSON_PrintUnformatted(json);
    size_t json_len = strlen(json_str);
    
    char send_buffer[MAX_BUF];

    size_t total = build_packet(send_buffer, sizeof(send_buffer), json_str, json_len);

    event_poll_send(server->ep, fd, send_buffer, total);
    
    free(json_str);
    cJSON_Delete(json);
}

static int handle_register(chat_server_t *server, socket_handle fd, client_info_t *sender, cJSON *json)
{
    cJSON *username = cJSON_GetObjectItem(json, "username");

    if (!username || !cJSON_IsString(username)) 
    {
        send_json_message(server, fd, "error", NULL, "Missing username", "error");
        cJSON_Delete(json);
        return -1;
    }
    
    if (find_client_by_username(server, username->valuestring)) 
    {
        send_json_message(server, fd, "register_response", NULL, 
                        "Username already taken", "error");
    } 
    else 
    {
        client_info_t client_copy = *sender;
        strncpy_s(client_copy.username, MAX_USERNAME, username->valuestring, MAX_USERNAME - 1);
        client_copy.authenticated = true;

        strncpy_s(sender->username, MAX_USERNAME, username->valuestring,
                  MAX_USERNAME - 1);
        sender->authenticated = true;
        add_or_update_client(server, sender->username, sender);

        // remove from pending clients
        for (int i = 0; i < arrlen(server->pending); i++) 
        {
            if (server->pending[i].fd == fd) {
                arrdel(server->pending, i);
                break;
            }
        }

        printf("User '%s' registered in (fd: %llu)\n", client_copy.username, (unsigned long long)fd);

        send_json_message(server, fd, "register_response", NULL, 
                        "Registration successful", "success");
    }
    return 0;
}

static int handle_login(chat_server_t *server, socket_handle fd, client_info_t *sender, cJSON *json)
{
    cJSON *username = cJSON_GetObjectItem(json, "username");

    if (!username || !cJSON_IsString(username)) 
    {
        send_json_message(server, fd, "error", NULL, "Missing username", "error");
        cJSON_Delete(json);
        return -1;
    }

    client_info_t *existing = find_client_by_username(server, username->valuestring);
    if (!existing) 
    {
        send_json_message(server, fd, "login_response", NULL, 
                        "Username not found", "error");
    } 
    else 
    {
        client_info_t client_copy = *sender;
        strncpy_s(client_copy.username, MAX_USERNAME, username->valuestring, MAX_USERNAME - 1);
        client_copy.authenticated = true;
        
        
        add_or_update_client(server, client_copy.username, &client_copy);

        // Remove from pending clients array
        for (int i = 0; i < arrlen(server->pending); i++) {
            if (server->pending[i].fd == fd) {
                arrdel(server->pending, i);
                break;
            }
        }

        printf("User '%s' logged in (fd: %llu)\n", client_copy.username, 
                (unsigned long long)fd);
        send_json_message(server, fd, "login_response", NULL, 
                        "Login successful", "success");
    }
    return 0;
}

static int handle_message(chat_server_t *server, socket_handle fd, client_info_t *sender, cJSON *json)
{
    if (!sender->authenticated) 
    {
        send_json_message(server, fd, "error", NULL, "Not authenticated", "error");
        cJSON_Delete(json);
        return -1;
    }
    
    cJSON *recipient = cJSON_GetObjectItem(json, "recipient");
    cJSON *message   = cJSON_GetObjectItem(json, "message");
    
    if (!recipient || !cJSON_IsString(recipient) || 
        !message || !cJSON_IsString(message)) 
    {
        send_json_message(server, fd, "error", NULL, 
                        "Missing recipient or message", "error");
        cJSON_Delete(json);
        return -1;
    }
    
    printf("Message from '%s' to '%s': %s\n", sender->username, 
            recipient->valuestring, message->valuestring);
    
    client_info_t *recv_client = find_client_by_username(server, recipient->valuestring);

    if (recv_client) 
    {
        // how to handle sending message to yourself (dont duplicate)
        if(recv_client->fd != fd){
            send_json_message(server, recv_client->fd, "message", sender->username, message->valuestring, NULL);
            send_json_message(server, fd, "send_status", NULL, "Message delivered", "success");
        }
    } 
    else 
    {
        send_json_message(server, fd, "send_status", NULL, "Recipient not found", "error");
    }
    return 0;
}

static int handle_broadcast(chat_server_t *server, socket_handle fd, client_info_t *sender, cJSON *json)
{
    if (!sender->authenticated) 
    {
        send_json_message(server, fd, "error", NULL, "Not authenticated", "error");
        cJSON_Delete(json);
        return -1;
    }
    
    cJSON *message = cJSON_GetObjectItem(json, "message");
    if (!message || !cJSON_IsString(message)) 
    {
        send_json_message(server, fd, "error", NULL, "Missing message", "error");
        cJSON_Delete(json);
        return -1;
    }
    
    printf("Broadcast from '%s': %s\n", sender->username, message->valuestring);
    
    // dont send to the sender !!
    for (int i = 0; i < shlen(server->clients_map); i++) 
    {
        if (server->clients_map[i].value.authenticated && 
            server->clients_map[i].value.fd != fd) 
        {
            send_json_message(server, server->clients_map[i].value.fd, "broadcast", 
                            sender->username, message->valuestring, NULL);
        }
    }
    return 0;
}

static int handle_list_users(chat_server_t *server, socket_handle fd, client_info_t *sender, cJSON *json)
{
    if (!sender->authenticated) 
    {
        send_json_message(server, fd, "error", NULL, 
                        "Not authenticated", "error");
        cJSON_Delete(json);
        return -1;
    }
    
    char users_list[4096] = "";
    int count = 0;
    
    for (int i = 0; i < shlen(server->clients_map); i++) 
    {
        if (server->clients_map[i].value.authenticated) 
        {
            if (count > 0) {
                strcat_s(users_list,4096, ",");
            }
            strcat_s(users_list,4096, server->clients_map[i].value.username);
            count++;
        }
    }
    
    printf("Sent user list to '%s' (%d users)\n", sender->username, count);
    
    send_json_message(server, fd, "users_list", NULL, users_list, "success");
    
    return 0;
}

static void process_message(chat_server_t *server, socket_handle fd, const char *data, size_t len)
{
    client_info_t *sender = find_client_by_fd(server, fd);
    if (!sender) {
        fprintf(stderr, "Unknown client fd: %llu\n", (unsigned long long)fd);
        return;
    }
    
    cJSON *json = cJSON_ParseWithLength(data, len);
    if (!json) {
        fprintf(stderr, "Invalid JSON received\n");
        send_json_message(server, fd, "error", NULL, "Invalid JSON", "error");
        return;
    }
    
    cJSON *operation = cJSON_GetObjectItem(json, "operation");
    if (!operation || !cJSON_IsString(operation)) 
    {
        send_json_message(server, fd, "error", NULL, "Missing operation", "error");
        cJSON_Delete(json);
        return;
    }
    
    if (strcmp(operation->valuestring, "register") == 0) 
    {
        if(handle_register(server, fd, sender, json) < 0)
            return;
    }
    else if (strcmp(operation->valuestring, "login") == 0) 
    {
        if(handle_login(server, fd, sender, json) < 0)
            return;
    }
    else if (strcmp(operation->valuestring, "message") == 0) 
    {
        if(handle_message(server, fd, sender, json) < 0)
            return;
    }
    else if (strcmp(operation->valuestring, "broadcast") == 0) 
    {
        if(handle_broadcast(server, fd, sender, json) < 0)
            return;
    }
    else if (strcmp(operation->valuestring, "list_users") == 0) 
    {
        if(handle_list_users(server, fd, sender, json) < 0)
            return;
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

    return (int)len;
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

static size_t buf_consume_packet(char *buf, size_t len, size_t packet_len)
{
    size_t remaining = len - packet_len;
    // shift the rest
    if (remaining > 0) 
    {
        memmove(buf, buf + packet_len, remaining);
    }

    return remaining;
}

static void on_receive(void *user_data, socket_handle fd, const char *buffer, size_t len)
{
    chat_server_t *server = (chat_server_t *)user_data;
    client_info_t *client = find_client_by_fd(server, fd);
    
    if (!client) return;
    
    if((client->recv_len = buf_append(client->recv_buffer, client->recv_len,
                                      sizeof(client->recv_buffer), buffer, len)) < 0)
    {
        fprintf(stderr, "Receive buffer overflow for fd: %llu\n", 
                (unsigned long long)fd);
        event_poll_remove(server->ep, fd);
        return;
    }

    // consume packets as long as there are data in the recieve buf
    while (client->recv_len >= sizeof(uint32_t)) 
    {
        client = find_client_by_fd(server, fd);

        // how to make sure we are not reading garbage as a number ?? no idea
        uint32_t msg_len = peek_packet_length(client->recv_buffer, client->recv_len);
    
        if (msg_len > (MAX_BUF-100))
        {
            fprintf(stderr, "Invalid message length: %u\n", msg_len);
            event_poll_remove(server->ep, fd);
            return;
        }
        
        if(!is_packet_complete(client->recv_len, msg_len))
        {
            // we should wait the packet is not complete
            break; 
        }
        
        process_message(server, fd, client->recv_buffer + sizeof(uint32_t), msg_len);

        client = find_client_by_fd(server, fd);
        if (!client) return;  // Client was removed

        // remove the packet from the recieve buffer and check if there is anything left
        size_t remaining = buf_consume_packet(client->recv_buffer, client->recv_len, (sizeof(uint32_t) + msg_len));
        client->recv_len = remaining;
    }
}

static void on_accept(void *user_data, socket_handle client_fd)
{
    chat_server_t *server = (chat_server_t *)user_data;
    
    client_info_t new_client = {0};
    new_client.fd = client_fd;
    new_client.authenticated = false;

    arrput(server->pending, new_client);
    
    printf("New client connected: %llu (total: %td authenticated, %td pending)\n", 
           (unsigned long long)client_fd, shlen(server->clients_map), 
           arrlen(server->pending));
}

static void on_disconnect(void *user_data, socket_handle fd)
{
    chat_server_t *server = (chat_server_t *)user_data;
    
    client_info_t *client = find_client_by_fd(server, fd);
    if (client) 
    {
        printf("Client '%s' disconnected (fd: %llu)\n", 
               client->username[0] ? client->username : "unauthenticated", (unsigned long long)fd);
        remove_client_by_fd(server, fd);
    }
}

static void on_error(void *user_data, socket_handle fd, int error_code)
{
    (void)user_data;
    printf("Error on socket %llu: %d\n", (unsigned long long)fd, error_code);
}


void signal_handler(int sig) 
{
    (void)sig;
    printf("\nShutting down server...\n");
    if (g_server.ep) {
        event_poll_stop(g_server.ep);
    }
}

int main(void) 
{
    const char *ip   = "127.0.0.1";  
    const char *port = "9090";

    signal(SIGINT, signal_handler);

    g_server.clients_map = NULL;
    sh_new_strdup(g_server.clients_map);

    g_server.pending = NULL;

    g_server.ep = event_poll_create(ip, port);
    if (!g_server.ep) {
        fprintf(stderr, "Failed to create event poll\n");
        return 1;
    }
    
    event_callbacks_t callbacks = {
        .on_accept = on_accept,
        .on_receive = on_receive,
        .on_send = NULL,
        .on_disconnect = on_disconnect,
        .on_error = on_error
    };

    #ifdef _WIN32
        event_poll_loop(g_server.ep, &callbacks, &g_server);
    #endif

    event_poll_destroy(g_server.ep);
    hmfree(g_server.clients_map);

    printf("Server stopped.\n");

    return EXIT_SUCCESS;
}