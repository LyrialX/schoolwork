#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <winsock2.h>
#include <ws2tcpip.h>

#include "http/HttpServer.h"

#include "common/Utils.h"
#include "controllers/QueryController.h"

#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace std;

namespace {

// 用结构体保存一次 HTTP 请求中最关键的三部分。
// 浏览器发来的原始 HTTP 请求其实包含很多内容：
// 请求行、请求头、空行、请求体。
// 本项目只需要 method/path/body，所以抽取成这个简单结构体。
struct HttpRequest {
    // 请求方法，例如 GET 或 POST。
    string method;

    // 请求路径，例如 /、/static/app.js、/api/query。
    string path;

    // 请求体。
    // GET 请求通常为空；POST /api/query 会放 JSON 字符串。
    string body;
};

// 构造一个 HTTP 响应文本。
// 浏览器收到的其实就是这一整段字符串：状态行 + 响应头 + 空行 + 响应体。
string http_response(const string &body, const string &content_type, int status = 200) {
    // 根据状态码设置简短状态文本。
    // HTTP 第一行需要类似 "HTTP/1.1 200 OK" 的格式。
    string status_text = "OK";
    if (status == 204) {
        status_text = "No Content";
    } else if (status == 404) {
        status_text = "Not Found";
    } else if (status == 500) {
        status_text = "Internal Server Error";
    }

    ostringstream out;

    // 状态行：说明 HTTP 版本、状态码、状态文本。
    out << "HTTP/1.1 " << status << " " << status_text << "\r\n";

    // Content-Type 告诉浏览器响应体是什么类型。
    // 例如 text/html 会当网页解析，application/json 会当 JSON 数据处理。
    out << "Content-Type: " << content_type << "; charset=utf-8\r\n";

    // Content-Length 告诉浏览器响应体有多少字节。
    // 这里 body 是 UTF-8 字符串，size() 返回字节数，正好符合 HTTP 要求。
    out << "Content-Length: " << body.size() << "\r\n";

    // 本项目每次请求处理完就关闭连接，代码更简单。
    out << "Connection: close\r\n";

    // 禁止缓存，方便你修改 HTML/CSS/JS 后刷新浏览器立刻看到变化。
    out << "Cache-Control: no-store\r\n";

    // 空行：HTTP 规定响应头和响应体之间必须有一个空行。
    out << "\r\n";

    // 响应体：HTML/CSS/JS/JSON 的实际内容。
    out << body;
    return out.str();
}

// 从 socket 中读取并解析 HTTP 请求。
// 本项目只需要支持简单 GET/POST，所以没有实现完整 HTTP 协议。
HttpRequest parse_request(SOCKET client) {
    string data;

    // 临时缓冲区，每次最多从 socket 里读 8192 字节。
    array<char, 8192> buffer{};

    // 先读取请求头，HTTP 头和 body 之间用空行分隔，即 \r\n\r\n。
    // 只要还没读到这个分隔符，就继续 recv。
    while (data.find("\r\n\r\n") == string::npos) {
        int received = recv(client, buffer.data(), static_cast<int>(buffer.size()), 0);
        if (received <= 0) {
            break;
        }
        data.append(buffer.data(), received);
    }

    // header_end 是请求头结束的位置。
    // header_end + 4 后面的内容就是已经读到的 body 开头。
    size_t header_end = data.find("\r\n\r\n");
    string headers = header_end == string::npos ? data : data.substr(0, header_end);
    string body = header_end == string::npos ? "" : data.substr(header_end + 4);

    // 第一行形如：GET /api/schema HTTP/1.1
    // 这行叫 request line，请求方法和路径就在这里。
    istringstream header_stream(headers);
    string request_line;
    getline(header_stream, request_line);
    if (!request_line.empty() && request_line.back() == '\r') {
        // getline 默认按 \n 分割，所以 Windows/HTTP 行尾的 \r 要手动去掉。
        request_line.pop_back();
    }

    HttpRequest request;

    // 只取前两个字段：method 和 path。
    // 第三个字段 HTTP/1.1 本项目暂时不用。
    istringstream request_parts(request_line);
    request_parts >> request.method >> request.path;

    // POST 请求需要 Content-Length 才知道 body 还有多少字节。
    size_t content_length = 0;
    string line;
    while (getline(header_stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        string lower = to_lower(line);
        if (lower.rfind("content-length:", 0) == 0) {
            // "Content-Length:" 长度是 15，所以 substr(15) 取冒号后面的数字。
            // trim 去掉数字前面的空格。
            content_length = static_cast<size_t>(stoul(trim(line.substr(15))));
        }
    }

    // 如果前面没有一次性读完 body，这里继续读完。
    // fetch POST 时 body 里就是 {"sql":"...","confirmed":false}。
    while (body.size() < content_length) {
        int received = recv(client, buffer.data(), static_cast<int>(buffer.size()), 0);
        if (received <= 0) {
            break;
        }
        body.append(buffer.data(), received);
    }
    if (body.size() > content_length) {
        // 如果一次 recv 多读了内容，按 Content-Length 截断。
        body.resize(content_length);
    }
    request.body = body;
    return request;
}

// send 不保证一次发送完整字符串，所以这里循环发送直到发完。
void send_all(SOCKET client, const string &data) {
    size_t sent_total = 0;
    while (sent_total < data.size()) {
        // data.data() + sent_total 表示从还没发送的位置继续发。
        int sent = send(client, data.data() + sent_total, static_cast<int>(data.size() - sent_total), 0);
        if (sent == SOCKET_ERROR) {
            break;
        }
        // 累加已经成功发送的字节数。
        sent_total += static_cast<size_t>(sent);
    }
}

// 根据请求路径分发处理逻辑。
// 静态页面资源直接读文件；API 请求交给 Controller。
string handle_request(const HttpRequest &request, const filesystem::path &root_dir,
                           const QueryController &controller) {
    try {
        // 主页面。
        // 浏览器访问 http://127.0.0.1:16487/ 时，会返回 views/index.html。
        if (request.method == "GET" && (request.path == "/" || request.path == "/index.html")) {
            return http_response(read_text_file(root_dir / "views" / "index.html"), "text/html");
        }
        // 浏览器会自动请求 favicon.ico，这里返回空内容，避免控制台 404。
        if (request.method == "GET" && request.path == "/favicon.ico") {
            return http_response("", "image/x-icon", 204);
        }
        // 页面样式文件。
        if (request.method == "GET" && request.path == "/static/style.css") {
            return http_response(read_text_file(root_dir / "static" / "style.css"), "text/css");
        }
        // 页面交互脚本。
        if (request.method == "GET" && request.path == "/static/app.js") {
            return http_response(read_text_file(root_dir / "static" / "app.js"), "application/javascript");
        }
        // 获取数据库表结构。
        // 这条路由属于 API，不直接读文件，而是调用 Controller。
        if (request.method == "GET" && request.path == "/api/schema") {
            return http_response(controller.schema_json(), "application/json");
        }
        // 执行用户提交的 SQL。
        // request.body 里保存前端提交的 JSON，请求处理交给 QueryController。
        if (request.method == "POST" && request.path == "/api/query") {
            return http_response(controller.query_json(request.body), "application/json");
        }

        // 没有匹配到任何路由，返回 404。
        return http_response("{\"ok\":false,\"error\":\"Not Found\"}", "application/json", 404);
    } catch (const exception &ex) {
        // 如果读取文件、解析请求、Controller 处理过程中抛出异常，统一返回 500。
        return http_response("{\"ok\":false,\"error\":\"" + json_escape(ex.what()) + "\"}", "application/json",
                             500);
    }
}

}  // namespace

// 保存服务器运行所需的信息。
HttpServer::HttpServer(int port, const filesystem::path &root_dir, const QueryController &controller)
    : port_(port), root_dir_(root_dir), controller_(controller) {}

int HttpServer::run() const {
    // Windows socket 编程必须先调用 WSAStartup。
    // 这一步相当于初始化 Winsock 网络库，否则 socket/bind/listen 等函数不能正常使用。
    WSADATA wsa_data{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        cerr << "WSAStartup failed.\n";
        return 1;
    }

    // 创建 TCP socket。
    // AF_INET 表示 IPv4，SOCK_STREAM 表示 TCP 字节流，IPPROTO_TCP 表示使用 TCP 协议。
    SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == INVALID_SOCKET) {
        cerr << "socket failed.\n";
        WSACleanup();
        return 1;
    }

