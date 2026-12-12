#pragma once
// SQLite persistence for SOCIALY.
//  * load():   rebuild the C++ data structures (core) from the database at startup
//  * onEvent(): write-through - every core mutation is saved immediately
//  * notifications live only in SQL (they are not social-graph data)
#include <cstdio>
#include <functional>
#include <string>
#include "../core/SocialNetwork.hpp"
#include "../third_party/sqlite3.h"

class Database : public EventSink {
public:
    sqlite3* db = nullptr;
    SocialNetwork* net = nullptr;

    bool open(const std::string& path) {
        if (sqlite3_open(path.c_str(), &db) != SQLITE_OK) return false;
        sqlite3_busy_timeout(db, 5000);
        exec("PRAGMA journal_mode=WAL");
        exec("PRAGMA synchronous=FULL");   // durable even if the process is killed
        exec("PRAGMA foreign_keys=ON");
        return exec(
            "CREATE TABLE IF NOT EXISTS users(id INTEGER PRIMARY KEY, username TEXT UNIQUE NOT NULL,"
            " display_name TEXT NOT NULL, bio TEXT NOT NULL DEFAULT '', avatar TEXT NOT NULL DEFAULT '',"
            " pass_hash TEXT NOT NULL DEFAULT '', created_at INTEGER NOT NULL);"
            "CREATE TABLE IF NOT EXISTS friendships(a INTEGER NOT NULL, b INTEGER NOT NULL, PRIMARY KEY(a,b));"
            "CREATE TABLE IF NOT EXISTS requests(from_id INTEGER NOT NULL, to_id INTEGER NOT NULL,"
            " created_at INTEGER NOT NULL, PRIMARY KEY(from_id,to_id));"
            "CREATE TABLE IF NOT EXISTS posts(id INTEGER PRIMARY KEY, author_id INTEGER NOT NULL,"
            " content TEXT NOT NULL, image TEXT NOT NULL DEFAULT '', created_at INTEGER NOT NULL,"
            " updated_at INTEGER NOT NULL, deleted INTEGER NOT NULL DEFAULT 0);"
            "CREATE TABLE IF NOT EXISTS likes(post_id INTEGER NOT NULL, user_id INTEGER NOT NULL,"
            " created_at INTEGER NOT NULL, PRIMARY KEY(post_id,user_id));"
            "CREATE TABLE IF NOT EXISTS comments(id INTEGER PRIMARY KEY, post_id INTEGER NOT NULL,"
            " user_id INTEGER NOT NULL, text TEXT NOT NULL, created_at INTEGER NOT NULL);"
            "CREATE TABLE IF NOT EXISTS sessions(token TEXT PRIMARY KEY, user_id INTEGER NOT NULL,"
            " created_at INTEGER NOT NULL);"
            "CREATE TABLE IF NOT EXISTS notifications(id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " user_id INTEGER NOT NULL, type TEXT NOT NULL, actor_id INTEGER NOT NULL,"
            " post_id INTEGER NOT NULL DEFAULT 0, created_at INTEGER NOT NULL, is_read INTEGER NOT NULL DEFAULT 0);"
            "CREATE INDEX IF NOT EXISTS idx_notif_user ON notifications(user_id, id);");
    }
    void close() { if (db) { sqlite3_close(db); db = nullptr; } }
    ~Database() { close(); }

    // ---------- tiny helpers ----------
    bool exec(const char* sql) {
        char* err = nullptr;
        int rc = sqlite3_exec(db, sql, nullptr, nullptr, &err);
        if (rc != SQLITE_OK) { fprintf(stderr, "[sqlite] %s\n", err ? err : "error"); sqlite3_free(err); }
        return rc == SQLITE_OK;
    }
    static void bind1(sqlite3_stmt* s, int i, int v) { sqlite3_bind_int(s, i, v); }
    static void bind1(sqlite3_stmt* s, int i, long long v) { sqlite3_bind_int64(s, i, v); }
    static void bind1(sqlite3_stmt* s, int i, const std::string& v) {
        sqlite3_bind_text(s, i, v.c_str(), (int)v.size(), SQLITE_TRANSIENT);
    }
    static void bind1(sqlite3_stmt* s, int i, const char* v) { sqlite3_bind_text(s, i, v, -1, SQLITE_TRANSIENT); }

