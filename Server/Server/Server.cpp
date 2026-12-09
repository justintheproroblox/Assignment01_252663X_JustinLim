
//------------------------------
// Simple multithreaded socket server.
// This server allows multiple clients to connect simultaneously.
// Each connected client is assigned a separate thread to receive messages.
//------------------------------

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <winsock2.h>  // Provides Windows socket programming functions.
#include <iostream>    // Provides input and output functions.

using namespace std;

/// Link with ws2_32.lib (Windows Socket library).
#pragma comment(lib, "Ws2_32.lib")

// Constants used throughout the server.
#define DEFAULT_BUFLEN    8192  // Maximum size of a message buffer.
#define DEFAULT_PORT      7890  // Port number that the server listens on.
#define MAX_SESSION_LIMIT 100   // Maximum number of clients that can connect.

// Stores information about each connected client.
struct SessionInfo {
    SOCKET Socket;                  // Socket handle used to communicate with the client.
    char IPAddress[16];             // Stores the client's IP address.
    char MessageBuffer[DEFAULT_BUFLEN]; // Stores the latest message received.
    int MessageSize;                // Number of bytes in the received message.
    HANDLE hThread;                 // Handle of the thread assigned to this client.
    DWORD dwThreadID;               // ID of the thread assigned to this client.
    CRITICAL_SECTION cs_SessionList; // Prevents multiple threads from accessing shared data simultaneously.
    // Additional client information can be added here.
};

// Array containing information for all connected clients.
// Each array index represents a client's Session ID.
SessionInfo g_SessionList[MAX_SESSION_LIMIT];

// Function declarations.
int add_new_session(SOCKET NewSocket);
void close_session(int SessionIndex);
DWORD WINAPI RecvThread(void* arg);


//----------------------------------------
// Exercise 4: Send a welcome message to a newly connected client.
//----------------------------------------
int send_welcome_message(int ToSessionIndex)
{
    char WelcomeMessage[BUFSIZ];
    int WelcomeMessageLength;

    // Create a welcome message containing the client's Session ID.
    sprintf_s(WelcomeMessage,
        "<Welcome to my Multithreaded server! Your Session ID is %d>",
        ToSessionIndex);

    // Calculate the number of characters in the message.
    WelcomeMessageLength = strlen(WelcomeMessage);

    // Send the welcome message to the newly connected client.
    int Result = send(
        g_SessionList[ToSessionIndex].Socket,
        WelcomeMessage,
        WelcomeMessageLength,
        0
    );

    // Check whether the message was sent successfully.
    if (SOCKET_ERROR == Result)
    {
        printf("Send failed: %d\n", WSAGetLastError());

        // Close the client's session if sending fails.
        close_session(ToSessionIndex);
        return -1;
    }

    return 0;
}


//----------------------------------------
// Exercise 4: Send information about existing clients
// to the newly connected client.
//----------------------------------------
int session_info_message(int ToSessionIndex)
{
    int i;
    char InfoMessage[BUFSIZ];
    int InfoMessageLength;

    // Loop through every available session.
    for (i = 0; i < MAX_SESSION_LIMIT; ++i)
    {
        // Skip empty session slots.
        if (0 == g_SessionList[i].Socket)
            continue;

        // Do not send information about the new client to itself.
        if (ToSessionIndex == i)
            continue;

        // Create a message containing the existing client's Session ID.
        sprintf_s(InfoMessage,
            "<Already connected client with session ID %d>", i);

        InfoMessageLength = strlen(InfoMessage);

        // Send the existing client's information to the new client.
        int Result = send(
            g_SessionList[ToSessionIndex].Socket,
            InfoMessage,
            InfoMessageLength,
            0
        );

        // Check whether the message was sent successfully.
        if (SOCKET_ERROR == Result)
        {
            printf("Send failed: %d\n", WSAGetLastError());
            close_session(ToSessionIndex);
            return -1;
        }
    }

    return 0;
}


