#include "../native_session_client.h"

#include <cassert>
#include <string>

int main() {
    gbnet::PendingChatQueue queue;
    assert(queue.Empty());

    for (size_t index = 0; index < gbnet::PendingChatQueue::kCapacity; ++index) {
        assert(queue.Push("message-" + std::to_string(index)));
    }
    assert(!queue.Push("overflow"));
    assert(queue.Front() && *queue.Front() == "message-0");

    queue.PopFront();
    assert(queue.Front() && *queue.Front() == "message-1");
    assert(queue.Push("replacement"));
    assert(!queue.Push(std::string(gbnet::PendingChatQueue::kMaximumMessageBytes + 1, 'x')));

    for (size_t index = 1; index < gbnet::PendingChatQueue::kCapacity; ++index) {
        assert(queue.Front() && *queue.Front() == "message-" + std::to_string(index));
        queue.PopFront();
    }
    assert(queue.Front() && *queue.Front() == "replacement");
    queue.PopFront();
    assert(queue.Empty());
    assert(!queue.Push(""));

    return 0;
}
