from pathlib import Path
import re
import sqlite3
import time


# Model 层：
# 负责和本地 SQLite 数据库打交道。
# Controller 层不直接写数据库细节，只调用这里的函数。

BASE_DIR = Path(__file__).resolve().parent
DB_PATH = BASE_DIR / "data" / "university.db"


# 这些关键字通常会修改数据库或表结构。
# 只要 SQL 中出现这些词，Controller 层就会要求前端先确认。
DANGEROUS_SQL_WORDS = {
    "insert",
    "update",
    "delete",
    "drop",
    "alter",
    "create",
    "replace",
    "truncate",
}


def get_db():
    """打开 SQLite 数据库连接。每次请求单独打开，用完关闭，简单可靠。"""
    conn = sqlite3.connect(DB_PATH)

    # Row 可以让我们像字典一样读取列名，方便转成 JSON。
    conn.row_factory = sqlite3.Row

    # 开启外键约束。SQLite 默认可能不开，显式打开更接近真实数据库行为。
    conn.execute("PRAGMA foreign_keys = ON")
    return conn


def remove_sql_comments(sql):
    """去掉常见 SQL 注释，避免注释里的 delete/update 误触发确认。"""
    sql = re.sub(r"--.*?$", "", sql, flags=re.MULTILINE)
    sql = re.sub(r"/\*.*?\*/", "", sql, flags=re.DOTALL)
    return sql


def need_confirm(sql):
    """判断 SQL 是否属于危险操作。这里采用保守策略：命中关键字就确认。"""
    clean_sql = remove_sql_comments(sql).lower()
    words = set(re.findall(r"[a-z_]+", clean_sql))
    return bool(words & DANGEROUS_SQL_WORDS)


def rows_to_json(cursor):
    """把 sqlite3 查询结果转换成前端容易展示的结构。"""
    columns = [item[0] for item in cursor.description or []]
    rows = []

    for row in cursor.fetchall():
        rows.append([row[column] for column in columns])

    return {
        "columns": columns,
        "rows": rows,
    }


def get_schema():
    """读取数据库表结构，供 View 层显示 University 数据库有哪些表。"""
    conn = get_db()
    try:
        cursor = conn.execute(
            """
            SELECT name, sql
            FROM sqlite_master
            WHERE type = 'table'
            ORDER BY name
            """
        )
        return [dict(row) for row in cursor.fetchall()]
    finally:
        conn.close()


def execute_sql(sql):
    """执行 SQL，并返回查询结果、影响行数和耗时。"""
    start = time.perf_counter()
    conn = get_db()

    try:
        cursor = conn.execute(sql)

        # 有 description 说明这条 SQL 返回了结果集，比如 SELECT。
        if cursor.description:
            result = rows_to_json(cursor)
            affected_rows = None
        else:
            result = {"columns": [], "rows": []}
            affected_rows = cursor.rowcount
            conn.commit()

        elapsed_ms = round((time.perf_counter() - start) * 1000, 2)

        return {
            "sql": sql,
            "result": result,
            "affectedRows": affected_rows,
            "elapsedMs": elapsed_ms,
            "dangerous": need_confirm(sql),
        }
    except Exception:
        conn.rollback()
        raise
    finally:
        conn.close()