//----------------------------------------
// Exercise 4: Notify existing clients that a new client has connected.
//----------------------------------------
int send_notice_message(int NewSessionIndex)
{
    int i;
    char InfoMessage[BUFSIZ];
    int InfoMessageLength;

    // Loop through every connected client.
    for (i = 0; i < MAX_SESSION_LIMIT; ++i)
    {
        // Skip empty session slots.
        if (0 == g_SessionList[i].Socket)
            continue;

        // Do not send the notification to the newly connected client.
        if (NewSessionIndex == i)
            continue;

        // Create a notification containing the new client's Session ID.
        sprintf_s(InfoMessage,
            "<New client has connected. Session ID is %d>",
            NewSessionIndex);

        InfoMessageLength = strlen(InfoMessage);

        // Send the notification to the existing client.
        int Result = send(
            g_SessionList[i].Socket,
            InfoMessage,
            InfoMessageLength,
            0
        );

        // Check whether the message was sent successfully.
        if (SOCKET_ERROR == Result)
        {
            printf("Send failed: %d\n", WSAGetLastError());

            // Close the new client's session if sending fails.
            close_session(NewSessionIndex);
            return -1;
        }
    }

    return 0;
}

// Send a list of currently connected Session IDs
int send_session_list(int ToSessionIndex)
{
    char ListMessage[DEFAULT_BUFLEN] = { 0 };
    char SessionMessage[100];

    // Add the list header
    strcpy_s(ListMessage, "*** Connected Session ID ***\n");

    // Loop through all available sessions
    for (int i = 0; i < MAX_SESSION_LIMIT; ++i)
    {
        // Skip empty session slots
        if (0 == g_SessionList[i].Socket)
            continue;


        sprintf_s(SessionMessage, "[%d]\n", i);

        // Append the Session ID to the list
        strcat_s(ListMessage, SessionMessage);
    }
    // Add the list footer
    strcat_s(ListMessage, "*** End of List ***");

    int ListMessageLength = strlen(ListMessage);

    // Send the list to the client
    int Result = send(
        g_SessionList[ToSessionIndex].Socket,
        ListMessage,
        ListMessageLength,
        0
    );

    // Check whether the message was sent successfully.
    if (SOCKET_ERROR == Result)
    {
        printf("Send failed: %d\n", WSAGetLastError());

        // Close the new client's session if sending fails.
        close_session(ToSessionIndex);
        return -1;
    }

    return 0;
}


// Send quit message to all connected clients
int send_quit_message(int LeavingSessionIndex)
{
    char QuitMessage[BUFSIZ];

    // Create a message containing the departing client's Session ID.
    sprintf_s(QuitMessage,
        "<Client with Session ID %d has left the server>",
        LeavingSessionIndex);

    int QuitMessageLength = strlen(QuitMessage);

    // Loop through all connected clients
    for (int i = 0; i < MAX_SESSION_LIMIT; ++i)
    {
        // Skip empty session slots
        if (0 == g_SessionList[i].Socket)
            continue;

        // Do not send message to the client who is leaving
        if (LeavingSessionIndex == i)
            continue;

        // Notify the remaining clients
        int Result = send(
            g_SessionList[i].Socket,
            QuitMessage,
            QuitMessageLength,
            0
        );

        if (SOCKET_ERROR == Result)
        {
            printf("Send failed: %d\n", WSAGetLastError());
            return -1;
        }
    }

    return 0;
}


