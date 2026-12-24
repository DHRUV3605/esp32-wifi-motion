import json
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT = 8000
events = []  # newest first; cleared when the server stops

PAGE = """<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Motion monitor</title>
<style>
  body { font-family: sans-serif; text-align: center; margin: 2em; }
  #box { font-size: 2em; padding: 1em; border-radius: 12px;
         background: #2e7d32; color: white; }
  #box.on { background: #c62828; }
  ul { list-style: none; padding: 0; }
</style>
</head>
<body>
<h1>Motion monitor</h1>
<div id="box">Connecting...</div>
<h2>History</h2>
<ul id="list"></ul>
<script>
async function update() {
  const box = document.getElementById("box");
  try {
    const data = await (await fetch("/events")).json();
    box.className = data.active ? "on" : "";
    box.textContent = data.active ? "Motion detected!" : "No motion";
    document.getElementById("list").innerHTML =
      data.events.map(t => "<li>" + t + "</li>").join("");
  } catch (e) {
    box.textContent = "Server not reachable";
  }
}
setInterval(update, 1000);
update();
</script>
</body>
</html>
"""


class Handler(BaseHTTPRequestHandler):
    def reply(self, body, kind):
        data = body.encode()
        self.send_response(200)
        self.send_header("Content-Type", kind + "; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path == "/":
            self.reply(PAGE, "text/html")
        elif self.path == "/events":
            active = bool(events) and \
                (datetime.now() - events[0]).total_seconds() < 5
            times = [t.strftime("%d-%m-%Y %H:%M:%S") for t in events]
            self.reply(json.dumps({"active": active, "events": times}),
                       "application/json")
        else:
            self.send_error(404)

    def do_POST(self):
        if self.path != "/motion":
            self.send_error(404)
            return
        self.rfile.read(int(self.headers.get("Content-Length", 0)))
        events.insert(0, datetime.now())
        del events[50:]
        print("Motion at", events[0].strftime("%H:%M:%S"))
        self.reply("ok", "text/plain")

    def log_message(self, *args):
        pass  # keep the terminal clean


print(f"Open http://localhost:{PORT} in your browser")
ThreadingHTTPServer(("0.0.0.0", PORT), Handler).serve_forever()
