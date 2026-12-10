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
#include <string>

/// Link with ws2_32.lib
#pragma comment(lib, "Ws2_32.lib")

#define DEFAULT_BUFLEN 1024   /// Longest message you can type
#define RECV_BUFLEN    4096   /// Room for several messages at once
#define DEFAULT_PORT   7890

SOCKET g_ConnectSocket = INVALID_SOCKET;   /// Socket connected to server

// Stores incoming data until a complete packet is received.
char g_PacketBuffer[RECV_BUFLEN];
int g_PacketSize = 0;


//----------------------------------------
// Add packet markers and send a message to the server.
// Packet format: <Message>
//----------------------------------------
int packet_send(const char Message[])
{
    char Packet[DEFAULT_BUFLEN];

    // Calculate the length of the actual message.
    int MessageLength = (int)strlen(Message);

    // Check whether the message can fit inside the packet buffer.
    if (MessageLength + 2 >= DEFAULT_BUFLEN)
        return -1;

    // Add the packet header.
    Packet[0] = '<';

    // Copy the actual message after the header.
    memcpy(&Packet[1], Message, MessageLength);

    // Add the packet trailer.
    Packet[MessageLength + 1] = '>';

    // Calculate the total packet size.
    int PacketLength = MessageLength + 2;

    // Keep track of how many bytes have been sent.
    int TotalSent = 0;

    // Continue sending until the entire packet has been sent.
    while (TotalSent < PacketLength)
    {
        int Sent = send(
            g_ConnectSocket,
            &Packet[TotalSent],
            PacketLength - TotalSent,
            0
        );

        // Check whether sending failed.
        if (Sent == SOCKET_ERROR || Sent == 0)
            return -1;

        // Update the number of bytes successfully sent.
        TotalSent += Sent;
    }

    return 0;
}


//----------------------------------------
// Append newly received data to PacketBuffer.
//----------------------------------------
int packet_assemble(const char RecvBuffer[], int RecvSize)
{
    // Check whether the received data can fit into PacketBuffer.
    if (g_PacketSize + RecvSize >= RECV_BUFLEN)
    {
        g_PacketSize = 0;
        memset(g_PacketBuffer, '\0', RECV_BUFLEN);
        return -1;
    }

    // Append the newly received data to the existing packet buffer.
    memcpy(
        &g_PacketBuffer[g_PacketSize],
        RecvBuffer,
        RecvSize
    );

    // Update the number of bytes stored.
    g_PacketSize += RecvSize;

    // Add a null terminator.
    g_PacketBuffer[g_PacketSize] = '\0';

    return 0;
}


//----------------------------------------
// Extract one complete packet from PacketBuffer.
// Returns:
//  1 = A complete message was extracted.
//  0 = No complete message is available yet.
// -1 = The message is too large.
//----------------------------------------
int packet_extract(char Message[], int MessageBufferSize)
{
    int Start = -1;
    int End = -1;

    // Find the beginning of a packet ('<').
    for (int i = 0; i < g_PacketSize; ++i)
    {
        if (g_PacketBuffer[i] == '<')
        {
            Start = i;
            break;
        }
    }

    // No packet header was found.
    if (Start == -1)
    {
        g_PacketSize = 0;
        g_PacketBuffer[0] = '\0';
        return 0;
    }

    // Remove any unwanted data before the packet header.
    if (Start > 0)
    {
        memmove(
            g_PacketBuffer,
            &g_PacketBuffer[Start],
            g_PacketSize - Start
        );

        g_PacketSize -= Start;
        g_PacketBuffer[g_PacketSize] = '\0';
    }

    // Find the end of the packet ('>').
    for (int i = 1; i < g_PacketSize; ++i)
    {
        if (g_PacketBuffer[i] == '>')
        {
            End = i;
            break;
        }
    }

    // No packet trailer was found yet.
    // Wait for more data from the server.
    if (End == -1)
        return 0;

    // Calculate the actual message length.
    int MessageLength = End - 1;

    // Check whether the message can fit into Message.
    if (MessageLength >= MessageBufferSize)
        return -1;

    // Copy the message without '<' and '>'.
    memcpy(Message, &g_PacketBuffer[1], MessageLength);
    Message[MessageLength] = '\0';

    // Remove the extracted packet from PacketBuffer.
    int RemainingSize = g_PacketSize - (End + 1);

    memmove(
        g_PacketBuffer,
        &g_PacketBuffer[End + 1],
        RemainingSize
    );

    g_PacketSize = RemainingSize;
    g_PacketBuffer[g_PacketSize] = '\0';

    return 1;
}



DWORD WINAPI RecvThread(LPVOID arg)
{
    char RecvBuffer[RECV_BUFLEN];
    char MessageBuffer[RECV_BUFLEN];

    int Result;
    int ExtractResult;

    while (true)
    {
        // Receive data from the server.
        Result = recv(
            g_ConnectSocket,
            RecvBuffer,
            RECV_BUFLEN,
            0
        );

        if (0 == Result)
        {
            printf("\nConnection closed\n");

            ExitProcess(0);
        
        }

        if (SOCKET_ERROR == Result)
        {
            printf("\nrecv failed: %d\n", WSAGetLastError());
            break;
        }

        // Add the newly received data to PacketBuffer.
        if (packet_assemble(RecvBuffer, Result) == -1)
        {
            printf("Packet buffer is full.\n");
            continue;
        }

        // Extract all complete packets from PacketBuffer.
        while (true)
        {
            ExtractResult = packet_extract(
                MessageBuffer,
                RECV_BUFLEN
            );

            // No complete packet is available yet.
            if (ExtractResult == 0)
                break;

            // The extracted message is too large.
            if (ExtractResult == -1)
            {
                printf("Packet message is too large.\n");

                // Clear the packet buffer.
                g_PacketSize = 0;
                g_PacketBuffer[0] = '\0';

                break;
            }

            // Display the extracted message.
            printf("\nMessage received: %s\n", MessageBuffer);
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
        // Send the message using packet_send().
        Result = packet_send(MessageBuffer);

        if (Result == -1)
        {
            printf("send failed: %d\n", WSAGetLastError());
            break;
        }

        printf("Message sent successfully.\n");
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
