// SOCIALY web server: HTTP routes + REST API on top of the C++17 data-structure core.
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#endif
#include <csignal>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>

#include "../third_party/httplib.h"
#include "../core/SocialNetwork.hpp"
#include "crypto.hpp"
#include "db.hpp"

namespace fs = std::filesystem;
using std::string;

// ------------------------------------------------------------------ globals
static SocialNetwork net;      // the C++ core: ALL social-network logic runs here
static Database db;            // write-through persistence + notifications
static HashTable sessions;     // session token -> user id (custom hash table; -1 = revoked)
static std::mutex mtx;         // the core is single-threaded: serialise API calls
static string dataDir = "data";
static string dummyHash;       // equalises login timing for unknown usernames

// ------------------------------------------------------------------ JSON helpers
static string q(const string& s) {
    string r = "\"";
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
            case '"': r += "\\\""; break;
            case '\\': r += "\\\\"; break;
            case '\n': r += "\\n"; break;
            case '\r': r += "\\r"; break;
            case '\t': r += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); r += b; }
                else r += (char)c;
        }
    }
    return r + "\"";
}
static string n(long long v) { return std::to_string(v); }
static string b(bool v) { return v ? "true" : "false"; }

template <typename T, typename F>
static string arr(const DynamicArray<T>& a, F f) {
    string s = "[";
    for (int i = 0; i < a.size(); i++) { if (i) s += ","; s += f(a[i]); }
    return s + "]";
}

static string jUser(const UserBrief& u) {
    return "{\"id\":" + n(u.id) + ",\"username\":" + q(u.username) + ",\"displayName\":" + q(u.displayName) +
           ",\"avatar\":" + q(u.avatarPath) + "}";
}
static string jUserR(const UserBrief& u, int viewer) {   // user + relation to the viewer
    string s = jUser(u);
    s.pop_back();
    return s + ",\"relation\":" + q(relationName(net.relationOf(viewer, u.id))) + "}";
}
static string jPost(const PostView& p) {
    return "{\"id\":" + n(p.id) + ",\"author\":" + jUser(p.author) + ",\"content\":" + q(p.content) +
           ",\"image\":" + q(p.imagePath) + ",\"createdAt\":" + n(p.createdAt) + ",\"updatedAt\":" + n(p.updatedAt) +
           ",\"likes\":" + n(p.likeCount) + ",\"comments\":" + n(p.commentCount) + ",\"liked\":" + b(p.likedByViewer) + "}";
}
static string jComment(const CommentView& c) {
    return "{\"id\":" + n(c.id) + ",\"author\":" + jUser(c.author) + ",\"text\":" + q(c.text) +
           ",\"createdAt\":" + n(c.createdAt) + "}";
}
static string jRanked(const RankedUser& r, int viewer) {
    string s = jUserR(r.user, viewer);
    s.pop_back();
    return s + ",\"score\":" + n(r.score) + "}";
}
static string jProfile(const ProfileView& p) {
    return "{\"user\":" + jUser(p.user) + ",\"bio\":" + q(p.bio) + ",\"createdAt\":" + n(p.createdAt) +
           ",\"friends\":" + n(p.friendCount) + ",\"posts\":" + n(p.postCount) + ",\"mutual\":" + n(p.mutualFriends) +
           ",\"relation\":" + q(relationName(p.relation)) + "}";
}

