#ifndef CLIENT_H_
#define CLIENT_H_

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>

#include "../external/include/cJSON.h"
#include "../external/include/stb_ds.h"

#include "../include/socket.h"

#define BUFFER_SIZE           8192
#define MAX_USERS             100
#define MAX_CONVERSATIONS     20
#define MAX_MESSAGES_PER_CONV 100
#define MAX_USERNAME          64
#define MAX_MESSAGE           512

/*
    denote whether w sent the message to render it differently
*/
typedef struct 
{
    char from[MAX_USERNAME];
    char content[MAX_MESSAGE];
    bool is_me;
    bool is_system;
} chat_message_t;

/*
    private conversation with each user
*/
typedef struct 
{
    char username[MAX_USERNAME];
    chat_message_t *messages; 
    int message_count;
    bool active;
} conversation_t;


/*
    all required data for the ui
*/

typedef struct 
{
    socket_handle sockfd;
    char username[MAX_USERNAME];
    char password[MAX_USERNAME];
    bool running;
    bool connected;
    bool authenticated;
    
    char recv_buffer[BUFFER_SIZE];
    size_t recv_len;
    
    char *user_list[MAX_USERS];
    int user_count;
    
    conversation_t conversations[MAX_CONVERSATIONS];
    int active_conversation;
    
    enum {
        SCREEN_LOGIN,
        SCREEN_CHAT
    } current_screen;
    
    char server_ip[64];
    char server_port[16];
    char status_message[256];
    bool status_is_error;
    
    char input_username[MAX_USERNAME];
    char input_password[MAX_USERNAME];
    char input_message[MAX_MESSAGE];
    
    int selected_user;
} chat_client_t;

extern chat_client_t g_client;

socket_handle connect_to_server(const char *ip, const char *port);
int send_json(cJSON *json);
int client_register(const char *username);
int client_login(const char *username);
int client_list_users(void);
int client_send_message(const char *recipient, const char *message);
int client_broadcast(const char *message);
conversation_t* get_or_create_conversation(const char *username);
void add_message_to_conversation(const char *username, const char *from, 
                                        const char *content, bool is_me, bool is_system);
void process_received_message(const char *data, size_t len);
DWORD WINAPI receive_thread(LPVOID arg);

#endif