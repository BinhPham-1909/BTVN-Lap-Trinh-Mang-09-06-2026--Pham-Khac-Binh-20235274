#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <netdb.h>

// hàm gửi lệnh và in log
void send_command(int sock, char *cmd, char *response, int res_size) {
    if (cmd != NULL) {
        send(sock, cmd, strlen(cmd), 0);
        printf(">>> %s", cmd);
    }
    memset(response, 0, res_size);
    recv(sock, response, res_size - 1, 0);
    printf("<<< %s", response);
}

// hàm đảo ngược chuỗi
void reverse_string(char *str) {
    int n = strlen(str);
    for (int i = 0; i < n / 2; i++) {
        char temp = str[i];
        str[i] = str[n - i - 1];
        str[n - i - 1] = temp;
    }
}

// hàm mở cổng dữ liệu mới 
int open_data_connection(int control_sock, char *server_ip) {
    char buf[1024];
    send_command(control_sock, "PASV\r\n", buf, sizeof(buf));
    
    int ip1, ip2, ip3, ip4, p1, p2;
    char *paren = strchr(buf, '(');
    if (paren != NULL) {
        sscanf(paren, "(%d,%d,%d,%d,%d,%d)", &ip1, &ip2, &ip3, &ip4, &p1, &p2);
    } else {
        printf("Loi: Khong the phan tich PASV mode!\n"); 
        return -1;
    }

    int data_port = p1 * 256 + p2;
    int data_sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in data_addr;
    data_addr.sin_family = AF_INET;
    data_addr.sin_addr.s_addr = inet_addr(server_ip);
    data_addr.sin_port = htons(data_port);

    if (connect(data_sock, (struct sockaddr*)&data_addr, sizeof(data_addr)) < 0) {
        perror("Loi ket noi Data Socket"); 
        return -1;
    }
    return data_sock;
}

int main() {
    char *domain = "lebavui.io.vn";
    char *username = "user_20235274"; // tên đăng nhập và mật khẩu của em 
    char *password = "527419";     

    char buf[4096];
    char cmd[256];

    // phân giải tên miền 
    printf("[*] Dang phan giai ten mien: %s...\n", domain);
    struct hostent *he = gethostbyname(domain);
    if (he == NULL) {
        perror("Loi DNS"); return 1;
    }
    char *server_ip = inet_ntoa(*(struct in_addr *)he->h_addr_list[0]);
    printf("[*] IP: %s\n\n", server_ip);

    // kết nối và đăng nhập tới server
    int control_sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in ctrl_addr;
    ctrl_addr.sin_family = AF_INET;
    ctrl_addr.sin_addr.s_addr = inet_addr(server_ip);
    ctrl_addr.sin_port = htons(21);

    connect(control_sock, (struct sockaddr*)&ctrl_addr, sizeof(ctrl_addr));
    send_command(control_sock, NULL, buf, sizeof(buf)); // Nhận 220

    sprintf(cmd, "USER %s\r\n", username);
    send_command(control_sock, cmd, buf, sizeof(buf));
    sprintf(cmd, "PASS %s\r\n", password);
    send_command(control_sock, cmd, buf, sizeof(buf));

    if (strncmp(buf, "230", 3) != 0) {
        printf("Loi: Sai tai khoan/mat khau!\n"); return 1;
    }

    //lấy danh sách file, và tìm file dạng question_xxxxxx.txt
    printf("\n[*] Dang lay danh sach thu muc...\n");
    int data_sock = open_data_connection(control_sock, server_ip);
    
    send_command(control_sock, "LIST\r\n", buf, sizeof(buf));
    
    char directory_list[8192] = {0};
    int bytes;
    while ((bytes = recv(data_sock, buf, sizeof(buf) - 1, 0)) > 0) {
        buf[bytes] = '\0';
        strcat(directory_list, buf);
    }
    close(data_sock); // đóng kênh dữ liệu LIST
    
    recv(control_sock, buf, sizeof(buf)-1, 0); // nhận 226 Transfer complete

    // tìm tên file question trong danh sách trả về
    char question_file[64] = {0};
    char *ptr = strstr(directory_list, "question_");
    if (ptr != NULL) {
        sscanf(ptr, "%63s", question_file);
        printf("[+] Tim thay file de bai: %s\n", question_file);
    } else {
        printf("[-] Khong tim thay file de bai tren server.\n"); return 1;
    }

    //tải file từ server
    printf("\n[*] Dang tai file de bai...\n");
    data_sock = open_data_connection(control_sock, server_ip);
    
    sprintf(cmd, "RETR %s\r\n", question_file);
    send_command(control_sock, cmd, buf, sizeof(buf)); // gửi lệnh RETR, nhận 150

    char file_content[1024] = {0};
    bytes = recv(data_sock, file_content, sizeof(file_content) - 1, 0);
    if(bytes > 0) file_content[bytes] = '\0';
    
    close(data_sock);
    recv(control_sock, buf, sizeof(buf)-1, 0); //nhận 226 Transfer complete

    printf("[+] Noi dung file nhan duoc: %s\n", file_content);

    //tạo file answer
    // tạo tên file(lấy phần xxxxxx.txt phía sau ghép vào chữ answer)
    char answer_file[64] = "answer_";
    strcat(answer_file, question_file + 9); 

    // Đảo ngược nội dung
    reverse_string(file_content);
    printf("[+] Noi dung sau khi dao nguoc: %s\n", file_content);
    printf("[+] Luu vao file: %s\n", answer_file);

    // ghi ra file local
    FILE *fp = fopen(answer_file, "wb");
    if(fp) {
        fwrite(file_content, 1, strlen(file_content), fp);
        fclose(fp);
    }

    //upload file lên server
    printf("\n[*] Dang Upload file %s len server...\n", answer_file);
    data_sock = open_data_connection(control_sock, server_ip);

    sprintf(cmd, "STOR %s\r\n", answer_file);
    send_command(control_sock, cmd, buf, sizeof(buf)); // nhận 150 Ok to send data

    // gửi chuỗi đã đảo ngược lên qua Data Socket
    send(data_sock, file_content, strlen(file_content), 0);
    close(data_sock);

    recv(control_sock, buf, sizeof(buf)-1, 0); // nhận 226 Transfer complete
    printf("[+] Upload hoan tat!\n\n");

    // kết thúc
    send_command(control_sock, "QUIT\r\n", buf, sizeof(buf));
    close(control_sock);

    return 0;
}