//----------------------------------------
// Send a private message (whisper) to one specific client.
// The message format is:
// /SessionID Message
//
// Example:
// /2 Hello!
// This sends "Hello!" to the client with Session ID 2.
//----------------------------------------
int whisper_to_one(char Message[], int MessageLength, int SessionIndex)
{
    int MsgPos;
    int ToSessionID;

    // Stores the target client's Session ID as a string.
    char TargetSocket[BUFSIZ] = { 0 };

    // Message displayed when the private message cannot be sent.
    char FailMessage[] = "<Fail to send a message>";
    int FailMessageLength = strlen(FailMessage);

    // Messages displayed after successfully sending the private message.
    char SuccessMessage[BUFSIZ];
    int SuccessMessageLength;

    // Stores the actual private message that will be sent.
    char WhisperMessage[BUFSIZ];
    int WhisperMessageLength;

    // Start reading at index 1 because index 0 contains '/'.
    // Continue reading until a space is found.
    // The characters before the space represent the target Session ID.
    for (MsgPos = 3;
        MsgPos < MessageLength && MsgPos - 3 < BUFSIZ - 1;
        ++MsgPos)
    {
        if (' ' == Message[MsgPos])
            break;

        // Copy each character of the Session ID into TargetSocket.
        TargetSocket[MsgPos - 3] = Message[MsgPos];
    }

    // Add the null terminator to mark the end of the Session ID string.
    TargetSocket[MsgPos - 3] = '\0';

    // Check whether a space exists after the Session ID.
    // A space is required to separate the Session ID from the message.
    if (MsgPos >= MessageLength || Message[MsgPos] != ' ')
    {
        send(
            g_SessionList[SessionIndex].Socket,
            FailMessage,
            FailMessageLength,
            0
        );
        return -1;
    }

    bool sent = false;

    // Loop through the session list to find the intended recipient.
    for (ToSessionID = 0;
        ToSessionID < MAX_SESSION_LIMIT;
        ++ToSessionID)
    {
        // Compare the current Session ID with the target Session ID.
        if (ToSessionID == atoi(TargetSocket))
        {
            sent = true;

            // Create the private message.
            // Include the sender's Session ID so the recipient knows who sent it.
            sprintf_s(WhisperMessage,
                "<Sender %d sent:%s>",
                SessionIndex,
                &Message[MsgPos + 1]);

            WhisperMessageLength = strlen(WhisperMessage);

            // Send the private message to the intended recipient.
            send(
                g_SessionList[ToSessionID].Socket,
                WhisperMessage,
                WhisperMessageLength,
                0
            );

            // Inform the sender that the message was sent.
            sprintf_s(SuccessMessage,
                "<Message send to %s>",
                TargetSocket);

            SuccessMessageLength = strlen(SuccessMessage);

            send(
                g_SessionList[SessionIndex].Socket,
                SuccessMessage,
                SuccessMessageLength,
                0
            );

            break;
        }
    }

    // If the target Session ID was not found, notify the sender.
    if (!sent)
    {
        send(
            g_SessionList[SessionIndex].Socket,
            FailMessage,
            FailMessageLength,
            0
        );
        return -1;
    }

    return 0;
}


//----------------------------------------
// Broadcast a message to all connected clients.
// FromSessionIndex represents the client who sent the message.
//----------------------------------------
void send_to_all(int FromSessionIndex, char Message[], int MessageLength)
{
    // Loop through all available client sessions.
    for (int i = 0; i < MAX_SESSION_LIMIT; ++i)
    {
        // Skip session slots that are not being used.
        if (0 == g_SessionList[i].Socket)
            continue;

        // Send the received message to the current client.
        int Result = send(
            g_SessionList[i].Socket,
            Message,
            MessageLength,
            0
        );

        // Check whether sending the message failed.
        if (SOCKET_ERROR == Result)
        {
            printf("Send failed: %d\n", WSAGetLastError());

            // Close the session of the client that originally sent the message.
            close_session(FromSessionIndex);
        }
    }
}


