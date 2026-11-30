///------------------------------
/// Multithreaded socket client
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#endif
#include <winsock2.h>
#include <ws2tcpip.h>    /// inet_pton()
#include <windows.h>
#include <stdio.h>
#include <string.h>

/// Link with ws2_32.lib
#pragma comment(lib, "Ws2_32.lib")

#define DEFAULT_BUFLEN 1024   /// Longest message you can type
#define RECV_BUFLEN    4096   /// Room for several messages at once
#define DEFAULT_PORT   7890

SOCKET g_ConnectSocket = INVALID_SOCKET;   /// Socket connected to server

DWORD WINAPI RecvThread(LPVOID arg)
{
    char RecvBuffer[RECV_BUFLEN];   /// Buffer to recv from socket
    int  Result;                    /// Return value for function result

    while (true)
    {
        /// Keep one byte free so the data always ends with '\0'.
        Result = recv(g_ConnectSocket, RecvBuffer, RECV_BUFLEN - 1, 0);
        if (0 == Result)
        {
            printf("\nConnection closed\n");
            break;
        }
        if (SOCKET_ERROR == Result)
        {
            printf("\nrecv failed: %d\n", WSAGetLastError());
            break;
        }
        RecvBuffer[Result] = '\0';

        /// One recv() can hold several messages, each ending with
        /// '\0'. Print every one of them, not just the first.
        printf("\nBytes received : %d\n", Result);
        int Pos = 0;
        while (Pos < Result)
        {
            char* Message = &RecvBuffer[Pos];
            Pos += (int)strlen(Message) + 1;
            if (Message[0] != '\0')
                printf("Message received : %s\n", Message);
        }
        printf("Enter messages : ");
    }
    return 0;
}

int main(void)
{
    WSADATA     wsaData;                     /// To initialize Winsock
    sockaddr_in ServerAddress;               /// Address of the server
    HANDLE      hThread;
    DWORD       dwThreadID;
    char        MessageBuffer[DEFAULT_BUFLEN];
    int         BufferLen;                   /// Bytes to send
    int         Result;                      /// Function results

    ///----------------------
    /// 1. Initiate use of the Winsock library by a process
    Result = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (NO_ERROR != Result)
    {
        printf("WSAStartup failed: %d\n", Result);
        return 1;
    }

    ///----------------------
    /// 2. Create a new socket for the application
    g_ConnectSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (INVALID_SOCKET == g_ConnectSocket)
    {
        printf("Error at socket(): %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    ///----------------------
    /// The sockaddr_in structure specifies the address family,
    /// IP address, and port of the server to be connected to.
    /// "127.0.0.1" is the loopback address (this computer).
    memset(&ServerAddress, 0, sizeof(ServerAddress));
    ServerAddress.sin_family = AF_INET;
    ServerAddress.sin_port = htons(DEFAULT_PORT);
    inet_pton(AF_INET, "127.0.0.1", &ServerAddress.sin_addr);

    ///----------------------
    /// 3. Establish a connection to the server
    if (SOCKET_ERROR == connect(g_ConnectSocket,
        (SOCKADDR*)&ServerAddress,
        sizeof(ServerAddress)))
    {
        printf("Unable to connect to server: %d\n", WSAGetLastError());
        closesocket(g_ConnectSocket);
        WSACleanup();
        return 1;
    }
    printf("Connected to the server.\n");

    ///----------------------
    /// 4. Create a thread to receive messages
    hThread = CreateThread(NULL, 0,
        RecvThread,   /// Thread function
        NULL,         /// No argument needed
        0, &dwThreadID);
    if (NULL == hThread)
    {
        printf("CreateThread failed: %lu\n", GetLastError());
        closesocket(g_ConnectSocket);
        WSACleanup();
        return 1;
    }
    printf("RecvThread created. ThreadID[%lu]\n", dwThreadID);

    ///----------------------
    /// 5. Read a line from the keyboard and send it, until the
    ///    input ends (Ctrl+Z, then Enter) or sending fails.
    while (true)
    {
        printf("Enter messages : ");
        if (NULL == fgets(MessageBuffer, DEFAULT_BUFLEN, stdin))
            break;
        MessageBuffer[strcspn(MessageBuffer, "\n")] = '\0';
        BufferLen = (int)strlen(MessageBuffer) + 1;  /// include '\0'

        Result = send(g_ConnectSocket, MessageBuffer, BufferLen, 0);
        if (SOCKET_ERROR == Result)
        {
            printf("send failed: %d\n", WSAGetLastError());
            break;
        }
        printf("Bytes sent: %d\n", Result);
    }

    ///----------------------
    /// 6. Close & clean up. shutdown() makes recv() in RecvThread
    ///    return, so we can wait for the thread to end.
    shutdown(g_ConnectSocket, SD_BOTH);
    WaitForSingleObject(hThread, INFINITE);
    CloseHandle(hThread);
    closesocket(g_ConnectSocket);
    WSACleanup();
    return 0;
}
