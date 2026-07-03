from flask import Flask

from controllers import register_routes


def create_app():
    """创建 Flask 应用，并注册 Controller 层路由。"""
    app = Flask(__name__)
    register_routes(app)
    return app


# app 是 Flask 命令和测试代码都会使用的应用对象。
app = create_app()


if __name__ == "__main__":
    # debug=True 方便课程作业调试；代码修改后会自动重启服务。
    app.run(host="127.0.0.1", port=5000, debug=True)
