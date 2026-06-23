#include "common/Utils.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <regex>
#include <sstream>
#include <stdexcept>

using namespace std;

namespace {

// 去掉字符串左侧空白字符。
// 这里用匿名 namespace，是为了让 ltrim/rtrim 只在当前 Utils.cpp 内部可见，
// 其他 cpp 文件不能直接调用它们，只能调用下面公开的 trim()。
string ltrim(string value) {
    // find_if 从左往右找第一个“不是空白”的字符。
    // erase(begin, 第一个非空白位置) 就能删掉前面的空格、换行、制表符等。
    value.erase(value.begin(), find_if(value.begin(), value.end(), [](unsigned char ch) {
                    return !isspace(ch);
                }));
    return value;
}

// 去掉字符串右侧空白字符。
string rtrim(string value) {
    // rbegin/rend 表示从右向左遍历。
    // 找到从右边数第一个“不是空白”的字符后，再用 base() 换回普通迭代器。
    value.erase(find_if(value.rbegin(), value.rend(), [](unsigned char ch) {
                    return !isspace(ch);
                }).base(),
                value.end());
    return value;
}

}  // namespace

// 同时去掉左右两侧空白。
string trim(string value) {
    // 先 ltrim 再 rtrim。
    // move(value) 表示把 value 里的内容“移动”给 ltrim，避免多一次字符串拷贝。
    // 对本作业来说不用 move 也能运行，这里只是 C++ 写法上更高效一点。
    return rtrim(ltrim(move(value)));
}

// 把字符串转成小写，方便做 SQL 关键字判断。
string to_lower(string value) {
    // transform 会遍历 value 的每一个字符，把处理后的字符写回原位置。
    // 例如 "SELECT" 会变成 "select"，之后就可以统一判断关键字。
    transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(tolower(ch));
    });
    return value;
}

// 把普通字符串转成 JSON 字符串中安全的形式。
// 例如引号要变成 \"，换行要变成 \n。
// 为什么需要这个函数：
// 后端返回 JSON 时，如果字符串里直接出现双引号、反斜杠、换行，
// 浏览器解析 JSON 就可能失败，所以必须先转义。
string json_escape(const string &value) {
    ostringstream out;
    for (unsigned char ch : value) {
        switch (ch) {
            case '\\':
                // JSON 里反斜杠本身也要写成两个反斜杠。
                out << "\\\\";
                break;
            case '"':
                // JSON 字符串用双引号包裹，所以字符串内部的双引号必须转义。
                out << "\\\"";
                break;
            case '\b':
                out << "\\b";
                break;
            case '\f':
                out << "\\f";
                break;
            case '\n':
                out << "\\n";
                break;
            case '\r':
                out << "\\r";
                break;
            case '\t':
                out << "\\t";
                break;
            default:
                if (ch < 0x20) {
                    // ASCII 0x20 以下是控制字符，不能直接放到 JSON 字符串里。
                    // 这里用 \uXXXX 形式表达。
                    out << "\\u";
                    out << hex << uppercase << static_cast<int>(ch);
                } else {
                    // 普通字符原样写入。
                    out << static_cast<char>(ch);
                }
                break;
        }
    }
    return out.str();
}

// 读取 HTML/CSS/JS 文件内容，HttpServer 返回页面资源时会用到。
string read_text_file(const filesystem::path &path) {
    // ios::binary 表示按字节读取。
    // 对文本文件也可以这样读，优点是不会被 Windows 自动处理换行符。
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("无法读取文件: " + path.string());
    }
    ostringstream buffer;
    // rdbuf() 可以一次性把整个文件流写入字符串流。
    buffer << in.rdbuf();
    return buffer.str();
}

// 去掉 SQL 注释，避免注释里的 delete/update 误触发危险操作确认。
string remove_sql_comments(const string &sql) {
    // 第一条正则删除单行注释：-- 后面直到换行结束。
    string without_line_comments = regex_replace(sql, regex("--[^\\r\\n]*"), "");

    // 第二条正则删除块注释：/* ... */。
    // [\s\S] 表示任意字符，包括换行。
    return regex_replace(without_line_comments, regex("/\\*[\\s\\S]*?\\*/"), "");
}

