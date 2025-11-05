#ifndef ASYNC_IPC_MESSAGE_HPP
#define ASYNC_IPC_MESSAGE_HPP

#include <cstdint>
#include <sys/types.h>

namespace async_ipc {

enum class MessageType : long {
    CONNECT = 0x1000,
    CONNECT_RESPONSE = 0x1001,
    REQUEST = 0x1002,
    RESPONSE = 0x1003,
    QUERY = 0x1004,
    QUERY_RESPONSE = 0x1005,
    DISCONNECT = 0x1006,
    DISCONNECT_RESPONSE = 0x1007,
};

enum class RequestType : long{
    VIT = 0x2001,
    MOBILENETV2 = 0x2002,
    XGBOOST = 0x2003,
    PAGERANK = 0x2004,
    TINYYOLOV3 = 0x2004,
    MILVUS_MOBILENETV2 = 0x2005,
    MOBILENETV2INT8 = 0x2006,
    PARAM_SENSITIVITY = 0x2007,
};

struct Connect {
    key_t clientKey;
    bool isDSA;
    key_t clientDSAKey;
};

struct ConnectResponse {
    int returnCode;
};

struct Request {
    long requestType;
    bool isDSA;
    uint64_t inputOffset;
    uint64_t returnOffset;
    uint64_t compRecOffset;
};;

struct Response {
    int returnCode;
    int jobId;
};

struct Query {
    key_t clientKey;
    int jobId;
};

struct QueryResponse {
    long requestType;
    long status;
    int returnCode;
    uint64_t returnOffset;
};

struct Disconnect {
    key_t clientKey;
    bool isDSA;
    key_t clientDSAKey;
};

struct DisconnectResponse {
    int returnCode;

};

struct Message {
    MessageType type;
    key_t clientKey;
    union {
        Connect connect;
        ConnectResponse connectResponse;

        Request request;
        Response response;
        
        Query query;
        QueryResponse queryResponse;

        Disconnect disconnect;
        DisconnectResponse disconnectResponse;
    };
};

} // namespace async_ipc

#endif // ASYNC_IPC_MESSAGE_HPP