// ------------------------------------------------------------------ request helpers
static string urldecode(const string& s) {
    string r;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') r += ' ';
        else if (s[i] == '%' && i + 2 < s.size() + 0 && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
            r += (char)std::stoi(s.substr(i + 1, 2), nullptr, 16);
            i += 2;
        } else r += s[i];
    }
    return r;
}
static string formGet(const string& body, const string& key) {   // application/x-www-form-urlencoded
    size_t i = 0;
    while (i <= body.size()) {
        size_t amp = body.find('&', i);
        if (amp == string::npos) amp = body.size();
        string pair = body.substr(i, amp - i);
        size_t eq = pair.find('=');
        if (urldecode(pair.substr(0, eq)) == key) return eq == string::npos ? "" : urldecode(pair.substr(eq + 1));
        i = amp + 1;
    }
    return "";
}
struct Ctx {
    const httplib::Request& req;
    httplib::Response& res;
    int uid;
    string p(const string& name) const {
        if (req.has_param(name)) return req.get_param_value(name);
        return formGet(req.body, name);
    }
    int pi(const string& name, int def) const {
        string v = p(name);
        if (v.empty()) return def;
        try { return std::stoi(v); } catch (...) { return def; }
    }
    int limit(int def = 20) const { int l = pi("limit", def); return l < 1 ? 1 : (l > 50 ? 50 : l); }
    int offset() const { int o = pi("offset", 0); return o < 0 ? 0 : o; }
    int match(int i) const { try { return std::stoi(req.matches[i].str()); } catch (...) { return -1; } }
};

static void sendJson(httplib::Response& res, int code, const string& body) {
    res.status = code;
    res.set_content(body, "application/json; charset=utf-8");
    res.set_header("Cache-Control", "no-store");
}
static void fail(httplib::Response& res, int code, const string& msg) {
    sendJson(res, code, "{\"error\":" + q(msg) + "}");
}
static void failStatus(httplib::Response& res, Status s, const string& msg = "") {
    int code = 400;
    string m = msg;
    switch (s) {
        case Status::NOT_FOUND: code = 404; if (m.empty()) m = "Not found"; break;
        case Status::FORBIDDEN: code = 403; if (m.empty()) m = "You can only change your own content"; break;
        case Status::CONFLICT: code = 409; if (m.empty()) m = "That is already done"; break;
        default: code = 400; if (m.empty()) m = "Invalid input"; break;
    }
    fail(res, code, m);
}
static void ok(httplib::Response& res) { sendJson(res, 200, "{\"ok\":true}"); }

static string cookieToken(const httplib::Request& req) {
    string c = req.get_header_value("Cookie");
    size_t pos = 0;
    while ((pos = c.find("sid=", pos)) != string::npos) {
        if (pos == 0 || c[pos - 1] == ' ' || c[pos - 1] == ';') {
            size_t e = c.find(';', pos);
            return c.substr(pos + 4, e == string::npos ? string::npos : e - pos - 4);
        }
        pos += 4;
    }
    return "";
}
static int sessionUser(const httplib::Request& req) {
    string t = cookieToken(req);
    if (t.size() != 64) return -1;
    return sessions.get(t);
}
static void startSession(httplib::Response& res, int uid) {
    string tok = crypto::randomHex(32);
    sessions.put(tok, uid);
    db.saveSession(tok, uid, (long long)std::time(nullptr));
    res.set_header("Set-Cookie", "sid=" + tok + "; Path=/; HttpOnly; SameSite=Lax; Max-Age=2592000");
}

// ------------------------------------------------------------------ uploads
static bool imageExt(const string& d, string& ext) {
    auto starts = [&](const char* s, size_t n) { return d.size() >= n && memcmp(d.data(), s, n) == 0; };
    if (starts("\x89PNG", 4)) { ext = "png"; return true; }
    if (starts("\xFF\xD8\xFF", 3)) { ext = "jpg"; return true; }
    if (starts("GIF8", 4)) { ext = "gif"; return true; }
    if (d.size() > 12 && starts("RIFF", 4) && d.compare(8, 4, "WEBP") == 0) { ext = "webp"; return true; }
    return false;
}
static bool saveUpload(const string& body, string& webPath) {   // validates magic bytes, random filename
    string ext;
    if (body.empty() || body.size() > 5 * 1024 * 1024 || !imageExt(body, ext)) return false;
    string name = crypto::randomHex(16) + "." + ext;
    std::ofstream f(fs::path(dataDir) / "uploads" / name, std::ios::binary);
    if (!f) return false;
    f.write(body.data(), (std::streamsize)body.size());
    webPath = "/uploads/" + name;
    return true;
}
static bool validImagePath(const string& p) {
    if (p.empty()) return true;
    if (p.compare(0, 9, "/uploads/") != 0 || p.size() < 9 + 32 + 4 || p.size() > 9 + 32 + 5) return false;
    for (size_t i = 9; i < 9 + 32; i++) if (!isxdigit((unsigned char)p[i])) return false;
    string ext = p.substr(9 + 32);
    if (ext != ".png" && ext != ".jpg" && ext != ".gif" && ext != ".webp") return false;
    return fs::exists(fs::path(dataDir) / "uploads" / p.substr(9));
}

