#!/usr/bin/env python3
"""End-to-end API tests for SOCIALY (python 3 standard library only).
   python tests/api_test.py setup  http://127.0.0.1:8099 state.json   (creates data, runs all feature checks)
   python tests/api_test.py verify http://127.0.0.1:8099 state.json   (run after a server restart: checks persistence)"""
import base64, json, sys, urllib.error, urllib.parse, urllib.request

PNG = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==")
passed = failed = 0

def check(cond, label):
    global passed, failed
    if cond: passed += 1
    else:
        failed += 1
        print("FAIL:", label)

class Client:
    def __init__(self, base, sid=None):
        self.base, self.sid = base, sid
    def req(self, method, path, form=None, raw=None, ctype=None):
        data = None; headers = {}
        if form is not None:
            data = urllib.parse.urlencode(form).encode(); headers["Content-Type"] = "application/x-www-form-urlencoded"
        if raw is not None:
            data = raw; headers["Content-Type"] = ctype or "application/octet-stream"
        if self.sid: headers["Cookie"] = "sid=" + self.sid
        r = urllib.request.Request(self.base + path, data=data, method=method, headers=headers)
        try:
            resp = urllib.request.urlopen(r); status = resp.status
        except urllib.error.HTTPError as e:
            resp = e; status = e.code
        body = resp.read()
        sc = resp.headers.get("Set-Cookie", "")
        if sc.startswith("sid=") and sc.split(";")[0] != "sid=": self.sid = sc.split(";")[0][4:]
        try: return status, json.loads(body)
        except Exception: return status, body
    def get(self, p): return self.req("GET", p)
    def post(self, p, **f): return self.req("POST", p, form=f)
    def put(self, p, **f): return self.req("PUT", p, form=f)
    def delete(self, p): return self.req("DELETE", p)

