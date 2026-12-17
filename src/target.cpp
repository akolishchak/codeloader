#include <cstdio>
#include <chrono>
#include <thread>

int main() {
    std::printf("Hello from target!\n");
    std::this_thread::sleep_for(std::chrono::seconds(1000));
    return 0;
}
