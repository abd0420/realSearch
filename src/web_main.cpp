// src/web_main.cpp: tiny local web server for realSearch (no external library).
// Serves web/ and three JSON endpoints: /api/stats, /api/search, /api/explain.
// One request at a time, localhost only. Build with `make web`, run from the repo root.
// Platform socket headers come FIRST. If a project header does `using namespace std;` before
// the Windows headers are included, `byte` becomes ambiguous (std::byte vs Windows' byte).
// WIN32_LEAN_AND_MEAN keeps the extra COM/RPC headers (where that typedef lives) out entirely.
#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET Sock;
  #define CLOSESOCK closesocket
  #define BADSOCK INVALID_SOCKET
#else
  #include <sys/socket.h>
  #include <sys/time.h>
  #include <netinet/in.h>
  #include <unistd.h>
  typedef int Sock;
  #define CLOSESOCK close
  #define BADSOCK (-1)
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <string>
#include "core/SearchEngine.h"

static const char* WEB_ROOT = "web";

// ---------- small helpers ----------
static std::string jsonEscape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o;
}
static std::string fnum(double v) { char b[48]; snprintf(b, sizeof b, "%.6f", v); return b; }
static std::string inum(long v)   { char b[32]; snprintf(b, sizeof b, "%ld", v); return b; }

static int hexv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static std::string urlDecode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size() && hexv(s[i + 1]) >= 0 && hexv(s[i + 2]) >= 0) {
            o += (char)(hexv(s[i + 1]) * 16 + hexv(s[i + 2]));
            i += 2;
        } else o += s[i];
    }
    return o;
}
static std::string getParam(const std::string& qs, const std::string& key) {
    size_t i = 0;
    while (i <= qs.size()) {
        size_t amp = qs.find('&', i);
        if (amp == std::string::npos) amp = qs.size();
        std::string pair = qs.substr(i, amp - i);
        size_t eq = pair.find('=');
        std::string k = pair.substr(0, eq);
        std::string v = (eq == std::string::npos) ? "" : pair.substr(eq + 1);
        if (urlDecode(k) == key) return urlDecode(v);
        i = amp + 1;
    }
    return "";
}
static bool endsWith(const std::string& s, const char* suf) {
    size_t n = strlen(suf);
    return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}