// ------------------------------------------------------------------ demo data
static void seedDemo() {
    string hash = crypto::hashPassword("demo1234");
    const char* names[][2] = {{"sara", "Sara Hassan"}, {"ahmed", "Ahmed Ali"}, {"mona", "Mona Said"},
                              {"omar", "Omar Khaled"}, {"nour", "Nour Adel"}, {"youssef", "Youssef Samir"},
                              {"layla", "Layla Mostafa"}, {"karim", "Karim Nabil"}};
    int id[8];
    for (int i = 0; i < 8; i++) net.registerUser(names[i][0], names[i][1], hash, id[i]);
    int pairs[][2] = {{0, 1}, {1, 2}, {2, 3}, {0, 2}, {4, 5}, {5, 6}};
    for (auto& p : pairs) { net.sendFriendRequest(id[p[0]], id[p[1]]); net.acceptFriendRequest(id[p[1]], id[p[0]]); }
    net.sendFriendRequest(id[7], id[0]);   // pending: karim -> sara
    net.sendFriendRequest(id[3], id[0]);   // pending: omar -> sara
    net.updateProfile(id[0], id[0], "Sara Hassan", "CS student. Coffee, graphs and late-night debugging.");
    net.updateProfile(id[1], id[1], "Ahmed Ali", "Building things with C++.");
    int p, c;
    net.createPost(id[1], "Just finished my BFS implementation. Six degrees of separation is real!", "", p);
    net.likePost(id[0], p); net.likePost(id[2], p);
    net.addComment(id[0], p, "Nice! Did you use a queue?", c);
    net.addComment(id[1], p, "Of course - custom linked list queue.", c);
    net.createPost(id[2], "Anyone up for coffee after the data structures lecture?", "", p);
    net.likePost(id[1], p);
    net.createPost(id[0], "Hash tables are just arrays with good manners.", "", p);
    net.likePost(id[1], p); net.likePost(id[2], p); net.likePost(id[3], p);
    net.addComment(id[3], p, "Collisions say hi.", c);
    net.createPost(id[3], "Max heap > sorting everything. Change my mind.", "", p);
    net.createPost(id[4], "New project started!", "", p);
    net.createPost(id[5], "مرحبا بالجميع في SOCIALY!", "", p);
    net.likePost(id[4], p);
    std::cout << "Demo data created. All demo accounts use password: demo1234\n";
}

// ------------------------------------------------------------------ main
static httplib::Server* gServer = nullptr;
static void onSignal(int) { if (gServer) gServer->stop(); }