// 从简单 JSON 文本里取字符串字段。
// 本项目请求体很简单：{"sql":"...","confirmed":true/false}，所以这里没有引入完整 JSON 库。
string first_json_string_value(const string &json, const string &key) {
    // 先找到字段名，例如 key 是 sql，就找 "sql"。
    const string needle = "\"" + key + "\"";
    size_t key_pos = json.find(needle);
    if (key_pos == string::npos) {
        return "";
    }

    // 字段名后面应该跟冒号，例如 "sql": "select ..."。
    size_t colon = json.find(':', key_pos + needle.size());
    if (colon == string::npos) {
        return "";
    }

    // 找到冒号后第一个双引号，这就是字符串值的开头。
    size_t quote = json.find('"', colon + 1);
    if (quote == string::npos) {
        return "";
    }

    string value;

    // escaping 用来记录当前字符前面是否有反斜杠。
    // 例如 JSON 里的 \n 是两个字符，但真实 SQL 里应该变成一个换行符。
    bool escaping = false;
    for (size_t i = quote + 1; i < json.size(); ++i) {
        char ch = json[i];
        if (escaping) {
            // 进入这里说明上一个字符是反斜杠，需要把转义序列还原。
            switch (ch) {
                case 'n':
                    value.push_back('\n');
                    break;
                case 'r':
                    value.push_back('\r');
                    break;
                case 't':
                    value.push_back('\t');
                    break;
                case 'b':
                    value.push_back('\b');
                    break;
                case 'f':
                    value.push_back('\f');
                    break;
                default:
                    value.push_back(ch);
                    break;
            }
            escaping = false;
        } else if (ch == '\\') {
            // 遇到反斜杠时先不立刻写入，等下一个字符决定真实含义。
            escaping = true;
        } else if (ch == '"') {
            // 遇到没有被转义的双引号，表示字符串字段结束。
            break;
        } else {
            // 普通字符直接加入结果。
            value.push_back(ch);
        }
    }
    return value;
}

// 从简单 JSON 文本里读取布尔字段，例如 confirmed。
bool json_bool_value(const string &json, const string &key) {
    // 和 first_json_string_value 类似，先定位字段名。
    const string needle = "\"" + key + "\"";
    size_t key_pos = json.find(needle);
    if (key_pos == string::npos) {
        return false;
    }

    // 找到冒号后，剩下部分应该以 true 或 false 开头。
    size_t colon = json.find(':', key_pos + needle.size());
    if (colon == string::npos) {
        return false;
    }
    string rest = to_lower(trim(json.substr(colon + 1)));
    // rfind("true", 0) 的意思是判断 rest 是否以 "true" 开头。
    return rest.rfind("true", 0) == 0;
}

// 判断 SQL 是否可能修改数据库。
// 如果命中这些关键字，Controller 会要求前端先弹窗确认。
bool needs_confirmation(const string &sql) {
    // \b 是单词边界，避免把普通单词中的片段误判为 SQL 关键字。
    // regex_constants::icase 表示忽略大小写，所以 DELETE/delete/Delete 都能识别。
    static const regex dangerous(
        R"(\b(insert|update|delete|drop|alter|create|replace|truncate)\b)",
        regex_constants::icase);

    // 判断前先去掉注释。
    // 例如：select * from student; -- delete
    // 这种 SQL 只是查询，不应该因为注释里有 delete 就弹确认框。
    return regex_search(remove_sql_comments(sql), dangerous);
}

// 判断 SQL 是否预期返回结果集。
// select/show/desc/explain 会返回表格；insert/update/delete 通常不返回表格。
bool is_result_query(const string &sql) {
    // 先删除注释、去掉首尾空白、统一转小写。
    // 这样 "  SELECT ..."、"select ..."、"Select ..." 都能统一处理。
    string clean = to_lower(trim(remove_sql_comments(sql)));

    // rfind("select", 0) == 0 表示 clean 是否以 select 开头。
    // 这里只判断常见会返回结果集的语句，满足课程作业演示需要。
    return clean.rfind("select", 0) == 0 || clean.rfind("show", 0) == 0 ||
           clean.rfind("desc", 0) == 0 || clean.rfind("describe", 0) == 0 ||
           clean.rfind("explain", 0) == 0;
}

// 按 tab 切分一行文本。
vector<string> split_tsv_line(const string &line) {
    vector<string> parts;
    string current;

    // 遍历每个字符，遇到 tab 就结束当前字段。
    for (char ch : line) {
        if (ch == '\t') {
            parts.push_back(current);
            current.clear();
        } else {
            current.push_back(ch);
        }
    }

    // 循环结束后，最后一个字段还没有放入 parts，所以这里补一次。
    parts.push_back(current);
    return parts;
}
