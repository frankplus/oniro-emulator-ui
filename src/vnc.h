// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// A client for QEMU's VNC server (RFB 3.8, raw encoding, no password). A thread of its own receives the picture
// and reconnects; the other functions may be called from any thread.
class Vnc {
public:
    enum class State { STARTING, RUNNING, STOPPED };

    // onChange runs on the receiving thread after a new picture or state.
    Vnc(std::string host, int port, std::function<void()> onChange);
    ~Vnc();

    State GetState() const { return state_; }
    // Calls use(pixels, width, height) with the picture as RGBX bytes.
    void WithFrame(const std::function<void(const uint8_t *, int, int)> &use);
    uint64_t Frames() const { return frames_; }
    // Buttons: 1 left, 2 middle, 4 right, 8 wheel up, 16 wheel down.
    void Pointer(int x, int y, int buttons);
    // scancode: PC set 1, with 0x80 added for the keys that have the 0xe0 prefix.
    void Key(int scancode, bool down);

private:
    void Run();
    void Session();
    void Receive(void *to, size_t size);
    void Send(const std::vector<uint8_t> &bytes);
    void AskUpdate(bool incremental);
    void Resize(int width, int height);

    std::string host_;
    int port_;
    std::function<void()> onChange_;
    std::atomic<State> state_ { State::STARTING };
    std::atomic<bool> quit_ { false };
    std::atomic<bool> extendedKeys_ { false };
    std::atomic<uint64_t> frames_ { 0 };
    std::mutex socketMutex_;
    std::intptr_t socket_ = -1;
    std::mutex frameMutex_;
    std::vector<uint8_t> frame_;
    int width_ = 0;
    int height_ = 0;
    std::thread thread_;
};
