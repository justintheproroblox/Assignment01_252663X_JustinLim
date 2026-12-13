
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

    // Stores incoming data until a complete packet is received.
    char PacketBuffer[DEFAULT_BUFLEN];
    int PacketSize;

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
// Add packet markers and send a message to a client.
// Packet format: <Message>
//----------------------------------------
int packet_send(int ToSessionIndex, const char Message[])
{
    char Packet[DEFAULT_BUFLEN];

    // Calculate the length of the actual message.
    int MessageLength = (int)strlen(Message);

    // Check whether the message can fit inside the packet buffer.
    // Two additional characters are needed for '<' and '>'.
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
            g_SessionList[ToSessionIndex].Socket,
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

int packet_assemble(int SessionIndex, const char RecvBuffer[], int RecvSize)
{

    SessionInfo& Session = g_SessionList[SessionIndex];
    // Check whether the received data can fit into the packet buffer
    if (Session.PacketSize + RecvSize >= DEFAULT_BUFLEN)
    {
        Session.PacketSize = 0;
        memset(Session.PacketBuffer, '\0', DEFAULT_BUFLEN);
        return -1;
    }

    // Append the newly received data to the existing packet buffer
    memcpy(&Session.PacketBuffer[Session.PacketSize],
        RecvBuffer,
        RecvSize);

    // Update the number of bytes stored
    Session.PacketSize += RecvSize;

    // Add a null terminator
    Session.PacketBuffer[Session.PacketSize] = '\0';

    return 0;

}

int packet_extract(int SessionIndex, char Message[], int MessageBufferSize)
{
    SessionInfo& Session = g_SessionList[SessionIndex];

    int Start = -1;
    int End = -1;

    // Find the beginning of a packet ('<').
    for (int i = 0; i < Session.PacketSize; ++i)
    {
        if (Session.PacketBuffer[i] == '<')
        {
            Start = i;
            break;
        }
    }

    // No packet header was found.
    if (Start == -1)
    {
        Session.PacketSize = 0;
        Session.PacketBuffer[0] = '\0';
        return 0;
    }

    // Remove any unwanted data before the packet header.
    if (Start > 0)
    {
        memmove(
            Session.PacketBuffer,
            &Session.PacketBuffer[Start],
            Session.PacketSize - Start
        );

        Session.PacketSize -= Start;
        Session.PacketBuffer[Session.PacketSize] = '\0';
    }

    // Find the end of the packet ('>').
    for (int i = 1; i < Session.PacketSize; ++i)
    {
        if (Session.PacketBuffer[i] == '>')
        {
            End = i;
            break;
        }
    }

    // No packet trailer was found yet.
    // The packet is incomplete, so wait for more data.
    if (End == -1)
        return 0;

    // Calculate the size of the actual message.
    int MessageLength = End - 1;

    // Check whether the message can fit into Message.
    if (MessageLength >= MessageBufferSize)
        return -1;

    // Copy the message without '<' and '>'.
    memcpy(Message, &Session.PacketBuffer[1], MessageLength);
    Message[MessageLength] = '\0';

    // Remove the extracted packet from PacketBuffer.
    int RemainingSize = Session.PacketSize - (End + 1);

    memmove(
        Session.PacketBuffer,
        &Session.PacketBuffer[End + 1],
        RemainingSize
    );

    Session.PacketSize = RemainingSize;
    Session.PacketBuffer[RemainingSize] = '\0';

    // A complete packet was successfully extracted.
    return 1;
}


//----------------------------------------
// Exercise 4: Send a welcome message to a newly connected client.
//----------------------------------------
int send_welcome_message(int ToSessionIndex)
{
    char WelcomeMessage[BUFSIZ];
    int WelcomeMessageLength;

    sprintf_s(WelcomeMessage,
        "Welcome to my Multithreaded server! Your Session ID is %d. Type /h for a list of chat commands.",
        ToSessionIndex);

    // Send the message using packet_send().
    int Result = packet_send(ToSessionIndex, WelcomeMessage);

    if (Result == -1)
    {
        printf("Send failed: %d\n", WSAGetLastError());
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
            "Already connected client with session ID %d", i);

        InfoMessageLength = strlen(InfoMessage);

        // Send the existing client's information to the new client.
        int Result = packet_send(ToSessionIndex, InfoMessage);

        if (Result == -1)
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
            "New client has connected. Session ID is %d",
            NewSessionIndex);

        InfoMessageLength = strlen(InfoMessage);

        // Send the notification to the existing client.
        int Result = packet_send(
            i,
            InfoMessage
        );

        // Check whether the message was sent successfully.
        if (Result == -1)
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
    int Result = packet_send(ToSessionIndex, ListMessage);


    if (Result == -1)
    {
        printf("Send failed: %d\n", WSAGetLastError());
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
        "Client with Session ID %d has left the server",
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
        int Result = packet_send(
            i,
            QuitMessage
        );

        if (Result == -1)
        {
            printf("Send failed: %d\n", WSAGetLastError());
        }
    }

    return 0;
}

