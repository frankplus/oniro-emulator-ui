// SPDX-License-Identifier: Apache-2.0
#include "vnc.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <stdexcept>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define SHUT_RDWR SD_BOTH
#define CLOSE closesocket
#else
#include <arpa/inet.h>
#include <csignal>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#define CLOSE close
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

namespace {
constexpr int32_t ENCODING_RAW = 0;
constexpr int32_t ENCODING_DESKTOP_SIZE = -223;
constexpr int32_t ENCODING_EXTENDED_KEY = -258;
constexpr int MAX_SIDE = 16384;

uint32_t U16(const uint8_t *p) { return p[0] << 8 | p[1]; }
uint32_t U32(const uint8_t *p) { return U16(p) << 16 | U16(p + 2); }
void Put16(std::vector<uint8_t> &to, uint32_t v) { to.push_back(v >> 8 & 255); to.push_back(v & 255); }
void Put32(std::vector<uint8_t> &to, uint32_t v) { Put16(to, v >> 16); Put16(to, v & 0xffff); }
}

Vnc::Vnc(std::string host, int port, std::function<void()> onChange)
    : host_(std::move(host)), port_(port), onChange_(std::move(onChange))
{
#ifdef _WIN32
    WSADATA data;
    WSAStartup(MAKEWORD(2, 2), &data);
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    thread_ = std::thread([this] { Run(); });
}

Vnc::~Vnc()
{
    quit_ = true;
    {
        std::lock_guard<std::mutex> lock(socketMutex_);
        if (socket_ != -1) {
            shutdown(socket_, SHUT_RDWR);
        }
    }
    thread_.join();
}

void Vnc::Run()
{
    while (!quit_) {
        std::intptr_t s = static_cast<std::intptr_t>(socket(AF_INET, SOCK_STREAM, 0));
        sockaddr_in address {};
        address.sin_family = AF_INET;
        address.sin_port = htons(static_cast<uint16_t>(port_));
        inet_pton(AF_INET, host_.c_str(), &address.sin_addr);
        if (s != -1 && connect(s, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0) {
            int on = 1;
            setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&on), sizeof(on));
            {
                std::lock_guard<std::mutex> lock(socketMutex_);
                socket_ = s;
            }
            try {
                Session();
            } catch (const std::exception &) {
                // Lost or refused: tried again below.
            }
            std::lock_guard<std::mutex> lock(socketMutex_);
            socket_ = -1;
        }
        if (s != -1) {
            CLOSE(s);
        }
        extendedKeys_ = false;
        if (state_ == State::RUNNING) {
            state_ = State::STOPPED;
            if (!quit_) {
                onChange_();
            }
        }
        for (int i = 0; i < 6 && !quit_; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
}

void Vnc::Receive(void *to, size_t size)
{
    auto *at = static_cast<char *>(to);
    while (size > 0) {
        auto n = recv(socket_, at, static_cast<int>(std::min<size_t>(size, 1 << 20)), 0);
        if (n <= 0 || quit_) {
            throw std::runtime_error("connection lost");
        }
        at += n;
        size -= static_cast<size_t>(n);
    }
}

void Vnc::Send(const std::vector<uint8_t> &bytes)
{
    std::lock_guard<std::mutex> lock(socketMutex_);
    size_t sent = 0;
    while (socket_ != -1 && sent < bytes.size()) {
        auto n = send(socket_, reinterpret_cast<const char *>(bytes.data() + sent),
            static_cast<int>(bytes.size() - sent), MSG_NOSIGNAL);
        if (n <= 0) {
            return;     // The receiving side notices the loss.
        }
        sent += static_cast<size_t>(n);
    }
}

void Vnc::AskUpdate(bool incremental)
{
    std::vector<uint8_t> m { 3, static_cast<uint8_t>(incremental), 0, 0, 0, 0 };
    Put16(m, static_cast<uint32_t>(width_));
    Put16(m, static_cast<uint32_t>(height_));
    Send(m);
}

void Vnc::Resize(int width, int height)
{
    if (width > MAX_SIDE || height > MAX_SIDE) {
        throw std::runtime_error("bad screen size");
    }
    std::lock_guard<std::mutex> lock(frameMutex_);
    width_ = width;
    height_ = height;
    frame_.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0);
}