    // 允许端口在程序重启后更快被重新绑定。
    // 例如刚关闭服务器又马上启动，SO_REUSEADDR 可以减少 “Address already in use” 的情况。
    BOOL reuse = TRUE;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&reuse), sizeof(reuse));

    // 绑定到 127.0.0.1:port_，只允许本机浏览器访问。
    sockaddr_in address{};
    address.sin_family = AF_INET;

    // htons 把主机字节序转换成网络字节序，这是 socket API 的要求。
    address.sin_port = htons(static_cast<unsigned short>(port_));

    // inet_pton 把字符串形式的 IP 地址 "127.0.0.1" 转成二进制形式。
    inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);

    if (bind(server, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == SOCKET_ERROR) {
        cerr << "bind failed on 127.0.0.1:" << port_ << ".\n";
        closesocket(server);
        WSACleanup();
        return 1;
    }

    // 开始监听浏览器连接。
    // SOMAXCONN 表示使用系统允许的最大等待队列长度。
    if (listen(server, SOMAXCONN) == SOCKET_ERROR) {
        cerr << "listen failed.\n";
        closesocket(server);
        WSACleanup();
        return 1;
    }

    cout << "C++ University MySQL server running at http://127.0.0.1:" << port_ << "/\n";

    // 主循环：每来一个浏览器请求，就解析、处理、返回、关闭连接。
    while (true) {
        // accept 会阻塞等待浏览器连接。
        // 当浏览器请求页面、CSS、JS 或 API 时，这里会得到一个 client socket。
        SOCKET client = accept(server, nullptr, nullptr);
        if (client == INVALID_SOCKET) {
            continue;
        }

        // 1. 解析 HTTP 请求。
        HttpRequest request = parse_request(client);

        // 2. 根据路径分发到静态文件或 Controller。
        string response = handle_request(request, root_dir_, controller_);

        // 3. 把 HTTP 响应完整发送回浏览器。
        send_all(client, response);

        // 4. 关闭本次连接。
        // 因为响应头里写了 Connection: close，所以每个请求处理完就关闭。
        shutdown(client, SD_SEND);
        closesocket(client);
    }

    // 理论上当前程序不会走到这里，保留用于完整释放资源。
    closesocket(server);
    WSACleanup();
    return 0;
}
