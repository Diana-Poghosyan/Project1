#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <pthread.h>

#define PORT 8080
#define DB_FILE "db.bin"
#define INDEX_FILE "index.bin"

typedef struct {
    char name[50];
} Product;

typedef struct {
    char name[50];
    long offset;
} ProductIndex;

pthread_mutex_t db_mutex = PTHREAD_MUTEX_INITIALIZER;

void *client_handler(void *arg)
{
    int client_fd = *((int *)arg);
    free(arg);

    char buffer[1024] = {0};
    int n = recv(client_fd, buffer, sizeof(buffer) - 1, 0);

    if (n > 0) {

        buffer[n] = '\0';
        buffer[strcspn(buffer, "\r\n")] = '\0';

        /* POST */
        if (strncmp(buffer, "POST ", 5) == 0) {

            pthread_mutex_lock(&db_mutex);

            FILE *db = fopen(DB_FILE, "ab");
            FILE *idx = fopen(INDEX_FILE, "ab");

            if (db && idx) {

                Product p = {0};
                strncpy(p.name, buffer + 5, sizeof(p.name) - 1);
                p.name[sizeof(p.name) - 1] = '\0';

                fseek(db, 0, SEEK_END);
                long offset = ftell(db);

                fwrite(&p, sizeof(Product), 1, db);

                ProductIndex pi = {0};
                strncpy(pi.name, p.name, sizeof(pi.name) - 1);
                pi.name[sizeof(pi.name) - 1] = '\0';
                pi.offset = offset;

                fwrite(&pi, sizeof(ProductIndex), 1, idx);

                fclose(db);
                fclose(idx);

                send(client_fd, "Product added", strlen("Product added"), 0);
            } else {
                if (db) fclose(db);
                if (idx) fclose(idx);
                send(client_fd, "File error", strlen("File error"), 0);
            }

            pthread_mutex_unlock(&db_mutex);
        }

        /* GET ALL */
        else if (strcmp(buffer, "GET") == 0) {

            pthread_mutex_lock(&db_mutex);

            FILE *db = fopen(DB_FILE, "rb");

            if (db) {

                Product p;
                char response[8192] = "";
                size_t len = 0;

                while (fread(&p, sizeof(Product), 1, db) == 1) {

                    size_t add = strlen(p.name) + 1;

                    if (len + add < sizeof(response)) {
                        strcat(response, p.name);
                        strcat(response, "\n");
                        len += add;
                    }
                }

                if (strlen(response) == 0) {
                    strcpy(response, "Empty");
                }

                send(client_fd, response, strlen(response), 0);

                fclose(db);
            } else {
                send(client_fd, "File error", strlen("File error"), 0);
            }

            pthread_mutex_unlock(&db_mutex);
        }

        else if (strncmp(buffer, "GET ", 4) == 0) {

            pthread_mutex_lock(&db_mutex);

            FILE *idx = fopen(INDEX_FILE, "rb");
            FILE *db = fopen(DB_FILE, "rb");

            int found = 0;

            if (idx && db) {

                ProductIndex pi;

                while (fread(&pi, sizeof(ProductIndex), 1, idx) == 1) {

                    if (strcmp(pi.name, buffer + 4) == 0) {

                        Product p;
                        fseek(db, pi.offset, SEEK_SET);

                        if (fread(&p, sizeof(Product), 1, db) == 1) {
                            send(client_fd, p.name, strlen(p.name), 0);
                        }

                        found = 1;
                        break;
                    }
                }
            }

            if (!found) {
                send(client_fd, "Not Found", strlen("Not Found"), 0);
            }

            if (idx) fclose(idx);
            if (db) fclose(db);

            pthread_mutex_unlock(&db_mutex);
        }

        else {
            send(client_fd, "Invalid Command", strlen("Invalid Command"), 0);
        }
    }
    close(client_fd);
    return NULL;
}

int main()
{
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd < 0) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in server_addr;

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind");
        return 1;
    }

    if (listen(server_fd, SOMAXCONN) < 0) {
        perror("listen");
        return 1;
    }

    while (1) {
        int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd < 0) {
            perror("accept");
            continue;
        }

        int *pclient = malloc(sizeof(int));
        *pclient = client_fd;

        pthread_t tid;

        if (pthread_create(&tid, NULL, client_handler, pclient) != 0) {
            perror("pthread_create");
            close(client_fd);
            free(pclient);
            continue;
        }

        pthread_detach(tid);
    }

    close(server_fd);
    return 0;
}