void Vnc::Session()
{
    uint8_t b[24];
    Receive(b, 12);                             // version
    if (memcmp(b, "RFB ", 4) != 0) {
        throw std::runtime_error("not a VNC server");
    }
    Send({ 'R', 'F', 'B', ' ', '0', '0', '3', '.', '0', '0', '8', '\n' });
    Receive(b, 1);
    std::vector<uint8_t> types(b[0]);
    Receive(types.data(), types.size());
    if (std::find(types.begin(), types.end(), 1) == types.end()) {
        throw std::runtime_error("the VNC server wants a password");
    }
    Send({ 1 });
    Receive(b, 4);
    if (U32(b) != 0) {
        throw std::runtime_error("refused");
    }
    Send({ 1 });                                // shared
    Receive(b, 24);
    Resize(static_cast<int>(U16(b)), static_cast<int>(U16(b + 2)));
    std::vector<uint8_t> skip(std::min<uint32_t>(U32(b + 20), 4096));
    Receive(skip.data(), skip.size());          // name
    Send({ 0, 0, 0, 0, 32, 24, 0, 1, 0, 255, 0, 255, 0, 255, 0, 8, 16, 0, 0, 0 });      // R, G, B, unused
    std::vector<uint8_t> encodings { 2, 0, 0, 3 };
    for (int32_t e : { ENCODING_RAW, ENCODING_DESKTOP_SIZE, ENCODING_EXTENDED_KEY }) {
        Put32(encodings, static_cast<uint32_t>(e));
    }
    Send(encodings);
    AskUpdate(false);

    std::vector<uint8_t> pixels;
    for (;;) {
        Receive(b, 1);
        if (b[0] == 1) {                        // colour map
            Receive(b, 5);
            skip.resize(U16(b + 3) * 6);
            Receive(skip.data(), skip.size());
            continue;
        }
        if (b[0] == 2) {                        // bell
            continue;
        }
        if (b[0] == 3) {                        // clipboard
            Receive(b, 7);
            for (uint32_t left = U32(b + 3); left > 0; left -= static_cast<uint32_t>(skip.size())) {
                skip.resize(std::min<uint32_t>(left, 65536));
                Receive(skip.data(), skip.size());
            }
            continue;
        }
        if (b[0] != 0) {
            throw std::runtime_error("unknown message");
        }
        Receive(b, 3);
        bool resized = false;
        bool drawn = false;
        for (uint32_t left = U16(b + 1); left > 0; left--) {
            uint8_t r[12];
            Receive(r, 12);
            int x = static_cast<int>(U16(r));
            int y = static_cast<int>(U16(r + 2));
            int w = static_cast<int>(U16(r + 4));
            int h = static_cast<int>(U16(r + 6));
            auto encoding = static_cast<int32_t>(U32(r + 8));
            if (encoding == ENCODING_DESKTOP_SIZE) {
                Resize(w, h);
                resized = true;
            } else if (encoding == ENCODING_EXTENDED_KEY) {
                extendedKeys_ = true;
            } else if (encoding == ENCODING_RAW) {
                if (x + w > width_ || y + h > height_) {
                    throw std::runtime_error("picture outside the screen");
                }
                size_t row = static_cast<size_t>(w) * 4;
                pixels.resize(row * static_cast<size_t>(h));
                Receive(pixels.data(), pixels.size());
                std::lock_guard<std::mutex> lock(frameMutex_);
                for (int i = 0; i < h; i++) {
                    memcpy(&frame_[(static_cast<size_t>(y + i) * static_cast<size_t>(width_) +
                        static_cast<size_t>(x)) * 4], &pixels[row * static_cast<size_t>(i)], row);
                }
                drawn = drawn || row * static_cast<size_t>(h) > 0;
            } else {
                throw std::runtime_error("unknown encoding");
            }
        }
        if (drawn) {
            state_ = State::RUNNING;
            frames_++;
            onChange_();
        }
        AskUpdate(!resized);
    }
}

void Vnc::WithFrame(const std::function<void(const uint8_t *, int, int)> &use)
{
    std::lock_guard<std::mutex> lock(frameMutex_);
    if (!frame_.empty()) {
        use(frame_.data(), width_, height_);
    }
}

void Vnc::Pointer(int x, int y, int buttons)
{
    if (state_ != State::RUNNING) {
        return;
    }
    std::vector<uint8_t> m { 5, static_cast<uint8_t>(buttons) };
    Put16(m, static_cast<uint32_t>(x));
    Put16(m, static_cast<uint32_t>(y));
    Send(m);
}

void Vnc::Key(int scancode, bool down)
{
    if (state_ != State::RUNNING || !extendedKeys_) {
        return;
    }
    std::vector<uint8_t> m { 255, 0 };
    Put16(m, down);
    Put32(m, 0);                                // no key symbol: QEMU uses the scancode
    Put32(m, static_cast<uint32_t>(scancode));
    Send(m);
}
