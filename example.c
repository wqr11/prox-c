#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

#define BUFFER_SIZE 4096

typedef struct {
    int src_fd;
    int dest_fd;
} tunnel_t;

// Forward data from one socket to another
void *forward_data(void *arg) {
    tunnel_t *tunnel = (tunnel_t *)arg;
    char buffer[BUFFER_SIZE];
    ssize_t bytes_read, bytes_written;
    
    while ((bytes_read = read(tunnel->src_fd, buffer, sizeof(buffer))) > 0) {
        bytes_written = write(tunnel->dest_fd, buffer, bytes_read);
        if (bytes_written != bytes_read) {
            break;
        }
    }
    
    shutdown(tunnel->dest_fd, SHUT_WR);
    return NULL;
}

// Create connection to destination
int connect_to_dest(const char *dest_host, int dest_port) {
    int sockfd;
    struct sockaddr_in dest_addr;
    struct hostent *server;
    
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("socket creation failed");
        return -1;
    }
    
    server = gethostbyname(dest_host);
    if (server == NULL) {
        fprintf(stderr, "no such host: %s\n", dest_host);
        close(sockfd);
        return -1;
    }
    
    memset(&dest_addr, 0, sizeof(dest_addr));
    dest_addr.sin_family = AF_INET;
    memcpy(&dest_addr.sin_addr.s_addr, server->h_addr, server->h_length);
    dest_addr.sin_port = htons(dest_port);
    
    if (connect(sockfd, (struct sockaddr *)&dest_addr, sizeof(dest_addr)) < 0) {
        perror("connection failed");
        close(sockfd);
        return -1;
    }
    
    return sockfd;
}

// Handle each client connection
void handle_client(int client_fd, const char *dest_host, int dest_port) {
    int dest_fd;
    pthread_t thread1, thread2;
    tunnel_t tunnel1, tunnel2;
    
    dest_fd = connect_to_dest(dest_host, dest_port);
    if (dest_fd < 0) {
        close(client_fd);
        return;
    }
    
    tunnel1.src_fd = client_fd;
    tunnel1.dest_fd = dest_fd;
    tunnel2.src_fd = dest_fd;
    tunnel2.dest_fd = client_fd;
    
    // Create bidirectional tunnels
    pthread_create(&thread1, NULL, forward_data, &tunnel1);
    pthread_create(&thread2, NULL, forward_data, &tunnel2);
    
    // Wait for both threads to complete
    pthread_join(thread1, NULL);
    pthread_join(thread2, NULL);
    
    close(client_fd);
    close(dest_fd);
}

int main(int argc, char *argv[]) {
    int server_fd, client_fd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);
    int proxy_port;
    char *dest_host;
    int dest_port;
    
    if (argc != 4) {
        fprintf(stderr, "Usage: %s <proxy_port> <dest_host> <dest_port>\n", argv[0]);
        fprintf(stderr, "Example: %s 8888 google.com 80\n", argv[0]);
        exit(1);
    }
    
    proxy_port = atoi(argv[1]);
    dest_host = argv[2];
    dest_port = atoi(argv[3]);
    
    // Create server socket
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket creation failed");
        exit(1);
    }
    
    // Allow reusing the port
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(proxy_port);
    
    // Bind and listen
    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind failed");
        close(server_fd);
        exit(1);
    }
    
    if (listen(server_fd, 5) < 0) {
        perror("listen failed");
        close(server_fd);
        exit(1);
    }
    
    printf("Proxy listening on port %d, forwarding to %s:%d\n", 
           proxy_port, dest_host, dest_port);
    
    // Main loop - accept connections
    while (1) {
        client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0) {
            perror("accept failed");
            continue;
        }
        
        printf("New connection from %s:%d\n", 
               inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
        
        handle_client(client_fd, dest_host, dest_port);
    }
    
    close(server_fd);
    return 0;
}