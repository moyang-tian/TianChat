#include <chrono>
#include <iostream>
#include <grpcpp/grpcpp.h>
#include "message.grpc.pb.h"

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    auto channel = grpc::CreateChannel(argv[1], grpc::InsecureChannelCredentials());
    auto stub = message::ChatService::NewStub(channel);
    grpc::ClientContext context;
    context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(5));
    message::NotifyChatFileReq request;
    request.set_to_uid(1780000001); // No real user in isolated test state.
    request.set_message_id(731);
    message::NotifyChatFileRsp response;
    const auto status = stub->NotifyChatFileMsg(&context, request, &response);
    if (!status.ok() || response.error() != 0 || response.message_id() != 731) {
        std::cerr << "RPC response failed\n";
        return 1;
    }
    std::cout << "RPC PASS offline file-notification handler, message_id=731\n";
    return 0;
}
