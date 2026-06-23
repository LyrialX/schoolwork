#include "models/MySQLModel.h"

#include <mysql/mysql.h>

#include <sstream>
#include <stdexcept>

using namespace std;

namespace {

// 数据库连接信息。
// MySQL 跑在 Docker 容器中，但端口 3306 已经映射到本机，所以 C++ 直接连 127.0.0.1:3306。
// 这些常量只放在 MySQLModel.cpp 里，说明它们属于数据库访问层的内部细节，
// Controller 和 View 不需要知道用户名、密码、数据库名。
const string MYSQL_HOST = "127.0.0.1";
const string MYSQL_USER = "university_user";
const string MYSQL_PASSWORD = "University_123456";
const string MYSQL_DATABASE = "university";
const unsigned int DB_PORT = 3306;

// 把 MySQL 连接对象中的错误信息保存到 QueryResult，方便 Controller 返回给前端。
void fill_error(QueryResult &result, MYSQL *conn) {
    // 约定 exit_code 为 1 表示本次数据库操作失败。
    result.exit_code = 1;

    // mysql_error(conn) 是 MySQL C API 提供的错误字符串。
    // 例如密码错误、SQL 语法错误、表不存在时，这里会拿到具体原因。
    result.raw_output = mysql_error(conn);
}

// 读取 SELECT/SHOW/DESC 这类语句返回的结果集。
// conn 是已经连接并且已经执行过 mysql_query 的 MySQL 连接对象。
QueryResult read_select_result(MYSQL *conn) {
    QueryResult result;

    // mysql_store_result 会把服务器返回的结果集取到客户端内存中。
    // 对课程作业里的 University 小数据集来说，一次性取到内存最简单。
    // 如果是很大的生产数据库，也可以考虑 mysql_use_result 逐行读取。
    MYSQL_RES *res = mysql_store_result(conn);

    if (res == nullptr) {
        // field_count 为 0 表示语句成功执行，但没有结果集。
        // 例如某些不返回表格的语句误传了 expect_result=true，就可能进入这里。
        if (mysql_field_count(conn) == 0) {
            return result;
        }

        // field_count 不为 0 但 res 为空，说明 MySQL 在取结果集时发生了错误。
        fill_error(result, conn);
        return result;
    }

    // 先读取列名，保存到 result.columns。
    // MYSQL_FIELD 里包含字段名、字段类型、字段长度等信息；
    // 本页面只需要列名，所以这里只取 fields[i].name。
    int column_count = mysql_num_fields(res);
    MYSQL_FIELD *fields = mysql_fetch_fields(res);
    for (int i = 0; i < column_count; ++i) {
        result.columns.push_back(fields[i].name);
    }

    // 再逐行读取数据，保存到 result.rows。
    // MYSQL_ROW 可以理解成 char**，也就是一行里每个字段的 C 字符串指针。
    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr) {
        // mysql_fetch_lengths 可以拿到每个字段的真实长度，避免字符串里有特殊字符时截断。
        // 如果只用 string(row[i])，遇到二进制 0 字符时可能提前结束；
        // 使用 string(row[i], lengths[i]) 会按真实长度构造字符串。
        unsigned long *lengths = mysql_fetch_lengths(res);
        vector<string> values;
        for (int i = 0; i < column_count; ++i) {
            if (row[i] == nullptr) {
                // SQL 的 NULL 不是空字符串。
                // 这里转成文本 "NULL"，方便前端直接显示。
                values.push_back("NULL");
            } else {
                values.push_back(string(row[i], lengths[i]));
            }
        }
        result.rows.push_back(values);
    }

    // C API 手动申请的结果集需要手动释放。
    mysql_free_result(res);
    return result;
}

}  // namespace

