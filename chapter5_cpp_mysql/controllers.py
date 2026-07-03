from flask import jsonify, render_template, request

from models import execute_sql, get_schema, need_confirm


# Controller 层：
# 负责接收浏览器请求、调用 Model 层、返回 JSON 或页面。
# 真正的页面展示在 templates/index.html，也就是 View 层。


def register_routes(app):
    """集中注册所有路由，让 app.py 保持简洁。"""

    @app.route("/")
    def index():
        """返回主页面，也就是 View 层的 HTML。"""
        return render_template("index.html")

    @app.route("/api/schema")
    def schema():
        """返回数据库表结构。"""
        try:
            tables = get_schema()
            return jsonify({"ok": True, "tables": tables})
        except Exception as exc:
            return jsonify({"ok": False, "error": str(exc)}), 400

    @app.route("/api/query", methods=["POST"])
    def query():
        """执行前端传来的 SQL，并把查询结果或影响行数返回给浏览器。"""
        data = request.get_json(silent=True) or {}
        sql = (data.get("sql") or "").strip()
        confirmed = bool(data.get("confirmed"))

        if not sql:
            return jsonify({"ok": False, "error": "SQL 不能为空。"}), 400

        # 如果是修改/删除/建表等操作，并且前端还没有确认，就先返回确认要求。
        if need_confirm(sql) and not confirmed:
            return jsonify(
                {
                    "ok": False,
                    "requiresConfirmation": True,
                    "message": "检测到该 SQL 可能会修改或删除本地数据库内容，是否继续执行？",
                }
            )

        try:
            result = execute_sql(sql)
            return jsonify({"ok": True, **result})
        except Exception as exc:
            return jsonify({"ok": False, "error": str(exc)}), 400
