// ============================================================================
//  snake_battle / net.hpp —— 局域网联机（Winsock2，非阻塞 TCP + 长度前缀帧）
//
//  帧格式：uint32 小端长度 L（含类型字节） + uint8 类型 + L-1 字节负载
//  读写都在主线程每帧轮询完成，不需要额外线程；局域网延迟足够低。
// ============================================================================
#pragma once

//  Windows 用 Winsock2，Linux / macOS / Android 用 POSIX socket（同一套接口）。
#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <cerrno>
#  include <fcntl.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <sys/socket.h>
#  include <sys/types.h>
#  include <unistd.h>
#endif

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace net {

#ifdef _WIN32
using sock_t = SOCKET;
inline constexpr sock_t kInvalid = INVALID_SOCKET;

/** @brief 进程级 WSA 初始化（只做一次）。 */
inline bool ensure_wsa() {
    static const bool ok = [] {
        WSADATA wd{};
        return WSAStartup(MAKEWORD(2, 2), &wd) == 0;
    }();
    return ok;
}
inline int last_error() { return WSAGetLastError(); }
inline void close_sock(sock_t s) { closesocket(s); }
inline bool would_block(int e) { return e == WSAEWOULDBLOCK || e == WSAEINTR; }
inline bool in_progress(int e) { return e == WSAEWOULDBLOCK; }
#else
using sock_t = int;
inline constexpr sock_t kInvalid = -1;

/** @brief POSIX 不需要初始化。 */
inline bool ensure_wsa() { return true; }
inline int last_error() { return errno; }
inline void close_sock(sock_t s) { ::close(s); }
inline bool would_block(int e) { return e == EAGAIN || e == EWOULDBLOCK || e == EINTR; }
inline bool in_progress(int e) { return e == EINPROGRESS; }
#endif

inline int send_flags() {
#ifdef MSG_NOSIGNAL
    return MSG_NOSIGNAL;   // 对端断开时不要用 SIGPIPE 杀掉进程
#else
    return 0;
#endif
}

// ---------------------------------------------------------------------------
//  二进制读写
// ---------------------------------------------------------------------------
struct Writer {
    std::string b;
    void u8(uint8_t v) { b.push_back((char)v); }
    void u16(uint16_t v) {
        b.push_back((char)(v & 0xFF));
        b.push_back((char)((v >> 8) & 0xFF));
    }
    void u32(uint32_t v) {
        for (int i = 0; i < 4; ++i) b.push_back((char)((v >> (8 * i)) & 0xFF));
    }
    void i32(int32_t v) { u32((uint32_t)v); }
    void f32(float v) {
        uint32_t t = 0;
        std::memcpy(&t, &v, 4);
        u32(t);
    }
    void raw(const void* p, size_t n) { b.append((const char*)p, n); }
    void str(const std::string& s) {
        const size_t n = s.size() < 255 ? s.size() : 255;
        u8((uint8_t)n);
        b.append(s.data(), n);
    }
};

struct Reader {
    const uint8_t* p = nullptr;
    size_t n = 0;
    size_t i = 0;
    bool bad = false;

    Reader() = default;
    Reader(const void* data, size_t len) : p((const uint8_t*)data), n(len) {}

    bool ok() const { return !bad; }
    size_t left() const { return i <= n ? n - i : 0; }
    uint8_t u8() {
        if (i + 1 > n) { bad = true; return 0; }
        return p[i++];
    }
    uint16_t u16() {
        if (i + 2 > n) { bad = true; return 0; }
        const uint16_t v = (uint16_t)(p[i] | ((uint16_t)p[i + 1] << 8));
        i += 2;
        return v;
    }
    uint32_t u32() {
        if (i + 4 > n) { bad = true; return 0; }
        uint32_t v = 0;
        for (int k = 0; k < 4; ++k) v |= (uint32_t)p[i + k] << (8 * k);
        i += 4;
        return v;
    }
    int32_t i32() { return (int32_t)u32(); }
    float f32() {
        const uint32_t t = u32();
        float v = 0.0f;
        std::memcpy(&v, &t, 4);
        return v;
    }
    std::string str() {
        const uint8_t len = u8();
        if (bad || i + len > n) { bad = true; return {}; }
        std::string s((const char*)p + i, len);
        i += len;
        return s;
    }
};

// ---------------------------------------------------------------------------
//  Conn —— 一条已连接或连接中的 TCP 链路
// ---------------------------------------------------------------------------
struct Frame {
    uint8_t type = 0;
    std::string data;
};

struct Conn {
    sock_t s = kInvalid;
    std::string in;
    std::string out;
    bool dead = false;

    Conn() = default;
    explicit Conn(sock_t sock) : s(sock) {}
    Conn(const Conn&) = delete;
    Conn& operator=(const Conn&) = delete;
    ~Conn() { release(); }

    void release() {
        if (s != kInvalid) {
            close_sock(s);
            s = kInvalid;
        }
    }

    /** @brief 组帧并排队：payload 的第一字节由 type 参数提供。 */
    void queue(uint8_t type, const std::string& payload = std::string()) {
        if (dead || s == kInvalid) return;
        Writer w;
        w.u32((uint32_t)(1 + payload.size()));
        w.u8(type);
        w.b.append(payload);
        out.append(w.b);
    }

    /** @brief 尽量把发送队列发出去（非阻塞）。 */
    void flush() {
        if (dead || s == kInvalid) return;
        while (!out.empty()) {
            const int n = (int)::send(s, out.data(), (int)std::min<size_t>(out.size(), 1 << 20), send_flags());
            if (n > 0) {
                out.erase(0, (size_t)n);
            } else if (n < 0) {
                if (would_block(last_error())) break;
                dead = true;
                break;
            } else {
                break;
            }
        }
    }

    /** @brief 读出所有可用数据并拆成完整帧；返回本次新增帧数。 */
    int pump(std::vector<Frame>& frames) {
        if (s == kInvalid) { dead = true; return 0; }
        char buf[4096];
        for (;;) {
            const int n = ::recv(s, buf, sizeof(buf), 0);
            if (n > 0) {
                in.append(buf, (size_t)n);
                if (in.size() > (4u << 20)) { dead = true; break; }   // 异常流量保护
            } else if (n == 0) {
                dead = true;   // 对端关闭
                break;
            } else {
                if (would_block(last_error())) break;
                dead = true;
                break;
            }
        }
        const int before = (int)frames.size();
        while (in.size() >= 4) {
            const uint8_t* p = (const uint8_t*)in.data();
            const uint32_t len = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                                 ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
            if (len == 0 || len > (1u << 20)) { dead = true; break; }
            if (in.size() < 4 + (size_t)len) break;
            Frame f;
            f.type = (uint8_t)in[4];
            f.data.assign(in.data() + 5, (size_t)len - 1);
            frames.push_back(std::move(f));
            in.erase(0, 4 + (size_t)len);
        }
        return (int)frames.size() - before;
    }
};

inline void set_nonblocking(sock_t s) {
#ifdef _WIN32
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
#else
    const int fl = fcntl(s, F_GETFL, 0);
    if (fl >= 0) fcntl(s, F_SETFL, fl | O_NONBLOCK);
    fcntl(s, F_SETFD, FD_CLOEXEC);
#endif
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof(one));
}