QueryResult MySQLModel::execute(const string &sql, bool expect_result) const {
    // 这个函数是 Model 层最核心的函数，执行流程是：
    // 1. mysql_init 创建连接句柄；
    // 2. mysql_real_connect 连接 MySQL；
    // 3. mysql_set_character_set 设置字符集；
    // 4. mysql_query 执行 SQL；
    // 5. 根据 SQL 类型读取结果集或 affected_rows；
    // 6. mysql_close 关闭连接。

    // 初始化一个 MySQL 连接句柄。
    // MYSQL 是 MySQL C API 的连接对象类型，后续所有 mysql_* 函数都依赖它。
    MYSQL *conn = mysql_init(nullptr);
    if (conn == nullptr) {
        // mysql_init 失败通常是客户端库内部资源不足，属于无法继续执行的错误。
        throw runtime_error("无法初始化 MySQL 连接。");
    }

    QueryResult result;

    // 通过标准 MySQL/MariaDB C API 连接数据库。
    // 参数含义依次是：
    // conn：连接句柄；
    // host/user/password/database：连接信息；
    // DB_PORT：MySQL 端口；
    // nullptr：不指定 Unix socket，Windows 下通常不用；
    // 0：不额外指定连接选项。
    if (mysql_real_connect(conn, MYSQL_HOST.c_str(), MYSQL_USER.c_str(), MYSQL_PASSWORD.c_str(),
                           MYSQL_DATABASE.c_str(), DB_PORT, nullptr, 0) == nullptr) {
        // 连接失败时，例如 Docker 没启动、密码错误、端口不通，会进入这里。
        fill_error(result, conn);
        mysql_close(conn);
        return result;
    }

    // 设置连接字符集，保证中文等内容正常传输。
    // utf8mb4 是 MySQL 推荐的 UTF-8 字符集，可以完整支持中文和更多 Unicode 字符。
    mysql_set_character_set(conn, "utf8mb4");

    // 执行用户提交的 SQL。
    // mysql_query 只负责“把 SQL 发给 MySQL 并执行”，
    // 如果是 SELECT，真正的数据还要在后面通过 mysql_store_result 取回来。
    if (mysql_query(conn, sql.c_str()) != 0) {
        // 语法错误、表不存在、字段不存在、权限不足等都会在这里返回非 0。
        fill_error(result, conn);
        mysql_close(conn);
        return result;
    }

    if (expect_result) {
        // SELECT/SHOW/DESC 等语句需要读取结果集。
        // 读取出来后统一保存成 QueryResult.columns 和 QueryResult.rows。
        result = read_select_result(conn);
    } else {
        // INSERT/UPDATE/DELETE 等语句不返回表格，这里返回受影响行数。
        // mysql_affected_rows(conn) 是 MySQL C API 提供的函数，
        // 可以告诉我们本次更新影响了多少行。
        result.columns.push_back("affected_rows");
        result.rows.push_back({to_string(mysql_affected_rows(conn))});
    }

    // 每次请求单独打开、关闭连接，逻辑简单，适合课程作业演示。
    // 更复杂的工程里可能会使用连接池，但那会增加额外代码，不适合当前作业重点。
    mysql_close(conn);
    return result;
}

vector<TableInfo> MySQLModel::get_schema() const {
    // information_schema.columns 是 MySQL 自带的系统表，记录所有表和字段信息。
    // 这里查询它，是为了让页面右侧自动展示 university 数据库有哪些表、每张表有哪些列。
    //
    // 查询结果设计成两列：
    // 1. table_name：表名；
    // 2. column_desc：拼好的字段描述，例如 "ID varchar(5) NOT NULL PRIMARY KEY"。
    const string sql =
        "SELECT table_name, CONCAT(column_name, ' ', column_type, "
        "IF(is_nullable='NO', ' NOT NULL', ''), "
        "IF(column_key='PRI', ' PRIMARY KEY', '')) AS column_desc "
        "FROM information_schema.columns "
        "WHERE table_schema = 'university' "
        "ORDER BY table_name, ordinal_position;";
    QueryResult query = execute(sql, true);
    if (query.exit_code != 0) {
        // get_schema 是页面初始化时自动调用的。
        // 如果连表结构都读不到，通常说明数据库连接或权限配置有问题，直接抛出异常给 Controller。
        throw runtime_error(query.raw_output);
    }

    // 查询结果是一行一个字段，这里按 table_name 分组成一张张表。
    vector<TableInfo> tables;
    for (const auto &row : query.rows) {
        if (row.size() < 2) {
            // 正常情况下不会发生；保留这个判断可以避免异常数据导致越界。
            continue;
        }
        // 遇到新的表名时，新建一个 TableInfo。
        // 因为 SQL 已经 ORDER BY table_name，所以同一张表的字段会连续出现。
        if (tables.empty() || tables.back().name != row[0]) {
            tables.push_back(TableInfo{row[0], {}});
        }
        // 把字段描述追加到当前表。
        tables.back().columns.push_back(row[1]);
    }
    return tables;
}