int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    int port = 8080;
    string webDir = "web";
    bool demo = false;
    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        if (a == "--port" && i + 1 < argc) port = atoi(argv[++i]);
        else if (a == "--data" && i + 1 < argc) dataDir = argv[++i];
        else if (a == "--web" && i + 1 < argc) webDir = argv[++i];
        else if (a == "--demo") demo = true;
    }
    if (!fs::exists(webDir)) { std::cerr << "Web folder '" << webDir << "' not found. Run from the project root.\n"; return 1; }
    fs::create_directories(fs::path(dataDir) / "uploads");

    if (!db.open((fs::path(dataDir) / "socialy.db").string())) { std::cerr << "Cannot open database\n"; return 1; }
    db.net = &net;
    int loaded = db.load(net, [&](const string& tok, int uid) { if (uid >= 0 && uid < net.userCount()) sessions.put(tok, uid); });
    net.setEventSink(&db);            // from now on every change is written to SQLite
    std::cout << "Loaded " << loaded << " users from SQLite (" << net.stats().posts << " posts, "
              << net.stats().friendships << " friendships)\n";
    dummyHash = crypto::hashPassword("not-a-real-password");
    if (demo && net.userCount() == 0) seedDemo();

    httplib::Server svr;
    gServer = &svr;
    svr.set_payload_max_length(6 * 1024 * 1024);
    svr.set_default_headers({{"X-Content-Type-Options", "nosniff"}, {"X-Frame-Options", "DENY"}});
    svr.set_mount_point("/uploads", (fs::path(dataDir) / "uploads").string());
    svr.set_mount_point("/", webDir);

    using Fn = std::function<void(Ctx&)>;
    // wrap: optional auth + global lock (the core is single-threaded)
    auto wrap = [&](bool auth, bool lock, Fn fn) {
        return [=](const httplib::Request& req, httplib::Response& res) {
            Ctx c{req, res, -1};
            std::unique_lock<std::mutex> lk(mtx, std::defer_lock);
            if (lock) lk.lock();
            if (auth) {
                if (!lock) lk.lock();
                c.uid = sessionUser(req);
                if (!lock) lk.unlock();
                if (c.uid < 0) { fail(res, 401, "Please log in"); return; }
            }
            fn(c);
        };
    };
    auto GET = [&](const char* pat, bool auth, Fn fn) { svr.Get(pat, wrap(auth, true, fn)); };
    auto POST = [&](const char* pat, bool auth, Fn fn) { svr.Post(pat, wrap(auth, true, fn)); };
    auto PUT = [&](const char* pat, bool auth, Fn fn) { svr.Put(pat, wrap(auth, true, fn)); };
    auto DEL = [&](const char* pat, bool auth, Fn fn) { svr.Delete(pat, wrap(auth, true, fn)); };

    auto meJson = [&](int uid) {
        ProfileView pv;
        net.getProfile(uid, uid, pv);
        string s = jProfile(pv);
        s.pop_back();
        return s + ",\"unread\":" + n(db.unreadCount(uid)) + "}";
    };
    // looks up a username from the URL; sends 404 and returns -1 if unknown
    auto userFromUrl = [&](Ctx& c, int group) {
        int id = net.findUser(c.req.matches[group].str());
        if (id < 0) fail(c.res, 404, "User not found");
        return id;
    };

    // ---------------- auth (password hashing happens outside the global lock) ----------------
    svr.Post("/api/auth/register", [&](const httplib::Request& req, httplib::Response& res) {
        Ctx c{req, res, -1};
        string u = c.p("username"), dn = c.p("displayName"), pw = c.p("password");
        if (pw.size() < 6 || pw.size() > 100) { fail(res, 400, "Password must be 6-100 characters"); return; }
        string hash = crypto::hashPassword(pw);
        std::lock_guard<std::mutex> lk(mtx);
        int id;
        Status s = net.registerUser(u, dn, hash, id);
        if (s == Status::CONFLICT) { fail(res, 409, "That username is already taken"); return; }
        if (s != Status::OK) { fail(res, 400, "Username must be 3-20 characters: letters, numbers or _ (display name max 40)"); return; }
        startSession(res, id);
        sendJson(res, 200, meJson(id));
    });
    svr.Post("/api/auth/login", [&](const httplib::Request& req, httplib::Response& res) {
        Ctx c{req, res, -1};
        string u = c.p("username"), pw = c.p("password"), hash;
        int id = -1;
        bool found;
        { std::lock_guard<std::mutex> lk(mtx); found = net.getCredentials(u, id, hash); }
        bool good = crypto::verifyPassword(pw, found ? hash : dummyHash) && found;
        if (!good) { fail(res, 401, "Wrong username or password"); return; }
        std::lock_guard<std::mutex> lk(mtx);
        startSession(res, id);
        sendJson(res, 200, meJson(id));
    });
    POST("/api/auth/logout", false, [&](Ctx& c) {
        string t = cookieToken(c.req);
        if (t.size() == 64) { sessions.put(t, -1); db.deleteSession(t); }
        c.res.set_header("Set-Cookie", "sid=; Path=/; HttpOnly; Max-Age=0");
        ok(c.res);
    });
    GET("/api/me", true, [&](Ctx& c) { sendJson(c.res, 200, meJson(c.uid)); });

    // ---------------- profiles ----------------
    GET(R"(/api/users/([A-Za-z0-9_]+))", true, [&](Ctx& c) {
        int id = userFromUrl(c, 1); if (id < 0) return;
        ProfileView pv; net.getProfile(c.uid, id, pv);
        sendJson(c.res, 200, jProfile(pv));
    });
    GET(R"(/api/users/([A-Za-z0-9_]+)/posts)", true, [&](Ctx& c) {
        int id = userFromUrl(c, 1); if (id < 0) return;
        sendJson(c.res, 200, "{\"posts\":" + arr(net.getUserPosts(c.uid, id, c.offset(), c.limit()), jPost) + "}");
    });
    GET(R"(/api/users/([A-Za-z0-9_]+)/friends)", true, [&](Ctx& c) {
        int id = userFromUrl(c, 1); if (id < 0) return;
        sendJson(c.res, 200, "{\"users\":" + arr(net.listFriends(id), [&](const UserBrief& u) { return jUserR(u, c.uid); }) + "}");
    });
    PUT("/api/me/profile", true, [&](Ctx& c) {
        Status s = net.updateProfile(c.uid, c.uid, c.p("displayName"), c.p("bio"));
        if (s != Status::OK) { failStatus(c.res, s, "Name is required (max 40) and bio max 300 characters"); return; }
        sendJson(c.res, 200, meJson(c.uid));
    });
    POST("/api/me/avatar", true, [&](Ctx& c) {
        string path;
        if (!saveUpload(c.req.body, path)) { fail(c.res, 400, "Please upload a PNG, JPG, GIF or WebP image under 5 MB"); return; }
        net.setAvatar(c.uid, c.uid, path);
        sendJson(c.res, 200, meJson(c.uid));
    });
    POST("/api/upload", true, [&](Ctx& c) {
        string path;
        if (!saveUpload(c.req.body, path)) { fail(c.res, 400, "Please upload a PNG, JPG, GIF or WebP image under 5 MB"); return; }
        sendJson(c.res, 200, "{\"path\":" + q(path) + "}");
    });

    // ---------------- posts / likes / comments ----------------
    POST("/api/posts", true, [&](Ctx& c) {
        string img = c.p("image");
        if (!validImagePath(img)) { fail(c.res, 400, "Invalid image"); return; }
        int id;
        Status s = net.createPost(c.uid, c.p("content"), img, id);
        if (s != Status::OK) { failStatus(c.res, s, "Write something or attach an image (max 2000 characters)"); return; }
        PostView pv; net.getPost(c.uid, id, pv);
        sendJson(c.res, 200, jPost(pv));
    });
    GET(R"(/api/posts/(\d+))", true, [&](Ctx& c) {
        PostView pv;
        if (net.getPost(c.uid, c.match(1), pv) != Status::OK) { fail(c.res, 404, "Post not found"); return; }
        sendJson(c.res, 200, jPost(pv));
    });
    PUT(R"(/api/posts/(\d+))", true, [&](Ctx& c) {
        Status s = net.editPost(c.uid, c.match(1), c.p("content"));
        if (s != Status::OK) { failStatus(c.res, s, s == Status::INVALID ? "Post cannot be empty (max 2000 characters)" : ""); return; }
        PostView pv; net.getPost(c.uid, c.match(1), pv);
        sendJson(c.res, 200, jPost(pv));
    });
    DEL(R"(/api/posts/(\d+))", true, [&](Ctx& c) {
        Status s = net.deletePost(c.uid, c.match(1));
        if (s != Status::OK) failStatus(c.res, s); else ok(c.res);
    });
    auto likeResp = [&](Ctx& c, Status s) {
        if (s != Status::OK) { failStatus(c.res, s); return; }
        PostView pv; net.getPost(c.uid, c.match(1), pv);
        sendJson(c.res, 200, jPost(pv));
    };
    POST(R"(/api/posts/(\d+)/like)", true, [&](Ctx& c) { likeResp(c, net.likePost(c.uid, c.match(1))); });
    DEL(R"(/api/posts/(\d+)/like)", true, [&](Ctx& c) { likeResp(c, net.unlikePost(c.uid, c.match(1))); });
    GET(R"(/api/posts/(\d+)/comments)", true, [&](Ctx& c) {
        PostView pv;
        if (net.getPost(c.uid, c.match(1), pv) != Status::OK) { fail(c.res, 404, "Post not found"); return; }
        sendJson(c.res, 200, "{\"comments\":" + arr(net.getComments(c.match(1)), jComment) + "}");
    });
    POST(R"(/api/posts/(\d+)/comments)", true, [&](Ctx& c) {
        int cid;
        Status s = net.addComment(c.uid, c.match(1), c.p("text"), cid);
        if (s != Status::OK) { failStatus(c.res, s, "Comment cannot be empty (max 500 characters)"); return; }
        PostView pv; net.getPost(c.uid, c.match(1), pv);
        sendJson(c.res, 200, "{\"comments\":" + arr(net.getComments(c.match(1)), jComment) + ",\"post\":" + jPost(pv) + "}");
    });
    DEL(R"(/api/posts/(\d+)/comments/(\d+))", true, [&](Ctx& c) {
        Status s = net.deleteComment(c.uid, c.match(1), c.match(2));
        if (s != Status::OK) { failStatus(c.res, s, s == Status::FORBIDDEN ? "You can only delete your own comments" : ""); return; }
        PostView pv; net.getPost(c.uid, c.match(1), pv);
        sendJson(c.res, 200, "{\"comments\":" + arr(net.getComments(c.match(1)), jComment) + ",\"post\":" + jPost(pv) + "}");
    });

    // ---------------- feed / trending (Max Heap) ----------------
    GET("/api/feed", true, [&](Ctx& c) {
        sendJson(c.res, 200, "{\"posts\":" + arr(net.feed(c.uid, c.offset(), c.limit()), jPost) + "}");
    });
    GET("/api/trending", true, [&](Ctx& c) {
        sendJson(c.res, 200, "{\"posts\":" + arr(net.trending(c.uid, c.limit(5)), jPost) + "}");
    });

    // ---------------- friends: request -> accept flow ----------------
    GET("/api/friends", true, [&](Ctx& c) {
        sendJson(c.res, 200, "{\"users\":" + arr(net.listFriends(c.uid), [&](const UserBrief& u) { return jUserR(u, c.uid); }) + "}");
    });
    GET("/api/friends/requests", true, [&](Ctx& c) {
        sendJson(c.res, 200, "{\"incoming\":" + arr(net.listIncomingRequests(c.uid), [&](const UserBrief& u) { return jUserR(u, c.uid); }) +
                                 ",\"outgoing\":" + arr(net.listOutgoingRequests(c.uid), [&](const UserBrief& u) { return jUserR(u, c.uid); }) + "}");
    });
    POST("/api/friends/requests", true, [&](Ctx& c) {
        int t = net.findUser(c.p("username"));
        if (t < 0) { fail(c.res, 404, "User not found"); return; }
        Status s = net.sendFriendRequest(c.uid, t);
        if (s == Status::INVALID) { fail(c.res, 400, "You cannot add yourself"); return; }
        if (s != Status::OK) { failStatus(c.res, s, "A request or friendship already exists"); return; }
        ok(c.res);
    });
    POST(R"(/api/friends/requests/([A-Za-z0-9_]+)/accept)", true, [&](Ctx& c) {
        int t = userFromUrl(c, 1); if (t < 0) return;
        Status s = net.acceptFriendRequest(c.uid, t);
        if (s != Status::OK) failStatus(c.res, s, "No pending request from this user"); else ok(c.res);
    });
    POST(R"(/api/friends/requests/([A-Za-z0-9_]+)/reject)", true, [&](Ctx& c) {
        int t = userFromUrl(c, 1); if (t < 0) return;
        Status s = net.rejectFriendRequest(c.uid, t);
        if (s != Status::OK) failStatus(c.res, s, "No pending request from this user"); else ok(c.res);
    });
    DEL(R"(/api/friends/requests/([A-Za-z0-9_]+))", true, [&](Ctx& c) {
        int t = userFromUrl(c, 1); if (t < 0) return;
        Status s = net.cancelFriendRequest(c.uid, t);
        if (s != Status::OK) failStatus(c.res, s, "No pending request to this user"); else ok(c.res);
    });
    DEL(R"(/api/friends/([A-Za-z0-9_]+))", true, [&](Ctx& c) {
        int t = userFromUrl(c, 1); if (t < 0) return;
        Status s = net.unfriend(c.uid, t);
        if (s != Status::OK) failStatus(c.res, s, "You are not friends"); else ok(c.res);
    });
    GET("/api/suggestions", true, [&](Ctx& c) {   // Graph + Max Heap
        sendJson(c.res, 200, "{\"users\":" + arr(net.suggestFriends(c.uid, c.limit(6)), [&](const RankedUser& r) { return jRanked(r, c.uid); }) + "}");
    });

    // ---------------- search ----------------
    GET("/api/search/users", true, [&](Ctx& c) {   // Trie autocomplete
        string term = c.p("q");
        if (!term.empty() && term[0] == '@') term = term.substr(1);
        sendJson(c.res, 200, "{\"users\":" + arr(net.autocomplete(term, c.limit(10)), [&](const UserBrief& u) { return jUserR(u, c.uid); }) + "}");
    });
    GET("/api/search/posts", true, [&](Ctx& c) {   // Linear search
        PostSearch ps = net.searchPosts(c.uid, c.p("q"));
        sendJson(c.res, 200, "{\"comparisons\":" + n(ps.comparisons) + ",\"posts\":" + arr(ps.matches, jPost) + "}");
    });

    // ---------------- notifications (SQL) ----------------
    GET("/api/notifications", true, [&](Ctx& c) {
        string out = "{\"notifications\":[";
        bool first = true;
        db.query("SELECT id,type,actor_id,post_id,created_at,is_read FROM notifications WHERE user_id=? ORDER BY id DESC LIMIT 50",
                 [&](sqlite3_stmt* st) {
                     if (!first) out += ",";
                     first = false;
                     out += "{\"id\":" + n(sqlite3_column_int(st, 0)) + ",\"type\":" + q(Database::col(st, 1)) +
                            ",\"actor\":" + jUser(net.userBrief(sqlite3_column_int(st, 2))) + ",\"postId\":" + n(sqlite3_column_int(st, 3)) +
                            ",\"createdAt\":" + n(sqlite3_column_int64(st, 4)) + ",\"read\":" + b(sqlite3_column_int(st, 5) != 0) + "}";
                 }, c.uid);
        sendJson(c.res, 200, out + "]}");
    });
    POST("/api/notifications/read", true, [&](Ctx& c) {
        db.run("UPDATE notifications SET is_read=1 WHERE user_id=?", c.uid);
        ok(c.res);
    });

    // ---------------- data-structure showcase ----------------
    POST("/api/undo", true, [&](Ctx& c) {   // per-user Stack
        UndoResult r = net.undo(c.uid);
        sendJson(c.res, 200, "{\"ok\":" + b(r.status == Status::OK) + ",\"message\":" + q(r.description) + "}");
    });
    GET("/api/popular", true, [&](Ctx& c) {   // Max Heap
        sendJson(c.res, 200, "{\"users\":" + arr(net.mostPopular(c.limit(5)), [&](const RankedUser& r) { return jRanked(r, c.uid); }) + "}");
    });
    GET("/api/degrees", true, [&](Ctx& c) {   // BFS + Queue
        int t = net.findUser(c.p("to"));
        if (t < 0) { fail(c.res, 404, "User not found"); return; }
        PathResult pr = net.degreesOfSeparation(c.uid, t);
        sendJson(c.res, 200, "{\"found\":" + b(pr.found) + ",\"steps\":" + n(pr.steps) + ",\"path\":" + arr(pr.path, jUser) + "}");
    });
    GET("/api/communities", true, [&](Ctx& c) {   // DFS + Stack
        Components cp = net.connectedComponents();
        string out = "{\"count\":" + n(cp.count) + ",\"groups\":[";
        int g = 0;
        for (int i = 0; i < cp.members.size(); i++) {
            if (cp.members[i].group != g) { if (g) out += "]}"; if (g) out += ","; g = cp.members[i].group; out += "{\"group\":" + n(g) + ",\"members\":["; }
            else out += ",";
            out += jUser(cp.members[i].user);
        }
        if (g) out += "]}";
        sendJson(c.res, 200, out + "]}");
    });
    GET("/api/directory", true, [&](Ctx& c) {   // BST in-order traversal
        sendJson(c.res, 200, "{\"users\":" + arr(net.listUsersSorted(c.offset(), c.limit(50)), [&](const UserBrief& u) { return jUserR(u, c.uid); }) + "}");
    });
    GET("/api/rankings/users", true, [&](Ctx& c) {   // Bubble sort
        SortedUsers su = net.sortUsersByFriends(c.p("order") != "asc");
        sendJson(c.res, 200, "{\"passes\":" + n(su.stats.passes) + ",\"swaps\":" + n(su.stats.swaps) + ",\"users\":" +
                                 arr(su.items, [&](const RankedUser& r) { return jRanked(r, c.uid); }) + "}");
    });
    GET("/api/rankings/posts", true, [&](Ctx& c) {   // Bubble sort
        SortedPosts sp = net.sortPostsByLikes(c.uid, c.p("order") != "asc");
        sendJson(c.res, 200, "{\"passes\":" + n(sp.stats.passes) + ",\"swaps\":" + n(sp.stats.swaps) + ",\"posts\":" + arr(sp.items, jPost) + "}");
    });
    GET("/api/stats", true, [&](Ctx& c) {
        NetworkStats s = net.stats();
        char avg[32]; snprintf(avg, sizeof avg, "%.2f", s.avgFriends);
        sendJson(c.res, 200, "{\"users\":" + n(s.users) + ",\"friendships\":" + n(s.friendships) + ",\"posts\":" + n(s.posts) +
                                 ",\"comments\":" + n(s.comments) + ",\"likes\":" + n(s.likes) + ",\"avgFriends\":" + avg + "}");
    });

    svr.set_exception_handler([](const httplib::Request&, httplib::Response& res, std::exception_ptr) { fail(res, 500, "Server error"); });
    signal(SIGINT, onSignal);
    signal(SIGTERM, onSignal);
    std::cout << "SOCIALY running at http://localhost:" << port << "  (Ctrl+C to stop)\n";
    if (!svr.listen("127.0.0.1", port)) { std::cerr << "Cannot listen on port " << port << " (already in use?)\n"; return 1; }
    std::cout << "Shutting down...\n";
    db.close();
    return 0;
}