// ---------------------------------------------------------------------------
//  Server —— 房主监听
// ---------------------------------------------------------------------------
class Server {
public:
    ~Server() { stop(); }

    bool start(uint16_t port, std::string* err = nullptr) {
        stop();
        if (!ensure_wsa()) { if (err) *err = "Winsock 初始化失败"; return false; }
        sock_t ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (ls == kInvalid) { if (err) *err = "创建监听套接字失败"; return false; }
        int yes = 1;
        setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(port);
        if (bind(ls, (sockaddr*)&addr, sizeof(addr)) != 0) {
            close_sock(ls);
            if (err) *err = "端口被占用或无权监听";
            return false;
        }
        if (listen(ls, 8) != 0) {
            close_sock(ls);
            if (err) *err = "监听失败";
            return false;
        }
        set_nonblocking(ls);
        ls_ = ls;
        sockaddr_in bound{};
        socklen_t blen = sizeof(bound);
        if (getsockname(ls, (sockaddr*)&bound, &blen) == 0) port_ = ntohs(bound.sin_port);
        return true;
    }

    void stop() {
        if (ls_ != kInvalid) {
            close_sock(ls_);
            ls_ = kInvalid;
        }
    }

    bool valid() const { return ls_ != kInvalid; }
    uint16_t port() const { return port_; }