// Send help message to the client
int send_help_message(int ToSessionIndex)
{
    char HelpMessage[] =
        "*** How to use this program ***\n"
        " - Send direct message to a user : /w [SessionID] Message\n"
        " - Show connected user list      : /l\n"
        " - Quit and close the connection : /q\n"
        " - Otherwise, all text will be broadcast to all connected clients\n"
        "*** End of Help ***";

    int HelpMessageLength = strlen(HelpMessage) + 1; // +1 for the terminator

    // Send the help message to the client
    int Result = packet_send(
        ToSessionIndex,
        HelpMessage
    );

    if (Result == -1)
    {
        printf("Send failed: %d\n", WSAGetLastError());
        close_session(ToSessionIndex);
        return -1;
    }

    return 0;
}


bool contains_banned_word(const char Message[])
{
    // List of banned words.
    const char* BannedWords[] =
    {
        "shit",
        "fuck",
        "bitch",
        "slut",
        "cunt"
    };

    // Make a copy of the message.
    char LowerMessage[DEFAULT_BUFLEN];
    strcpy_s(LowerMessage, Message);

    // Convert the copied message to lowercase.
    // This makes the check ignore uppercase and lowercase differences.
    _strlwr_s(LowerMessage, sizeof(LowerMessage));

    // Check every banned word.
    for (int i = 0; i < 5; ++i)
    {
        // Check whether the message contains the current banned word.
        if (strstr(LowerMessage, BannedWords[i]) != NULL)
        {
            return true;
        }
    }   

    // No banned words were found.
    return false;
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
    char FailMessage[] = "Fail to send a message";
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
        packet_send(
            SessionIndex,
            FailMessage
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
                "Sender %d sent:%s",
                SessionIndex,
                &Message[MsgPos + 1]);

            WhisperMessageLength = strlen(WhisperMessage);

            // Send the private message to the intended recipient.
            packet_send(
                ToSessionID,
                WhisperMessage
            );

            // Inform the sender that the message was sent.
            sprintf_s(SuccessMessage,
                "Message send to %s",
                TargetSocket);

            SuccessMessageLength = strlen(SuccessMessage);

            packet_send(
                SessionIndex,
                SuccessMessage
            );

            break;
        }
    }

    // If the target Session ID was not found, notify the sender.
    if (!sent)
    {
        packet_send(
            SessionIndex,
            FailMessage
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
        int Result = packet_send(
            i,
            Message
        );

        // Check whether sending the message failed.
        if (Result == -1)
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

            // Initialise the packet buffer for the new client.
            memset(g_SessionList[SessionIndex].PacketBuffer, '\0', DEFAULT_BUFLEN);
            g_SessionList[SessionIndex].PacketSize = 0;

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
            // Add the newly received data to the packet buffer.
            if (packet_assemble(SessionIndex, RecvBuffer, RecvResult) == -1)
            {
                printf("Packet buffer is full.\n");
                continue;
            }

            // Try to extract complete packets from the packet buffer.
            int ExtractResult;

            while (true)
            {
                ExtractResult = packet_extract(
                    SessionIndex,
                    g_SessionList[SessionIndex].MessageBuffer,
                    DEFAULT_BUFLEN
                );

                // No complete packet is available yet.
                if (ExtractResult == 0)
                    break;

                // The extracted message is too large.
                if (ExtractResult == -1)
                {
                    printf("Packet message is too large.\n");

                    // Clear the packet buffer to discard the invalid data.
                    g_SessionList[SessionIndex].PacketSize = 0;
                    g_SessionList[SessionIndex].PacketBuffer[0] = '\0';

                    break;
                }

                // A complete packet was successfully extracted.
                // Calculate the length of the actual message.
                g_SessionList[SessionIndex].MessageSize =
                    (int)strlen(g_SessionList[SessionIndex].MessageBuffer);

                printf("Received from SessionIndex: %d\n", SessionIndex);
                printf("Message received: %s\n",
                    g_SessionList[SessionIndex].MessageBuffer);

                // Check whether the message contains any banned words.
                if (contains_banned_word(g_SessionList[SessionIndex].MessageBuffer))
                {
                    // Inform the sender that the message was blocked.
                    packet_send(SessionIndex, "Your message contains a banned word.");

                    // Skip the rest of this message and continue receiving.
                    continue;
                }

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
                    else if ('h' == g_SessionList[SessionIndex].MessageBuffer[1])
                    {
                        send_help_message(SessionIndex);
                    }
                    else
                    {
                        packet_send(SessionIndex, "This is not a valid command.");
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
            }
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