def setup(base, state_file):
    a, b, c = Client(base), Client(base), Client(base)
    anon = Client(base)
    # ---- auth
    s, j = a.post("/api/auth/register", username="Alice", displayName="Alice A", password="secret1")
    check(s == 200 and j["user"]["username"] == "alice" and a.sid, "register alice")
    s, j = b.post("/api/auth/register", username="bob", displayName="Bob B", password="secret2"); check(s == 200, "register bob")
    s, j = c.post("/api/auth/register", username="carol", displayName="Carol", password="secret3"); check(s == 200, "register carol")
    check(anon.post("/api/auth/register", username="ALICE", displayName="x", password="secret9")[0] == 409, "duplicate username (case-insens.) -> 409")
    check(anon.post("/api/auth/register", username="a b", displayName="x", password="secret9")[0] == 400, "bad username -> 400")
    check(anon.post("/api/auth/register", username="shortpw", displayName="x", password="123")[0] == 400, "short password -> 400")
    check(anon.post("/api/auth/login", username="alice", password="wrong")[0] == 401, "wrong password -> 401")
    check(anon.post("/api/auth/login", username="nobody", password="whatever1")[0] == 401, "unknown user -> 401")
    check(anon.get("/api/me")[0] == 401 and anon.get("/api/feed")[0] == 401, "no session -> 401")
    a2 = Client(base); s, j = a2.post("/api/auth/login", username="ALICE", password="secret1"); check(s == 200 and a2.sid and a2.sid != a.sid, "login works (case-insensitive username)")
    s, j = a.get("/api/me"); check(s == 200 and j["user"]["displayName"] == "Alice A" and j["unread"] == 0, "/api/me")
    # ---- friend requests
    check(a.post("/api/friends/requests", username="alice")[0] == 400, "cannot add self")
    check(a.post("/api/friends/requests", username="ghost")[0] == 404, "request to unknown user 404")
    check(a.post("/api/friends/requests", username="bob")[0] == 200, "alice -> bob request")
    check(a.get("/api/friends")[1]["users"] == [] and b.get("/api/friends")[1]["users"] == [], "NOT friends before accept")
    check(a.post("/api/friends/requests", username="bob")[0] == 409, "duplicate request 409")
    check(b.post("/api/friends/requests", username="alice")[0] == 409, "reverse request while pending 409")
    j = b.get("/api/friends/requests")[1]; check(len(j["incoming"]) == 1 and j["incoming"][0]["username"] == "alice", "bob sees incoming")
    j = a.get("/api/friends/requests")[1]; check(len(j["outgoing"]) == 1 and j["outgoing"][0]["username"] == "bob", "alice sees outgoing")
    check(a.post("/api/friends/requests/bob/accept")[0] == 404, "sender cannot accept own request")
    check(c.post("/api/friends/requests/alice/accept")[0] == 404, "third party cannot accept")
    check(c.post("/api/friends/requests/alice/reject")[0] == 404, "third party cannot reject")
    check(b.get("/api/notifications")[1]["notifications"][0]["type"] == "friend_request", "bob got friend_request notification")
    check(b.post("/api/friends/requests/alice/accept")[0] == 200, "bob accepts")
    check(a.get("/api/friends")[1]["users"][0]["username"] == "bob" and b.get("/api/friends")[1]["users"][0]["username"] == "alice", "friends on both sides")
    check(b.get("/api/notifications")[1]["notifications"] == [], "stale request notification removed")
    check(a.get("/api/notifications")[1]["notifications"][0]["type"] == "request_accepted", "alice got accepted notification")
    # reject + cancel flows
    check(c.post("/api/friends/requests", username="alice")[0] == 200, "carol -> alice")
    check(a.post("/api/friends/requests/carol/reject")[0] == 200, "alice rejects carol")
    check(c.post("/api/friends/requests", username="alice")[0] == 200, "carol retries")
    check(c.delete("/api/friends/requests/alice")[0] == 200, "carol cancels")
    check(a.get("/api/friends/requests")[1]["incoming"] == [], "no pending left")
    check(c.delete("/api/friends/alice")[0] == 404, "unfriend non-friend 404")
    # ---- posts
    s, p1 = a.post("/api/posts", content='Hello "world" \\ مرحبا\nline2'); check(s == 200 and p1["id"] == 1 and "مرحبا" in p1["content"], "create post w/ unicode+quotes")
    check(a.post("/api/posts", content="   ")[0] == 400, "empty post 400")
    check(b.put("/api/posts/1", content="hacked")[0] == 403, "other user cannot edit -> 403")
    check(b.delete("/api/posts/1")[0] == 403, "other user cannot delete -> 403")
    s, j = a.put("/api/posts/1", content="Edited by Alice"); check(s == 200 and j["content"] == "Edited by Alice" and j["updatedAt"] >= j["createdAt"], "owner edit")
    s, p2 = a.post("/api/posts", content="second post"); s, p3 = a.post("/api/posts", content="to be deleted")
    # likes
    s, j = b.post("/api/posts/1/like"); check(s == 200 and j["likes"] == 1 and j["liked"], "like")
    check(b.post("/api/posts/1/like")[0] == 409, "double like 409")
    check(a.delete("/api/posts/1/like")[0] == 404, "unlike without like 404")
    s, j = b.delete("/api/posts/1/like"); check(s == 200 and j["likes"] == 0 and not j["liked"], "unlike")
    b.post("/api/posts/1/like")
    # comments
    check(b.post("/api/posts/1/comments", text="  ")[0] == 400, "empty comment 400")
    s, j = b.post("/api/posts/1/comments", text="Nice one!"); check(s == 200 and len(j["comments"]) == 1 and j["post"]["comments"] == 1, "comment")
    cid = j["comments"][0]["id"]
    s, j = a.post("/api/posts/1/comments", text="Thanks"); cid2 = j["comments"][1]["id"]
    check(a.delete("/api/posts/1/comments/%d" % cid)[0] == 403, "post owner cannot delete others' comment")
    check(b.delete("/api/posts/1/comments/%d" % cid2)[0] == 403, "cannot delete another user's comment")
    s, j = a.delete("/api/posts/1/comments/%d" % cid2); check(s == 200 and len(j["comments"]) == 1, "author deletes own comment")
    # delete post
    check(a.delete("/api/posts/%d" % p3["id"])[0] == 200 and a.get("/api/posts/%d" % p3["id"])[0] == 404, "delete post")
    check(b.post("/api/posts/%d/like" % p3["id"])[0] == 404, "cannot like deleted post")
    # feed rules
    ids = [p["id"] for p in b.get("/api/feed")[1]["posts"]]; check(ids == [2, 1], "bob feed = alice's posts newest first")
    check(c.get("/api/feed")[1]["posts"] == [], "carol (not a friend) sees nothing")
    check(a.get("/api/users/alice/posts")[1]["posts"][0]["id"] == 2, "profile posts")
    # notifications
    n = a.get("/api/notifications")[1]["notifications"]; types = sorted(x["type"] for x in n)
    check(types == ["comment", "like", "request_accepted"], "alice notifications: %s" % types)
    check(a.get("/api/me")[1]["unread"] == 3, "unread count 3")
    a.post("/api/notifications/read"); check(a.get("/api/me")[1]["unread"] == 0, "mark read")
    # ---- images
    check(a.req("POST", "/api/upload", raw=b"not an image", ctype="image/png")[0] == 400, "fake image rejected")
    s, j = a.req("POST", "/api/upload", raw=PNG, ctype="image/png"); check(s == 200 and j["path"].startswith("/uploads/"), "upload png")
    path = j["path"]
    s, body = a.get(path); check(s == 200 and body[:4] == b"\x89PNG", "uploaded file is served")
    s, pi = a.post("/api/posts", content="with picture", image=path); check(s == 200 and pi["image"] == path, "post with image")
    check(a.post("/api/posts", content="x", image="/uploads/../../etc/passwd")[0] == 400, "image path traversal rejected")
    check(a.post("/api/posts", content="x", image="/uploads/" + "0"*32 + ".png")[0] == 400, "nonexistent image rejected")
    s, j = b.req("POST", "/api/me/avatar", raw=PNG, ctype="image/png"); avatar = j["user"]["avatar"]; check(s == 200 and avatar.startswith("/uploads/"), "avatar upload")
    # ---- profile
    check(a.put("/api/me/profile", displayName="", bio="x")[0] == 400, "empty display name 400")
    s, j = a.put("/api/me/profile", displayName="Alice Al", bio="CS student"); check(s == 200 and j["bio"] == "CS student", "profile update")
    s, j = c.get("/api/users/alice"); check(j["user"]["displayName"] == "Alice Al" and j["relation"] == "none" and j["friends"] == 1, "view other profile")
    check(c.get("/api/users/ghost")[0] == 404, "unknown profile 404")
    # ---- data-structure features over HTTP
    check([u["username"] for u in c.get("/api/search/users?q=AL")[1]["users"]] == ["alice"], "Trie search (case-insens.)")
    s, d = a.get("/api/degrees?to=bob"); check(d["found"] and d["steps"] == 1, "BFS degrees")
    check(not a.get("/api/degrees?to=carol")[1]["found"], "BFS no connection")
    check(a.get("/api/communities")[1]["count"] == 2, "DFS groups")
    check([u["username"] for u in a.get("/api/directory")[1]["users"]] == ["alice", "bob", "carol"], "BST directory sorted")
    r = a.get("/api/rankings/users?order=desc")[1]; check(r["users"][0]["score"] == 1 and "passes" in r, "bubble sort users")
    check(a.get("/api/rankings/posts")[1]["posts"][0]["id"] == 1, "bubble sort posts by likes")
    check(a.get("/api/popular")[1]["users"][0]["score"] == 1, "popular users")
    check(a.get("/api/trending")[1]["posts"][0]["id"] == 1, "trending")
    check(len(a.get("/api/search/posts?q=SECOND")[1]["posts"]) == 1, "linear post search")
    s, st = a.get("/api/stats"); check(st["users"] == 3 and st["posts"] == 3 and st["friendships"] == 1, "stats")
    # suggestions: carol-?-alice-bob : bob befriends carol -> alice gets carol suggested via mutual friend bob
    b.post("/api/friends/requests", username="carol"); c.post("/api/friends/requests/bob/accept")
    s, j = a.get("/api/suggestions"); check([u["username"] for u in j["users"]] == ["carol"] and j["users"][0]["score"] == 1, "friend suggestion via mutual friend")
    # undo is per user: bob's last action was the request to carol? (accepted by carol) -> bob undoes own like first? check isolation
    s, j = c.post("/api/undo"); check(s == 200 and j["ok"], "carol undo (her accept)")
    check(b.get("/api/friends")[1]["users"][0]["username"] == "alice" and len(b.get("/api/friends")[1]["users"]) == 1, "carol's undo removed only that friendship")
    # ---- logout
    old = a2.sid; check(a2.post("/api/auth/logout")[0] == 200 and a2.get("/api/me")[0] == 401, "logout revokes session")
    # state for the persistence phase
    pst = a.get("/api/feed")  # alice feed: bob has no posts
    json.dump({"alice": a.sid, "bob": b.sid, "carol": c.sid, "avatar": avatar, "image_post": pi["id"], "image": path,
               "stats": a.get("/api/stats")[1], "post_ids": [1, 2, pi["id"]], "revoked": old}, open(state_file, "w"))