    /** @brief 接受所有已就绪的新连接；返回新建立的 Conn（可能为空）。 */
    std::vector<std::unique_ptr<Conn>> accept() {
        std::vector<std::unique_ptr<Conn>> res;
        if (ls_ == kInvalid) return res;
        for (;;) {
            sockaddr_in from{};
            socklen_t flen = sizeof(from);
            sock_t c = ::accept(ls_, (sockaddr*)&from, &flen);
            if (c == kInvalid) break;
            set_nonblocking(c);
            res.push_back(std::make_unique<Conn>(c));
        }
        return res;
    }

    /** @brief 本机所有非回环 IPv4 地址（用于展示给朋友输入）。 */
    static std::vector<std::string> local_ips() {
        std::vector<std::string> out;
        if (!ensure_wsa()) return out;
        char host[256] = {0};
        if (gethostname(host, sizeof(host)) != 0) return out;
        addrinfo hints{};
        hints.ai_family = AF_INET;
        addrinfo* res = nullptr;
        if (getaddrinfo(host, nullptr, &hints, &res) != 0 || !res) return out;
        for (addrinfo* ai = res; ai; ai = ai->ai_next) {
            if (ai->ai_family != AF_INET) continue;
            char buf[64] = {0};
            if (getnameinfo(ai->ai_addr, (socklen_t)ai->ai_addrlen, buf, sizeof(buf), nullptr, 0,
                            NI_NUMERICHOST) != 0) continue;
            const std::string ip(buf);
            if (ip.rfind("127.", 0) == 0 || ip == "0.0.0.0") continue;
            if (std::find(out.begin(), out.end(), ip) == out.end()) out.push_back(ip);
        }
        freeaddrinfo(res);
        return out;
    }

private:
    sock_t ls_ = kInvalid;
    uint16_t port_ = 0;
};

// ---------------------------------------------------------------------------
//  Client —— 加入房间（非阻塞 connect）
// ---------------------------------------------------------------------------
class Client {
public:
    enum class State { Idle, Connecting, Connected, Failed };

    ~Client() { stop(); }

    bool begin(const std::string& ip, uint16_t port, std::string* err = nullptr) {
        stop();
        if (!ensure_wsa()) { if (err) *err = "Winsock 初始化失败"; return false; }
        sock_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == kInvalid) { if (err) *err = "创建套接字失败"; return false; }
        set_nonblocking(s);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
            close_sock(s);
            if (err) *err = "IP 地址格式不对";
            return false;
        }
        const int rc = ::connect(s, (sockaddr*)&addr, sizeof(addr));
        if (rc != 0) {
            const int e = last_error();
            if (in_progress(e)) {
                struct_.s = s;
                state_ = State::Connecting;
                return true;
            }
            close_sock(s);
            if (err) *err = "无法连接（对方未开房或地址错误）";
            return false;
        }
        struct_.s = s;
        state_ = State::Connected;
        return true;
    }

    void stop() {
        struct_.release();
        struct_.dead = false;
        struct_.in.clear();
        struct_.out.clear();
        state_ = State::Idle;
    }

    /** @brief 推进连接握手；每帧调一次。 */
    State poll_state() {
        if (state_ == State::Connecting) {
            fd_set wf, ef;
            FD_ZERO(&wf);
            FD_ZERO(&ef);
            FD_SET(struct_.s, &wf);
            FD_SET(struct_.s, &ef);
            timeval tv{0, 0};
#ifdef _WIN32
            const int rc = select(0, nullptr, &wf, &ef, &tv);
#else
            const int rc = select(struct_.s + 1, nullptr, &wf, &ef, &tv);
#endif
            if (rc > 0) {
                if (FD_ISSET(struct_.s, &ef)) {
                    state_ = State::Failed;
                    struct_.release();
                } else if (FD_ISSET(struct_.s, &wf)) {
                    int soerr = 0;
                    socklen_t slen = sizeof(soerr);
                    getsockopt(struct_.s, SOL_SOCKET, SO_ERROR, (char*)&soerr, &slen);
                    if (soerr == 0) state_ = State::Connected;
                    else { state_ = State::Failed; struct_.release(); }
                }
            }
        }
        return state_;
    }

    State state() const { return state_; }
    void set_state(State s) { state_ = s; }
    Conn& conn() { return struct_; }

private:
    Conn struct_;
    State state_ = State::Idle;
};

}  // namespace net
