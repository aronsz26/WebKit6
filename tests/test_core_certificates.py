from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import socket
import ssl
import subprocess
import sys
import tempfile
import threading

ROOT = Path(__file__).resolve().parent.parent
PAGE = b"<!doctype html><title>reached</title><p>reached"


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *arguments):
        pass

    def do_GET(self):
        self.server.asked.append(self.path)
        body = self.server.files.get(self.path)
        self.send_response(200 if body else 404)
        self.send_header("Content-Type", "text/html" if body == PAGE else "application/pkix-cert")
        self.send_header("Content-Length", str(len(body or b"")))
        self.end_headers()
        self.wfile.write(body or b"")


class Server(ThreadingHTTPServer):
    drops = 0

    def get_request(self):
        if self.drops:
            # gone before the handshake, the way a bad network does it
            self.drops -= 1
            plain, _ = socket.socket.accept(self.socket)
            plain.close()
            raise OSError("dropped")
        return super().get_request()


def serve(files, chain=None, drops=0):
    server = Server(("127.0.0.1", 0), Handler)
    server.drops = drops
    server.files, server.asked = files, []
    if chain:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(*chain)
        server.socket = context.wrap_socket(server.socket, server_side=True)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, server.server_address[1]


class Makers:
    def __init__(self, directory, port):
        self.directory, self.port = directory, port

    def run(self, *arguments):
        subprocess.run(["openssl", *arguments], cwd=self.directory, check=True, capture_output=True)

    def key(self, name):
        self.run("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", name + ".key")

    # `name` signed by `by`, saying that the one who signed is found at /by.der
    def sign(self, name, key, subject, by=None, ca=True):
        extensions = Path(self.directory) / (name + ".ext")
        extensions.write_text(("basicConstraints=critical,CA:TRUE\n" if ca else "basicConstraints=CA:FALSE\nsubjectAltName=IP:127.0.0.1\n")
                              + (f"authorityInfoAccess=caIssuers;URI:http://127.0.0.1:{self.port}/{by}.der\n" if by else ""))
        self.run("req", "-new", "-key", key + ".key", "-subj", "/CN=" + subject, "-out", name + ".csr")
        signer = ["-CA", by + ".crt", "-CAkey", by + ".key", "-CAcreateserial"] if by else ["-signkey", key + ".key"]
        self.run("x509", "-req", "-in", name + ".csr", *signer, "-days", "30", "-sha256", "-extfile", name + ".ext", "-out", name + ".crt")
        self.run("x509", "-in", name + ".crt", "-outform", "DER", "-out", name + ".der")


def visit(binary, bundle, port):
    with tempfile.TemporaryDirectory(prefix="websix-certificates-") as directory:
        environment = dict(os.environ, WEBSIX_RENDER_SITE_DATA=directory, WEBSIX_RENDER_SETTLE_MS="100", NO_PROXY="127.0.0.1", no_proxy="127.0.0.1")
        result = subprocess.run([binary, str(ROOT / "app/fonts"), str(bundle), f"https://127.0.0.1:{port}/", str(Path(directory) / "page.png"), "320", "400"],
                                capture_output=True, text=True, timeout=30, env=environment)
        return "title reached" in result.stderr, result.stderr[-2500:]


def main():
    binary = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix="websix-certificates-") as directory:
        place = Path(directory)
        issuers, port = serve({})
        make = Makers(directory, port)
        for name in ("old", "root", "middle", "leaf"):
            make.key(name)
        make.sign("old", "old", "old root")
        make.sign("root", "root", "root")
        make.sign("middle", "middle", "middle", "root")
        make.sign("leaf", "leaf", "127.0.0.1", "middle", ca=False)
        # the root once more, signed by the older one that no store has
        make.sign("cross", "root", "root", "old")
        for name in ("old", "root", "middle"):
            issuers.files[f"/{name}.der"] = (place / f"{name}.der").read_bytes()
        text = lambda *names: "".join((place / f"{name}.crt").read_text() for name in names)
        (place / "store.crt").write_text(text("root"))
        (place / "wrong.crt").write_text(text("old"))
        cases = (
            ("cross", ("leaf", "middle", "cross"), "store.crt", True, []),
            ("dropped", ("leaf", "middle"), "store.crt", True, []),
            ("missing", ("leaf",), "store.crt", True, ["/middle.der"]),
            ("stranger", ("leaf", "middle"), "wrong.crt", False, ["/root.der"]),
        )
        for case, names, store, reached, asked in cases:
            (place / "chain.pem").write_text(text(*names))
            server, own = serve({"/": PAGE}, (str(place / "chain.pem"), str(place / "leaf.key")), drops=int(case == "dropped"))
            issuers.asked.clear()
            got, log = visit(binary, place / store, own)
            server.shutdown()
            assert got == reached, (case, got, log)
            assert sorted(set(issuers.asked)) == asked, (case, issuers.asked, log)
        issuers.shutdown()
    print("core certificates: a root that is there is not looked for, a missing link is, only a root of the store counts, "
          "and a dropped connection is tried again")


if __name__ == "__main__":
    main()