    template <typename... A>
    bool run(const char* sql, A... a) {
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(db, sql, -1, &st, nullptr) != SQLITE_OK) {
            fprintf(stderr, "[sqlite] prepare failed: %s\n", sqlite3_errmsg(db));
            return false;
        }
        int i = 1;
        (void)std::initializer_list<int>{(bind1(st, i++, a), 0)...};
        int rc = sqlite3_step(st);
        if (rc != SQLITE_DONE && rc != SQLITE_ROW)
            fprintf(stderr, "[sqlite] step failed: %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(st);
        return rc == SQLITE_DONE || rc == SQLITE_ROW;
    }
    template <typename... A>
    void query(const char* sql, const std::function<void(sqlite3_stmt*)>& row, A... a) {
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(db, sql, -1, &st, nullptr) != SQLITE_OK) return;
        int i = 1;
        (void)std::initializer_list<int>{(bind1(st, i++, a), 0)...};
        while (sqlite3_step(st) == SQLITE_ROW) row(st);
        sqlite3_finalize(st);
    }
    static std::string col(sqlite3_stmt* s, int i) {
        const unsigned char* t = sqlite3_column_text(s, i);
        return t ? std::string((const char*)t, (size_t)sqlite3_column_bytes(s, i)) : std::string();
    }

    // ---------- load everything into the C++ core ----------
    // Returns the number of users loaded. Sessions are handed to `onSession`.
    int load(SocialNetwork& n, const std::function<void(const std::string&, int)>& onSession) {
        int users = 0;
        query("SELECT id,username,display_name,bio,avatar,pass_hash,created_at FROM users ORDER BY id",
              [&](sqlite3_stmt* s) {
                  if (n.restoreUser(sqlite3_column_int(s, 0), col(s, 1), col(s, 2), col(s, 3), col(s, 4),
                                    col(s, 5), sqlite3_column_int64(s, 6)))
                      users++;
                  else fprintf(stderr, "[load] skipped user row %d\n", sqlite3_column_int(s, 0));
              });
        query("SELECT a,b FROM friendships",
              [&](sqlite3_stmt* s) { n.restoreFriendship(sqlite3_column_int(s, 0), sqlite3_column_int(s, 1)); });
        query("SELECT from_id,to_id FROM requests ORDER BY created_at",
              [&](sqlite3_stmt* s) { n.restoreRequest(sqlite3_column_int(s, 0), sqlite3_column_int(s, 1)); });
        query("SELECT id,author_id,content,image,created_at,updated_at,deleted FROM posts ORDER BY id",
              [&](sqlite3_stmt* s) {
                  if (!n.restorePost(sqlite3_column_int(s, 0), sqlite3_column_int(s, 1), col(s, 2), col(s, 3),
                                     sqlite3_column_int64(s, 4), sqlite3_column_int64(s, 5),
                                     sqlite3_column_int(s, 6) != 0))
                      fprintf(stderr, "[load] skipped post row %d\n", sqlite3_column_int(s, 0));
              });
        query("SELECT post_id,user_id FROM likes ORDER BY created_at",
              [&](sqlite3_stmt* s) { n.restoreLike(sqlite3_column_int(s, 0), sqlite3_column_int(s, 1)); });
        query("SELECT id,post_id,user_id,text,created_at FROM comments ORDER BY id",
              [&](sqlite3_stmt* s) {
                  n.restoreComment(sqlite3_column_int(s, 0), sqlite3_column_int(s, 1), sqlite3_column_int(s, 2),
                                   col(s, 3), sqlite3_column_int64(s, 4));
              });
        query("SELECT token,user_id FROM sessions",
              [&](sqlite3_stmt* s) { onSession(col(s, 0), sqlite3_column_int(s, 1)); });
        return users;
    }

    // ---------- sessions ----------
    void saveSession(const std::string& token, int uid, long long now) {
        run("INSERT OR REPLACE INTO sessions(token,user_id,created_at) VALUES(?,?,?)", token, uid, now);
    }
    void deleteSession(const std::string& token) { run("DELETE FROM sessions WHERE token=?", token); }

    // ---------- notifications ----------
    void notify(int userId, const char* type, int actor, int postId, long long ts) {
        if (userId == actor) return;
        run("INSERT INTO notifications(user_id,type,actor_id,post_id,created_at) VALUES(?,?,?,?,?)",
            userId, type, actor, postId, ts);
    }
    int unreadCount(int userId) {
        int c = 0;
        query("SELECT COUNT(*) FROM notifications WHERE user_id=? AND is_read=0",
              [&](sqlite3_stmt* s) { c = sqlite3_column_int(s, 0); }, userId);
        return c;
    }

    // ---------- write-through: every core event becomes SQL ----------
    void onEvent(const Event& e) override {
        switch (e.type) {
            case EventType::USER_CREATED:
                run("INSERT INTO users(id,username,display_name,pass_hash,created_at) VALUES(?,?,?,?,?)",
                    e.a, e.s1, e.s2, e.s3, e.ts);
                break;
            case EventType::PROFILE_UPDATED:
                run("UPDATE users SET display_name=?, bio=? WHERE id=?", e.s1, e.s2, e.a);
                break;
            case EventType::AVATAR_UPDATED:
                run("UPDATE users SET avatar=? WHERE id=?", e.s1, e.a);
                break;
            case EventType::REQUEST_SENT:
                run("INSERT OR IGNORE INTO requests(from_id,to_id,created_at) VALUES(?,?,?)", e.a, e.b, e.ts);
                notify(e.b, "friend_request", e.a, 0, e.ts);
                break;
            case EventType::REQUEST_ACCEPTED:
                run("DELETE FROM requests WHERE from_id=? AND to_id=?", e.a, e.b);
                run("INSERT OR IGNORE INTO friendships(a,b) VALUES(?,?)", e.a < e.b ? e.a : e.b, e.a < e.b ? e.b : e.a);
                run("DELETE FROM notifications WHERE user_id=? AND actor_id=? AND type='friend_request'", e.b, e.a);
                notify(e.a, "request_accepted", e.b, 0, e.ts);
                break;
            case EventType::REQUEST_REJECTED:
            case EventType::REQUEST_CANCELLED:
                run("DELETE FROM requests WHERE from_id=? AND to_id=?", e.a, e.b);
                run("DELETE FROM notifications WHERE user_id=? AND actor_id=? AND type='friend_request'", e.b, e.a);
                break;
            case EventType::FRIENDSHIP_REMOVED:
                run("DELETE FROM friendships WHERE a=? AND b=?", e.a < e.b ? e.a : e.b, e.a < e.b ? e.b : e.a);
                break;
            case EventType::POST_CREATED:
                run("INSERT INTO posts(id,author_id,content,image,created_at,updated_at,deleted) VALUES(?,?,?,?,?,?,0)",
                    e.a, e.b, e.s1, e.s2, e.ts, e.ts);
                break;
            case EventType::POST_EDITED:
                run("UPDATE posts SET content=?, updated_at=? WHERE id=?", e.s1, e.ts, e.a);
                break;
            case EventType::POST_DELETED:   // soft delete keeps post ids contiguous for reload
                run("UPDATE posts SET deleted=1 WHERE id=?", e.a);
                run("DELETE FROM likes WHERE post_id=?", e.a);
                run("DELETE FROM comments WHERE post_id=?", e.a);
                run("DELETE FROM notifications WHERE post_id=?", e.a);
                break;
            case EventType::LIKE_ADDED: {
                run("INSERT OR IGNORE INTO likes(post_id,user_id,created_at) VALUES(?,?,?)", e.a, e.b, e.ts);
                PostView pv;
                if (net && net->getPost(-1, e.a, pv) == Status::OK) notify(pv.author.id, "like", e.b, e.a, e.ts);
                break;
            }
            case EventType::LIKE_REMOVED: {
                run("DELETE FROM likes WHERE post_id=? AND user_id=?", e.a, e.b);
                run("DELETE FROM notifications WHERE post_id=? AND actor_id=? AND type='like'", e.a, e.b);
                break;
            }
            case EventType::COMMENT_ADDED: {
                run("INSERT INTO comments(id,post_id,user_id,text,created_at) VALUES(?,?,?,?,?)",
                    e.a, e.b, e.c, e.s1, e.ts);
                PostView pv;
                if (net && net->getPost(-1, e.b, pv) == Status::OK) notify(pv.author.id, "comment", e.c, e.b, e.ts);
                break;
            }
            case EventType::COMMENT_DELETED:
                run("DELETE FROM comments WHERE id=?", e.a);
                break;
        }
    }
};