static const char* mimeFor(const std::string& p) {
    if (endsWith(p, ".html")) return "text/html; charset=utf-8";
    if (endsWith(p, ".css"))  return "text/css; charset=utf-8";
    if (endsWith(p, ".js"))   return "application/javascript; charset=utf-8";
    if (endsWith(p, ".png"))  return "image/png";
    if (endsWith(p, ".jpg") || endsWith(p, ".jpeg")) return "image/jpeg";
    if (endsWith(p, ".svg"))  return "image/svg+xml";
    if (endsWith(p, ".ico"))  return "image/x-icon";
    return "application/octet-stream";
}
static bool readFile(const std::string& path, std::string& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

// ---------- socket output ----------
static void sendAll(Sock s, const std::string& d) {
    size_t sent = 0;
    while (sent < d.size()) {
        long n = (long)send(s, d.data() + sent, (int)(d.size() - sent), 0);
        if (n <= 0) return;
        sent += (size_t)n;
    }
}
static void respond(Sock c, int code, const char* text, const char* type, const std::string& body) {
    char head[256];
    snprintf(head, sizeof head,
             "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\n"
             "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
             code, text, type, (unsigned long)body.size());
    sendAll(c, head);
    sendAll(c, body);
}
static void respondJson(Sock c, int code, const char* text, const std::string& body) {
    respond(c, code, text, "application/json; charset=utf-8", body);
}

// ---------- API endpoints ----------
static void apiStats(Sock c, const SearchEngine& engine, const std::string& folder) {
    const IndexStats& st = engine.getStats();
    std::string j = "{\"folder\":\"" + jsonEscape(folder) + "\"," +
        "\"numDocs\":" + inum(st.numDocs) + "," +
        "\"vocabSize\":" + inum(st.vocabSize) + "," +
        "\"numEdges\":" + inum(st.numEdges) + "," +
        "\"buildSeconds\":" + fnum(st.buildSeconds) + "}";
    respondJson(c, 200, "OK", j);
}

static void apiSearch(Sock c, const SearchEngine& engine, const std::string& q) {
    if (q.empty()) {
        respondJson(c, 200, "OK", "{\"query\":\"\",\"postfix\":\"\",\"elapsedMs\":0,\"results\":[]}");
        return;
    }
    SearchResponse sr = engine.search(q, 10);
    std::string j = "{\"query\":\"" + jsonEscape(q) + "\"," +
        "\"postfix\":\"" + jsonEscape(sr.postfixTrace) + "\"," +
        "\"elapsedMs\":" + fnum(sr.elapsedMs) + ",\"results\":[";
    for (size_t i = 0; i < sr.results.size(); i++) {
        if (i > 0) j += ",";
        DocId doc = sr.results[i].doc;
        const DocInfo& info = engine.getDocInfo(doc);
        std::string title = info.title.empty() ? info.path : info.title;
        j += "{\"doc\":" + inum(doc) +
             ",\"score\":" + fnum(sr.results[i].score) +
             ",\"title\":\"" + jsonEscape(title) + "\"" +
             ",\"path\":\"" + jsonEscape(info.path) + "\"" +
             ",\"inDegree\":" + inum(info.inDegree) +
             ",\"snippet\":\"" + jsonEscape(engine.generateSnippet(doc, q)) + "\"}";
    }
    j += "]}";
    respondJson(c, 200, "OK", j);
}

static void apiExplain(Sock c, const SearchEngine& engine, const std::string& docStr, const std::string& q) {
    char* end = nullptr;
    long doc = strtol(docStr.c_str(), &end, 10);
    if (docStr.empty() || *end != '\0' || q.empty()) {
        respondJson(c, 400, "Bad Request", "{\"error\":\"Missing or invalid doc or q parameter\"}");
        return;
    }
    ScoreBreakdown bd;
    if (!engine.explain((DocId)doc, q, bd)) {
        respondJson(c, 404, "Not Found", "{\"error\":\"Invalid DocId\"}");
        return;
    }
    const DocInfo& info = engine.getDocInfo((DocId)doc);
    std::string j = "{\"doc\":" + inum(doc) +
        ",\"title\":\"" + jsonEscape(info.title.empty() ? info.path : info.title) + "\"" +
        ",\"path\":\"" + jsonEscape(info.path) + "\"" +
        ",\"inDegree\":" + inum(info.inDegree) +
        ",\"lexical\":" + fnum(bd.lexical) +
        ",\"tag\":" + fnum(bd.tag) +
        ",\"anchor\":" + fnum(bd.anchor) +
        ",\"proximity\":" + fnum(bd.proximity) +
        ",\"authority\":" + fnum(bd.authority) +
        ",\"total\":" + fnum(bd.total) + "}";
    respondJson(c, 200, "OK", j);
}

// ---------- one connection ----------
static void handle(Sock c, const SearchEngine& engine, const std::string& folder) {
    std::string req;
    char buf[2048];
    while (req.find("\r\n\r\n") == std::string::npos && req.size() < 8192) {
        long n = (long)recv(c, buf, sizeof buf, 0);
        if (n <= 0) return;  // closed, timed out, or an idle pre-connect
        req.append(buf, (size_t)n);
    }
    size_t sp1 = req.find(' ');
    size_t sp2 = (sp1 == std::string::npos) ? sp1 : req.find(' ', sp1 + 1);
    if (sp2 == std::string::npos) { respond(c, 400, "Bad Request", "text/plain", "Bad request"); return; }
    std::string method = req.substr(0, sp1);
    std::string target = req.substr(sp1 + 1, sp2 - sp1 - 1);
    if (method != "GET") { respond(c, 405, "Method Not Allowed", "text/plain", "GET only"); return; }

    size_t qm = target.find('?');
    std::string path = target.substr(0, qm);
    std::string qs = (qm == std::string::npos) ? "" : target.substr(qm + 1);

    if (path == "/api/stats")   { apiStats(c, engine, folder); return; }
    if (path == "/api/search")  { apiSearch(c, engine, getParam(qs, "q")); return; }
    if (path == "/api/explain") { apiExplain(c, engine, getParam(qs, "doc"), getParam(qs, "q")); return; }

    // Static files from web/
    path = urlDecode(path);
    if (path == "/") path = "/index.html";
    if (path.find("..") != std::string::npos || path.find('\\') != std::string::npos) {
        respond(c, 403, "Forbidden", "text/plain", "Forbidden");
        return;
    }
    std::string body;
    if (!readFile(std::string(WEB_ROOT) + path, body)) {
        respond(c, 404, "Not Found", "text/plain", "Not found");
        return;
    }
    respond(c, 200, "OK", mimeFor(path), body);
}

int main(int argc, char* argv[]) {
    std::string folder = (argc > 1) ? argv[1] : "dataset";
    int port = (argc > 2) ? atoi(argv[2]) : 8080;

    SearchEngine engine;
    printf("Indexing \"%s\"...\n", folder.c_str());
    if (!engine.load(folder)) {
        fprintf(stderr, "Failed to load folder: %s\n", folder.c_str());
        return 1;
    }
    printf("Indexed %d pages.\n", engine.getDocumentCount());

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { fprintf(stderr, "WSAStartup failed\n"); return 1; }
#else
    signal(SIGPIPE, SIG_IGN);
#endif

    Sock srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv == BADSOCK) { fprintf(stderr, "Could not create socket\n"); return 1; }
#ifndef _WIN32
    int yes = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof yes);
#endif
    sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // this computer only
    if (bind(srv, (sockaddr*)&addr, sizeof addr) != 0 || listen(srv, 16) != 0) {
        fprintf(stderr, "Could not listen on port %d (already in use? try: ./realSearch_web %s 8081)\n",
                port, folder.c_str());
        return 1;
    }
    printf("realSearch web UI running at http://localhost:%d  (Ctrl+C to stop)\n", port);

    for (;;) {
        Sock c = accept(srv, nullptr, nullptr);
        if (c == BADSOCK) continue;
        // Browsers open idle pre-connections; a timeout keeps one from blocking the loop.
#ifdef _WIN32
        DWORD ms = 3000;
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&ms, sizeof ms);
#else
        timeval tv; tv.tv_sec = 3; tv.tv_usec = 0;
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
        handle(c, engine, folder);
        CLOSESOCK(c);
    }
}