// server.cpp : Этот файл содержит функцию "main". Здесь начинается и заканчивается выполнение программы.
//

#define WIN32_LEAN_AND_MEAN
#include <iostream>
#include <Windows.h>
#include <WS2tcpip.h>
#include <WinSock2.h>
#include <iphlpapi.h>
#include <vector>

#pragma comment(lib, "Ws2_32.lib")
#define DEFAULT_PORT "27015"
#define BUF_SIZE 512
using namespace std;

struct Client {
    SOCKET socket;
    string name;
};

vector<Client> clients;
CRITICAL_SECTION cs;

void MsgServer(const string& msg) {
    cout << msg << endl;
}

void Chat(const string& msg, SOCKET exclude = INVALID_SOCKET) {
    EnterCriticalSection(&cs);
    for (Client& client : clients) {
        if (client.socket != exclude) { //если сокет корректный то выводим
            send(client.socket, msg.c_str(), msg.length(), 0); //отправка данных через сокет
        }
    }

    LeaveCriticalSection(&cs);
}

void SendUserList(SOCKET clientSocket) {
    string list = "[SERVER] Active users: ";
    EnterCriticalSection(&cs);
    for (Client& client : clients) {
        list += client.name + "\n";
    }
    LeaveCriticalSection(&cs);
    send(clientSocket, list.c_str(), list.length(), 0);
}

DWORD WINAPI HClient(LPVOID param) {
    Client* client = (Client*)param;
    SOCKET clientSocket = client->socket;
    string clientName = client->name;
    char buffer[BUF_SIZE] = {0};

    while (true) {
        int bytes = recv(clientSocket, buffer, BUF_SIZE - 1, 0); //принимаем данные
        if (bytes <= 0) {
            MsgServer("Client " + clientName + " disconnected");
            break;
        }

        buffer[bytes] = '\0';
        string msg(buffer);
        while (!msg.empty() && (msg.back() == '\n' || msg.back() == '\r')) {
            msg.pop_back();
        }

        if (!msg.empty()) {
            MsgServer("[" + clientName + "] " + msg);

            if (msg[0] == '/') {
                if (msg == "/users") {
                    SendUserList(clientSocket);
                }
                continue;
            }

            Chat("[" + clientName + "] " + msg, clientSocket);
        }
    }

    EnterCriticalSection(&cs);
    for (auto it = clients.begin(); it != clients.end(); ++it) { //автоматически определяет тип ссылки
        if (it->socket == clientSocket) {
            clients.erase(it);//удаление клиента после выхода
            break;
        }
    }

    LeaveCriticalSection(&cs);
    string leaveMsg = "[SERVER]: user \"" + clientName + "\" left the chat";
    MsgServer(leaveMsg);
    Chat(leaveMsg);
    closesocket(clientSocket); //освобождение ресурсов сокета клиента
    delete client;
    return 0;
}

int main() {
    int iResult;
    WSADATA wsaData; //инфа о winsock
    iResult = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (iResult != 0) {
        printf("WSAStartup failed: %d\n", iResult);
        return 1;
    }
    InitializeCriticalSection(&cs);
    struct addrinfo hints, * result;
    ZeroMemory(&hints, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_PASSIVE;
    getaddrinfo(NULL, DEFAULT_PORT, &hints, &result);
    SOCKET serverSocket = socket(result->ai_family, result->ai_socktype, result->ai_protocol); //создание сокета
    bind(serverSocket, result->ai_addr, (int)result->ai_addrlen); //привязка сокета
    listen(serverSocket, SOMAXCONN); //ожидание подключений
    MsgServer("Server started");
    freeaddrinfo(result); //освобождение памяти
    while (true) {
        SOCKET clientSocket = accept(serverSocket, NULL, NULL); //принятие подлкючений
        char buffer[BUF_SIZE] = {0};
        recv(clientSocket, buffer, BUF_SIZE - 1, 0);
        buffer[BUF_SIZE - 1] = '\0';
        string name(buffer);
        while (!name.empty() && (name.back() == '\n' || name.back() == '\r')) {
            name.pop_back();
        }

        EnterCriticalSection(&cs);
        Client* newClient = new Client();
        newClient->socket = clientSocket;
        newClient->name = name;
        clients.push_back(*newClient);
        LeaveCriticalSection(&cs);
        string joinMsg = "[SERVER]: user \"" + name + "\" has joined";
        MsgServer(joinMsg);
        Chat(joinMsg, clientSocket);
        CreateThread(NULL, 0, HClient, newClient, 0, NULL);
    }

    DeleteCriticalSection(&cs);
    closesocket(serverSocket);
    WSACleanup();
    return 0;
}