def verify(base, state_file):
    st = json.load(open(state_file))
    a, b, c = Client(base, st["alice"]), Client(base, st["bob"]), Client(base, st["carol"])
    check(a.get("/api/me")[1]["user"]["username"] == "alice", "session survived restart")
    check(Client(base, st["revoked"]).get("/api/me")[0] == 401, "revoked session stays revoked")
    fresh = Client(base); check(fresh.post("/api/auth/login", username="alice", password="secret1")[0] == 200, "password still valid after restart")
    check(fresh.post("/api/auth/login", username="alice", password="secret2")[0] == 401, "wrong password still rejected")
    s = a.get("/api/stats")[1]; check(s == st["stats"] or s["users"] == st["stats"]["users"], "stats identical after restart: %s" % s)
    check(s["users"] == 3 and s["posts"] == st["stats"]["posts"] and s["likes"] == st["stats"]["likes"] and s["comments"] == st["stats"]["comments"] and s["friendships"] == st["stats"]["friendships"], "counts match")
    nc = st.get("comments1", 1)
    p = a.get("/api/posts/1")[1]; check(p["content"] == "Edited by Alice" and p["likes"] == 1 and p["comments"] == nc, "edited post + like + comment persisted")
    check(a.get("/api/posts/3")[0] == 404, "deleted post stays deleted")
    check(a.get("/api/posts/%d" % st["image_post"])[1]["image"] == st["image"] and a.get(st["image"])[0] == 200, "image post + file persisted")
    check(b.get("/api/me")[1]["user"]["avatar"] == st["avatar"], "avatar persisted")
    check(a.get("/api/me")[1]["bio"] == "CS student", "profile bio persisted")
    check([u["username"] for u in b.get("/api/friends")[1]["users"]] == ["alice"], "friendships persisted (and undone friendship stayed undone)")
    c1 = b.get("/api/posts/1/comments")[1]["comments"]; check(len(c1) == nc and c1[0]["text"] == "Nice one!", "comments persisted")
    check(b.get("/api/posts/1")[1]["liked"], "like persisted per user")
    check([x["id"] for x in b.get("/api/feed")[1]["posts"]] == sorted(st["post_ids"], reverse=True), "feed order persisted")
    check(a.get("/api/me")[1]["unread"] == st.get("unread", 0), "notification read state persisted")
    if st.get("mutated"): return
    # new objects continue numbering without collisions (only on the first verify run)
    s, np = a.post("/api/posts", content="after restart"); check(s == 200 and np["id"] == st["post_ids"][-1] + 1, "new post id continues: %s" % np.get("id"))
    s, j = b.post("/api/posts/1/comments", text="after restart"); check(s == 200 and len(j["comments"]) == 2 and j["comments"][1]["id"] > c1[0]["id"], "new comment id continues")
    check(c.post("/api/friends/requests", username="alice")[0] == 200 and a.post("/api/friends/requests/carol/accept")[0] == 200, "friend flow works after restart")
    st["stats"] = a.get("/api/stats")[1]; st["post_ids"].append(np["id"])
    st["comments1"] = 2; st["unread"] = a.get("/api/me")[1]["unread"]; st["mutated"] = True
    json.dump(st, open(state_file, "w"))

if __name__ == "__main__":
    mode, base, sf = sys.argv[1], sys.argv[2], sys.argv[3]
    (setup if mode == "setup" else verify)(base, sf)
    print("%s: %d passed, %d failed" % (mode, passed, failed))
    sys.exit(1 if failed else 0)
