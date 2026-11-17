#include <iostream>
#include <thread>
#include <mutex>

int main() {
    std::mutex m;
    std::thread t([&] {
        std::lock_guard<std::mutex> lock(m);
        std::cout << "Hello from a thread\n";
    });
    t.join();
    return 0;
}