//----------------------------------------
// Main function: Entry point of the server.
// Initializes Winsock, creates the listening socket,
// accepts incoming clients and creates a thread for each client.
//----------------------------------------
int main(void)
{
    WSADATA wsaData;                         // Stores Winsock initialization information.
    SOCKET ListenSocket = INVALID_SOCKET;   // Socket that listens for incoming connections.
    SOCKET ClientSocket = INVALID_SOCKET;    // Socket used to communicate with a connected client.
    sockaddr_in ServerAddress;               // Stores the server's IP address and port.
    sockaddr_in ClientAddress;               // Stores the connected client's IP address and port.
    int ClientAddressLen;                    // Stores the size of ClientAddress.
    int Result = 0;                          // Stores the result of socket operations.
    int SessionIndex;                        // Stores the assigned Session ID.

    //----------------------------------------
    // Initialize the session structure array.
    //----------------------------------------
    for (int i = 0; i < MAX_SESSION_LIMIT; i++)
    {
        // Set all bytes in each session structure to zero.
        // This indicates that all session slots are initially empty.
        memset(&g_SessionList[i], '\0', sizeof(struct SessionInfo));
    }

    //----------------------------------------
    // 1. Initialize Winsock.
    //----------------------------------------
    // MAKEWORD(2, 2) requests Winsock version 2.2.
    Result = WSAStartup(MAKEWORD(2, 2), &wsaData);

    if (NO_ERROR != Result)
    {
        printf("Error at WSAStartup()\n");
        return 1;
    }
    else
    {
        printf("WSAStartup success.\n");
    }

    //----------------------------------------
    // 2. Create a listening socket.
    //----------------------------------------
    // AF_INET: Uses IPv4 addresses.
    // SOCK_STREAM: Uses TCP, which provides reliable data transmission.
    // IPPROTO_TCP: Specifies the TCP protocol.
    ListenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (INVALID_SOCKET == ListenSocket)
    {
        printf("socket function failed with error: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }
    else
    {
        printf("socket creation success.\n");
    }

    //----------------------------------------
    // 3-1. Configure the server address.
    //----------------------------------------
    ServerAddress.sin_family = AF_INET;          // Use IPv4.
    ServerAddress.sin_port = htons(DEFAULT_PORT); // Convert port to network byte order.
    ServerAddress.sin_addr.s_addr = htonl(INADDR_ANY);
    // INADDR_ANY allows the server to accept connections through any available network interface.

    //----------------------------------------
    // 3-2. Bind the listening socket.
    //----------------------------------------
    // Associate the listening socket with the server's IP address and port.
    Result = bind(
        ListenSocket,
        (SOCKADDR*)&ServerAddress,
        sizeof(ServerAddress)
    );

    if (SOCKET_ERROR == Result)
    {
        printf("bind failed with error :%d\n", WSAGetLastError());

        // Close the listening socket and release Winsock resources.
        closesocket(ListenSocket);
        WSACleanup();
        return 1;
    }
    else
    {
        printf("bind returned success\n");
    }

    //----------------------------------------
    // 4. Start listening for incoming connections.
    //----------------------------------------
    // SOMAXCONN allows Winsock to use the maximum reasonable connection queue.
    if (SOCKET_ERROR == listen(ListenSocket, SOMAXCONN))
    {
        printf("listen function failed with error: %d\n", WSAGetLastError());
    }

    printf("Listening on socket...\n");

    //----------------------------------------
    // Main server loop.
    // Keeps the server running so that multiple clients can connect.
    //----------------------------------------
    do
    {
        printf("Waiting for client to connect...\n");

        //----------------------------------------
        // 5. Accept an incoming client connection.
        //----------------------------------------
        ClientAddressLen = sizeof(ClientAddress);

        // accept() waits until a client attempts to connect.
        // When a connection is accepted, it returns a new socket
        // that is used to communicate with that particular client.
        ClientSocket = accept(
            ListenSocket,
            (struct sockaddr*)&ClientAddress,
            &ClientAddressLen
        );

        if (INVALID_SOCKET == ClientSocket)
        {
            printf("accept failed with error: %d", WSAGetLastError());

            closesocket(ListenSocket);
            WSACleanup();
            return 1;
        }

        //----------------------------------------
        // Assign a Session ID to the newly connected client.
        //----------------------------------------
        SessionIndex = add_new_session(ClientSocket);

        // Display the client's IP address, port and assigned Session ID.
        printf(
            "Client connected. IP Address:%d.%d.%d.%d, Port Number:%d, SessionIndex:%d\n",
            (ClientAddress.sin_addr.S_un.S_un_b.s_b1),
            (ClientAddress.sin_addr.S_un.S_un_b.s_b2),
            (ClientAddress.sin_addr.S_un.S_un_b.s_b3),
            (ClientAddress.sin_addr.S_un.S_un_b.s_b4),
            ntohs(ClientAddress.sin_port),
            SessionIndex
        );

        //----------------------------------------
        // Create a separate thread for the new client.
        //----------------------------------------
        // RecvThread() will handle receiving messages from this client.
        // SessionIndex is passed as the thread argument so that
        // the thread knows which client it is responsible for.
        g_SessionList[SessionIndex].hThread = CreateThread(
            NULL,
            0,
            RecvThread,          // Function that the new thread will execute.
            (LPVOID)SessionIndex, // Pass the client's Session ID.
            0,
            &g_SessionList[SessionIndex].dwThreadID
        );

        //----------------------------------------
        // Send connection information to clients.
        //----------------------------------------

        // Send a welcome message to the newly connected client.
        send_welcome_message(SessionIndex);

        // Tell the new client which other clients are already connected.
        session_info_message(SessionIndex);

        // Notify existing clients that a new client has connected.
        send_notice_message(SessionIndex);

    } while (1); // Repeat indefinitely until the server is terminated.

    //----------------------------------------
    // Close the listening socket.
    //----------------------------------------
    closesocket(ListenSocket);

    //----------------------------------------
    // 8. Terminate Winsock.
    // Releases resources used by the Winsock DLL.
    //----------------------------------------
    WSACleanup();

    return 0;
}


//----------------------------------------
// Add a newly connected client to the session list.
// Returns the assigned Session ID.
// Returns -1 if all session slots are occupied.
//----------------------------------------
int add_new_session(SOCKET NewSocket)
{
    int SessionIndex;

    // Search through the session list for an empty slot.
    for (SessionIndex = 0;
        SessionIndex < MAX_SESSION_LIMIT;
        SessionIndex++)
    {
        // A socket value of 0 indicates an unused session slot.
        if (0 == g_SessionList[SessionIndex].Socket)
        {
            // Initialize the critical section for this client's session.
            // It protects shared session data when multiple threads access it.
            InitializeCriticalSection(
                &g_SessionList[SessionIndex].cs_SessionList
            );

            // Store the newly connected client's socket.
            g_SessionList[SessionIndex].Socket = NewSocket;

            // Reset the message size because no message has been received yet.
            g_SessionList[SessionIndex].MessageSize = 0;

            // Additional client information can be initialized here.

            // Return the array index as the client's Session ID.
            return SessionIndex;
        }
    }

    // No empty session slot was found.
    return -1;
}


//----------------------------------------
// Close and remove a client's session.
//----------------------------------------
void close_session(int SessionIndex)
{
    // Close the client's socket connection.
    closesocket(g_SessionList[SessionIndex].Socket);

    // Delete the critical section after it is no longer needed.
    DeleteCriticalSection(
        &g_SessionList[SessionIndex].cs_SessionList
    );

    // Display information about the closed connection.
    printf(
        "Connection Closed. SessionIndex:%d, hThread:%d, ThreadID:%d\n",
        SessionIndex,
        g_SessionList[SessionIndex].hThread,
        g_SessionList[SessionIndex].dwThreadID
    );

    // Reset all information in this session structure to zero.
    // This makes the session slot available for another client.
    memset(
        &g_SessionList[SessionIndex],
        '\0',
        sizeof(struct SessionInfo)
    );
}


//----------------------------------------
// Thread function responsible for receiving messages
// from one specific client.
// Each connected client has its own RecvThread.
//----------------------------------------
DWORD WINAPI RecvThread(void* arg)
{
    char RecvBuffer[DEFAULT_BUFLEN]; // Temporarily stores received data.
    int RecvResult;                  // Stores the result returned by recv().
    int SessionIndex;                // Identifies the client handled by this thread.

    // Convert the received thread argument into the client's Session ID.
    SessionIndex = (int)arg;

    // Display information about the newly created thread.
    printf(
        "New thread created for SessionIndex:%d, hThread:%d, ThreadID:%d\n",
        SessionIndex,
        g_SessionList[SessionIndex].hThread,
        g_SessionList[SessionIndex].dwThreadID
    );

    //----------------------------------------
    // Continuously receive messages from the client.
    //----------------------------------------
    while (1)
    {
        // recv() waits for data from the client's socket.
        // It returns the number of bytes received.
        RecvResult = recv(
            g_SessionList[SessionIndex].Socket,
            RecvBuffer,
            DEFAULT_BUFLEN,
            0
        );

        if (0 < RecvResult)
        {
            //----------------------------------------
            // A message was successfully received.
            //----------------------------------------

            // Enter the critical section before modifying shared session data.
            EnterCriticalSection(
                &g_SessionList[SessionIndex].cs_SessionList
            );

            // Copy the received message into the client's MessageBuffer.
            // RecvResult determines how many bytes should be copied.
            memcpy(
                &g_SessionList[SessionIndex].MessageBuffer[0],
                &RecvBuffer,
                RecvResult
            );

            // Store the number of bytes received.
            g_SessionList[SessionIndex].MessageSize = RecvResult;

            // Leave the critical section after modifying the shared data.
            LeaveCriticalSection(
                &g_SessionList[SessionIndex].cs_SessionList
            );

            // Display information about the received message.
            printf(
                "Received from SessionIndex:%d, hThread:%d, ThreadID:%d\n",
                SessionIndex,
                g_SessionList[SessionIndex].hThread,
                g_SessionList[SessionIndex].dwThreadID
            );

            printf(
                "Bytes received  : %d\n",
                g_SessionList[SessionIndex].MessageSize
            );

            printf(
                "Buffer received : %s\n",
                g_SessionList[SessionIndex].MessageBuffer
            );

            // TODO: Process the received packet.
        }
        else if (0 == RecvResult)
        {
            //----------------------------------------
            // recv() returns 0 when the client closes its connection gracefully.
            //----------------------------------------
            printf("Connection closed\n");
            break;
        }
        else
        {
            //----------------------------------------
            // recv() returns SOCKET_ERROR when receiving fails.
            //----------------------------------------
            printf("Recv failed: %d\n", WSAGetLastError());
            break;
        }

        //----------------------------------------
        // Determine whether the received message is a private message
        // or a normal message that should be broadcast to everyone.
        //----------------------------------------

        // Check if the received message is a command
        if ('/' == g_SessionList[SessionIndex].MessageBuffer[0])
        {
            // Whisper message command: /w SessionID message
            if ('w' == g_SessionList[SessionIndex].MessageBuffer[1] &&
                ' ' == g_SessionList[SessionIndex].MessageBuffer[2])
            {
                // Send the message to the specific Session ID.
                whisper_to_one(
                    g_SessionList[SessionIndex].MessageBuffer,
                    g_SessionList[SessionIndex].MessageSize,
                    SessionIndex
                );
            }
            // List connected clients command: /l
            else if ('l' == g_SessionList[SessionIndex].MessageBuffer[1])
            {
                send_session_list(SessionIndex);
            }
            // Quit command: /q
            else if ('q' == g_SessionList[SessionIndex].MessageBuffer[1])
            {
                send_quit_message(SessionIndex);

                // Close the client's session
                close_session(SessionIndex);
                return 0;
            }
        }
        else
        {
            // Messages without any slash commands are sent to all connected clients.
            send_to_all(
                SessionIndex,
                g_SessionList[SessionIndex].MessageBuffer,
                g_SessionList[SessionIndex].MessageSize
            );
        }

        // Additional error checking for socket operations can be added here.
        if (SOCKET_ERROR == RecvResult)
        {
            printf("Send failed: %d\n", WSAGetLastError());
        }
    }

    //----------------------------------------
    // The client has disconnected or an error occurred.
    // Close the session and release its resources.
    //----------------------------------------
    close_session(SessionIndex);

    return 0;
}
