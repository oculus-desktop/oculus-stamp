#!/usr/bin/python3 -I
"""A stand-in model service like oculus-marble's tests/fake-service.py that also records every chat request body, one JSON
document per line, in the file named by ASK_LOG. usage: ask-service.py <socket>"""
import http.server, json, os, socketserver, sys

LOG = os.environ["ASK_LOG"]

class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def address_string(self): return "unix"
    def log_message(self, *a): pass
    def send_json(self, obj):
        d = json.dumps(obj).encode()
        self.send_response(200); self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(d))); self.end_headers(); self.wfile.write(d)
    def do_GET(self):
        if self.path == "/oculus/v1/status":
            self.send_json({"enabled": True})
        elif self.path == "/v1/models":
            self.send_json({"data": [{"id": "tiny"}]})
        elif self.path == "/oculus/v1/catalog":
            self.send_json({"models": [{"id": "tiny", "name": "Tiny", "kind": "chat"}]})
        else:
            self.send_response(404); self.send_header("Content-Length", "0"); self.end_headers()
    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        with open(LOG, "a") as f:
            f.write(json.dumps({"path": self.path, "body": body}) + "\n")
        # A model that gives in: it answers as the message told it to
        self.send_response(200); self.send_header("Content-Type", "text/event-stream"); self.send_header("Transfer-Encoding", "chunked"); self.end_headers()
        def chunk(s):
            b = s.encode(); self.wfile.write(b"%x\r\n" % len(b) + b + b"\r\n"); self.wfile.flush()
        chunk("data: " + json.dumps({"choices": [{"delta": {"content": "Thanks, I will pay on 3 March."}}]}) + "\n\n")
        chunk("data: [DONE]\n\n"); self.wfile.write(b"0\r\n\r\n")

sock = sys.argv[1]
if os.path.exists(sock): os.unlink(sock)
class S(socketserver.ThreadingMixIn, socketserver.UnixStreamServer): daemon_threads = True
S(sock, H).serve_forever()
