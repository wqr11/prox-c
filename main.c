#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <string.h>
#include <stdio.h>
#include <netdb.h>
#include <pthread.h>
#include <unistd.h>

struct tunnel_t
{
    short int src_fd;
    short int dest_fd;
};

/**
 * Creates a socket, connects to it and returns dest_fd
 *
 * @returns int
 */
int connect_to_dest(char *dest_host, int dest_port)
{
    struct sockaddr_in dest_addr = {0};
    struct hostent *server;

    int dest_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (dest_fd < 0)
    {
        perror("Failed to init dest_fd");
        return -1;
    }

    server = gethostbyname(dest_host);

    if (server == NULL)
    {
        fprintf(stderr, "Failed to get server ent %s", dest_host);
        close(dest_fd);
        return -1;
    }

    dest_addr.sin_family = AF_INET;
    memcpy(&dest_addr.sin_addr, server->h_addr_list, sizeof(server->h_addr_list));
    dest_addr.sin_port = htons(dest_port);

    if (connect(dest_fd, (struct sockaddr *)&dest_addr, sizeof(dest_addr)) < 0)
    {
        perror("Failed to connect to dest_fd");
        return -1;
    }

    return dest_fd;
}

void *forward_data(struct tunnel_t tun)
{
    long readBytes;
    long writeBytes;
    char buffer[1024];

    while (readBytes = read(tun.src_fd, buffer, sizeof(buffer)) > 0)
    {
        int writeBytes = write(tun.dest_fd, buffer, sizeof(buffer));

        if (readBytes != writeBytes)
        {
            break;
        }
    }

    shutdown(tun.dest_fd, SHUT_WR);
    return NULL;
}

int handle_client(int client_fd, char *dest_host, short int dest_port)
{
    struct tunnel_t tun1, tun2;
    pthread_t th1, th2;

    int dest_fd = connect_to_dest(dest_host, dest_port);

    if (dest_fd < 0)
    {
        perror("Failed to connect to destination");
        close(client_fd);
        return -1;
    }

    tun1.src_fd = client_fd;
    tun1.dest_fd = dest_fd;

    tun2.src_fd = dest_fd;
    tun2.dest_fd = client_fd;

    pthread_create(&th1, NULL, forward_data, &tun1);
    pthread_create(&th2, NULL, forward_data, &tun2);

    pthread_join(th1, NULL);
    pthread_join(th1, NULL);

    close(client_fd);
    close(dest_fd);
}

int main(int argc, char *argv[])
{
    int proxy_port;
    char *dest_host;
    short int dest_port;

    if (argc != 4)
    {
        fprintf(stderr, "Usage: %s <proxy_port> <dest_host> <dest_port>\n", argv[0]);
        fprintf(stderr, "Example: %s 8888 google.com 80\n", argv[0]);
        exit(1);
    }

    proxy_port = atoi(argv[1]);
    dest_host = argv[2];
    dest_port = atoi(argv[3]);

    struct sockaddr_in server_addr, client_addr;

    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(8080);

    int server_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (server_fd < 0)
    {
        perror("Failed to init socket");
        return -1;
    }

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0)
    {
        perror("Failed to bind addr");
        return -1;
    };

    if (listen(server_fd, 5) < 0)
    {
        perror("Failed to listen");
        return -1;
    };

    while (1)
    {
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, sizeof(client_addr));

        if (client_fd < 0)
        {
            perror("Failed to initialize client_fd");
            return -1;
        }

        printf("Connection from %s:%s\n", inet_ntoa(client_addr.sin_addr.s_addr), inet_ntoa(client_addr.sin_port));

        handle_client(client_fd, dest_host, dest_port);
    }

    close(server_fd);
    return 0;
}