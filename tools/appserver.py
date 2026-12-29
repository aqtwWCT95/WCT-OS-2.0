# -*- coding: utf-8 -*-
"""Local HTTP mirror for WCT OS Apps (.wctapp store).
Usage: python tools/appserver.py [port] [dir]
Then in WCT OS: app source http://<host-ip>:8080/  (QEMU user net: http://10.0.2.2:8080/)
"""
import http.server, os, socketserver, sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
port = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
d = sys.argv[2] if len(sys.argv) > 2 else os.path.join(root, "test", "apps-repo")
if not os.path.isdir(d):
    print("apps repo directory not found:", d)
    print("clone https://github.com/aqtwWCT95/WCT-OS-Apps and pass its path")
    sys.exit(1)
os.chdir(d)
class H(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()
    def log_message(self, fmt, *args):
        sys.stderr.write("[appserver] " + (fmt % args) + "\n")
socketserver.TCPServer.allow_reuse_address = True
with socketserver.TCPServer(("0.0.0.0", port), H) as httpd:
    print("WCT App HTTP source:", os.path.abspath(d))
    print("Listening on http://0.0.0.0:%d/  (QEMU: app source http://10.0.2.2:%d/)" % (port, port))
    httpd.serve_forever()