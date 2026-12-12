// Phase 1 tests: data structures + core behaviour. No test framework needed.
#include <iostream>
#include "../core/SocialNetwork.hpp"

static int g_pass = 0, g_fail = 0;
#define CHECK(c) do { if (c) g_pass++; else { g_fail++; \
    std::cout << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

static long long g_t = 1000;
static long long fakeClock() { return g_t++; }

class RecSink : public EventSink {
public:
    DynamicArray<Event> ev;
    void onEvent(const Event& e) override { ev.push_back(e); }
    int count(EventType t) const { int n = 0; for (int i = 0; i < ev.size(); i++) if (ev[i].type == t) n++; return n; }
};

static int reg(SocialNetwork& n, const char* name) {
    int id; Status s = n.registerUser(name, name, "hash$" + string(name), id);
    CHECK(s == Status::OK); return id;
}
static void befriend(SocialNetwork& n, int a, int b) {
    CHECK(n.sendFriendRequest(a, b) == Status::OK);
    CHECK(n.acceptFriendRequest(b, a) == Status::OK);
}

static void testDataStructures() {
    DynamicArray<int> a;
    for (int i = 0; i < 100; i++) a.push_back(i);
    CHECK(a.size() == 100 && a[99] == 99);
    DynamicArray<int> moved(std::move(a));
    CHECK(moved.size() == 100 && a.size() == 0);
    a.push_back(7); CHECK(a[0] == 7);   // moved-from array is still usable

    LinkedList<int> l;
    l.push_back(1); l.push_back(2); l.push_front(0);
    CHECK(l.size() == 3 && l.head->val == 0 && l.tail->val == 2);
    CHECK(l.contains(2) && !l.contains(9));
    CHECK(l.remove(2) && l.tail->val == 1 && l.size() == 2);
    CHECK(!l.remove(42));
    CHECK(l.pop_front() == 0 && l.pop_front() == 1 && l.empty() && l.tail == nullptr);
    l.push_back(5); l.clear(); CHECK(l.empty());

    Stack<int> s; s.push(1); s.push(2); s.push(3);
    CHECK(s.pop() == 3 && s.pop() == 2 && s.size() == 1);
    Queue<int> q; q.enqueue(1); q.enqueue(2); q.enqueue(3);
    CHECK(q.dequeue() == 1 && q.dequeue() == 2 && q.size() == 1);

    HashTable h;
    CHECK(h.put("ann", 1) && !h.put("ann", 5) && h.get("ann") == 5 && h.get("zzz") == -1);
    for (int i = 0; i < 1000; i++) h.put("k" + std::to_string(i), i);   // forces chaining
    bool all = true;
    for (int i = 0; i < 1000; i++) if (h.get("k" + std::to_string(i)) != i) all = false;
    CHECK(all);

    MaxHeap heap;
    int vals[] = {5, 1, 9, 3, 7, 9, 2};
    for (int v : vals) heap.insert(v, v);
    long long prev = 1000; bool sorted = true; int cnt = 0;
    while (!heap.empty()) { long long x = heap.extractMax().score; if (x > prev) sorted = false; prev = x; cnt++; }
    CHECK(sorted && cnt == 7);

    BST b; b.insert("mona"); b.insert("ahmed"); b.insert("zed"); b.insert("nour"); b.insert("ahmed");
    DynamicArray<string> out; b.collectSorted(out);
    CHECK(out.size() == 4 && out[0] == "ahmed" && out[1] == "mona" && out[3] == "zed");

    Trie t; t.insert("sara"); t.insert("sam"); t.insert("omar");
    DynamicArray<string> m;
    CHECK(t.autocomplete("SA", m, 10) == 2);
    CHECK(t.autocomplete("x", m, 10) == 0);
    DynamicArray<string> m2; CHECK(t.autocomplete("s", m2, 1) == 1);
}

static void testUsers() {
    SocialNetwork n; n.setClock(fakeClock);
    int a = reg(n, "Sara");
    int id;
    CHECK(n.registerUser("sara", "x", "h", id) == Status::CONFLICT);     // case-insensitive
    CHECK(n.registerUser("ab", "x", "h", id) == Status::INVALID);        // too short
    CHECK(n.registerUser("bad name", "x", "h", id) == Status::INVALID);
    CHECK(n.registerUser("ok_name", "x", "", id) == Status::INVALID);    // empty hash
    CHECK(n.findUser("SARA") == a && n.findUser("nobody") == -1);
    string hash; int cid;
    CHECK(n.getCredentials("sara", cid, hash) && hash == "hash$Sara" && cid == a);
    CHECK(!n.getCredentials("ghost", cid, hash));
    int seed; CHECK(n.addSeedUser("seedy", seed) == Status::OK);
    CHECK(!n.getCredentials("seedy", cid, hash));                        // seeds cannot log in
    int b = reg(n, "ahmed");
    CHECK(n.updateProfile(a, a, "Sara A.", "hello") == Status::OK);
    CHECK(n.updateProfile(b, a, "Hacked", "x") == Status::FORBIDDEN);    // authorization
    CHECK(n.setAvatar(b, a, "/x.png") == Status::FORBIDDEN);
    CHECK(n.setAvatar(a, a, "/uploads/a.png") == Status::OK);
    CHECK(n.updateProfile(a, a, "", "") == Status::INVALID);
    ProfileView pv; CHECK(n.getProfile(b, a, pv) == Status::OK);
    CHECK(pv.user.displayName == "Sara A." && pv.bio == "hello" && pv.user.avatarPath == "/uploads/a.png");
    CHECK(pv.relation == Relation::NONE && n.getProfile(a, 99, pv) == Status::NOT_FOUND);
}

static void testFriendRequests() {
    SocialNetwork n; n.setClock(fakeClock);
    RecSink sink; n.setEventSink(&sink);
    int a = reg(n, "alice"), b = reg(n, "bob"), c = reg(n, "carol");
    CHECK(n.sendFriendRequest(a, a) == Status::INVALID);
    CHECK(n.sendFriendRequest(a, 99) == Status::NOT_FOUND);
    CHECK(n.sendFriendRequest(a, b) == Status::OK);
    // NO instant friendship:
    CHECK(n.listFriends(a).size() == 0 && n.listFriends(b).size() == 0);
    CHECK(n.relationOf(a, b) == Relation::REQUEST_SENT && n.relationOf(b, a) == Relation::REQUEST_RECEIVED);
    CHECK(n.sendFriendRequest(a, b) == Status::CONFLICT);      // duplicate
    CHECK(n.sendFriendRequest(b, a) == Status::CONFLICT);      // reverse while pending
    CHECK(n.listIncomingRequests(b).size() == 1 && n.listOutgoingRequests(a).size() == 1);
    // authorization: sender / third party cannot accept or reject
    CHECK(n.acceptFriendRequest(a, b) == Status::NOT_FOUND);
    CHECK(n.acceptFriendRequest(c, a) == Status::NOT_FOUND);
    CHECK(n.rejectFriendRequest(c, a) == Status::NOT_FOUND);
    CHECK(n.cancelFriendRequest(b, a) == Status::NOT_FOUND);   // receiver cannot cancel
    CHECK(n.listFriends(a).size() == 0);
    CHECK(n.acceptFriendRequest(b, a) == Status::OK);
    CHECK(n.relationOf(a, b) == Relation::FRIENDS && n.listFriends(a).size() == 1);
    CHECK(n.listIncomingRequests(b).size() == 0 && n.listOutgoingRequests(a).size() == 0);
    CHECK(n.sendFriendRequest(a, b) == Status::CONFLICT);      // already friends
    CHECK(sink.count(EventType::REQUEST_SENT) == 1 && sink.count(EventType::REQUEST_ACCEPTED) == 1);
    // reject
    CHECK(n.sendFriendRequest(c, a) == Status::OK);
    CHECK(n.rejectFriendRequest(a, c) == Status::OK);
    CHECK(n.relationOf(a, c) == Relation::NONE && n.listIncomingRequests(a).size() == 0);
    // cancel
    CHECK(n.sendFriendRequest(c, a) == Status::OK);
    CHECK(n.cancelFriendRequest(c, a) == Status::OK);
    CHECK(n.listIncomingRequests(a).size() == 0 && n.cancelFriendRequest(c, a) == Status::NOT_FOUND);
    CHECK(sink.count(EventType::REQUEST_REJECTED) == 1 && sink.count(EventType::REQUEST_CANCELLED) == 1);
    // unfriend (either side)
    CHECK(n.unfriend(b, a) == Status::OK);
    CHECK(n.relationOf(a, b) == Relation::NONE && n.unfriend(a, b) == Status::NOT_FOUND);
    CHECK(sink.count(EventType::FRIENDSHIP_REMOVED) == 1);
    // can request again afterwards
    CHECK(n.sendFriendRequest(a, b) == Status::OK);
}

static void testPostsAuthorization() {
    SocialNetwork n; n.setClock(fakeClock);
    RecSink sink; n.setEventSink(&sink);
    int a = reg(n, "alice"), b = reg(n, "bob");
    int p, c1, c2;
    CHECK(n.createPost(a, "   ", "", p) == Status::INVALID);
    CHECK(n.createPost(a, string(2001, 'x'), "", p) == Status::INVALID);
    CHECK(n.createPost(a, "Hello World", "", p) == Status::OK && p == 1);
    int pimg; CHECK(n.createPost(a, "", "/uploads/1.png", pimg) == Status::OK);   // image-only post
    CHECK(n.editPost(b, p, "hacked") == Status::FORBIDDEN);
    CHECK(n.deletePost(b, p) == Status::FORBIDDEN);
    CHECK(n.editPost(a, p, "Hello Edited") == Status::OK);
    CHECK(n.editPost(a, pimg, "") == Status::OK);                                   // image keeps it valid
    PostView pv; CHECK(n.getPost(b, p, pv) == Status::OK && pv.content == "Hello Edited" && pv.updatedAt > pv.createdAt);
    // likes
    CHECK(n.likePost(b, p) == Status::OK && n.likePost(b, p) == Status::CONFLICT);
    CHECK(n.getPost(b, p, pv) == Status::OK && pv.likeCount == 1 && pv.likedByViewer);
    CHECK(n.getPost(a, p, pv) == Status::OK && !pv.likedByViewer);
    CHECK(n.unlikePost(a, p) == Status::NOT_FOUND);                                 // never liked
    CHECK(n.unlikePost(b, p) == Status::OK && n.unlikePost(b, p) == Status::NOT_FOUND);
    // comments
    CHECK(n.addComment(b, p, " ", c1) == Status::INVALID);
    CHECK(n.addComment(b, p, "Nice", c1) == Status::OK);
    CHECK(n.addComment(a, p, "Thanks", c2) == Status::OK && c2 != c1);
    CHECK(n.deleteComment(a, p, c1) == Status::FORBIDDEN);       // even the post owner can't delete others' comments
    CHECK(n.deleteComment(b, p, c2) == Status::FORBIDDEN);
    CHECK(n.deleteComment(b, p, 999) == Status::NOT_FOUND);
    CHECK(n.deleteComment(b, p, c1) == Status::OK);
    DynamicArray<CommentView> cm = n.getComments(p);
    CHECK(cm.size() == 1 && cm[0].id == c2 && cm[0].author.username == "alice");
    // delete post
    CHECK(n.deletePost(a, p) == Status::OK);
    CHECK(n.getPost(a, p, pv) == Status::NOT_FOUND && n.likePost(b, p) == Status::NOT_FOUND);
    CHECK(n.editPost(a, p, "x") == Status::NOT_FOUND && n.deletePost(a, p) == Status::NOT_FOUND);
    CHECK(n.getComments(p).size() == 0 && n.getUserPosts(a, a, 0, 10).size() == 1);
    CHECK(n.stats().posts == 1);
    CHECK(sink.count(EventType::POST_CREATED) == 2 && sink.count(EventType::POST_EDITED) == 2 &&
          sink.count(EventType::POST_DELETED) == 1 && sink.count(EventType::LIKE_ADDED) == 1 &&
          sink.count(EventType::LIKE_REMOVED) == 1 && sink.count(EventType::COMMENT_ADDED) == 2 &&
          sink.count(EventType::COMMENT_DELETED) == 1);
}

static void testUndoIsolation() {
    SocialNetwork n; n.setClock(fakeClock);
    int a = reg(n, "alice"), b = reg(n, "bob"), c = reg(n, "carol");
    int p; n.createPost(c, "post", "", p);
    CHECK(n.undo(a).status == Status::NOTHING_TO_UNDO);
    n.sendFriendRequest(a, b);       // a's stack: sent
    n.likePost(b, p);                // b's stack: liked
    CHECK(n.undo(c).status == Status::NOTHING_TO_UNDO);                    // c did nothing
    UndoResult r = n.undo(a);                                              // a undoes ONLY own request
    CHECK(r.status == Status::OK && n.relationOf(a, b) == Relation::NONE);
    PostView pv; n.getPost(b, p, pv); CHECK(pv.likeCount == 1);            // b's like untouched
    CHECK(n.undo(a).status == Status::NOTHING_TO_UNDO);
    CHECK(n.undo(b).status == Status::OK);
    n.getPost(b, p, pv); CHECK(pv.likeCount == 0);
    // undo accept -> unfriend, undo unfriend -> NEW REQUEST (never instant friendship)
    n.sendFriendRequest(a, b); n.acceptFriendRequest(b, a);
    CHECK(n.undo(b).status == Status::OK && n.relationOf(a, b) == Relation::NONE);
    n.sendFriendRequest(a, c); n.acceptFriendRequest(c, a); n.unfriend(a, c);
    CHECK(n.undo(a).status == Status::OK);
    CHECK(n.relationOf(a, c) == Relation::REQUEST_SENT && n.listFriends(a).size() == 0);
    // undo becomes impossible if the state changed
    n.sendFriendRequest(b, a);       // a already has incoming from b
    CHECK(n.relationOf(a, b) == Relation::REQUEST_RECEIVED);
    n.acceptFriendRequest(a, b);     // a's stack top: accepted(b)
    n.unfriend(b, a);                // b removes friendship
    UndoResult bad = n.undo(a);      // a's undo of "accept" -> unfriend fails
    CHECK(bad.status == Status::UNDO_FAILED);
    // undo does not record itself
    int d = reg(n, "dave"); n.sendFriendRequest(d, a); n.undo(d); CHECK(n.undo(d).status == Status::NOTHING_TO_UNDO);
}

static void testFeaturesOnDS() {
    SocialNetwork n; n.setClock(fakeClock);
    int ids[8]; const char* names[] = {"ahmed", "sara", "mona", "omar", "nour", "youssef", "zoe", "samy"};
    for (int i = 0; i < 8; i++) ids[i] = reg(n, names[i]);
    // chain: ahmed-sara-mona-omar ; star: nour-youssef ; isolated: zoe, samy
    befriend(n, ids[0], ids[1]); befriend(n, ids[1], ids[2]); befriend(n, ids[2], ids[3]);
    befriend(n, ids[4], ids[5]); befriend(n, ids[0], ids[2]);
    int p1, p2, p3, p4;
    n.createPost(ids[1], "Coffee time", "", p1);
    n.createPost(ids[2], "New PROJECT started", "", p2);
    n.createPost(ids[3], "omar post", "", p3);
    n.createPost(ids[0], "my own post", "", p4);
    n.createPost(ids[4], "stranger post", "", p4);
    // Feed (Max Heap): own + friends, newest first, never strangers
    DynamicArray<PostView> f = n.feed(ids[0], 0, 10);
    CHECK(f.size() == 3);
    CHECK(f[0].content == "my own post" && f[1].content == "New PROJECT started" && f[2].content == "Coffee time");
    CHECK(n.feed(ids[0], 1, 1).size() == 1 && n.feed(ids[0], 1, 1)[0].content == "New PROJECT started");
    CHECK(n.feed(ids[6], 0, 10).size() == 0);
    // Trending (Max Heap): likes*10 + comments
    n.likePost(ids[0], p1); n.likePost(ids[2], p1); int cid; n.addComment(ids[0], p2, "nice", cid);
    DynamicArray<PostView> tr = n.trending(ids[0], 2);
    CHECK(tr.size() == 2 && tr[0].id == p1 && tr[1].id == p2);
    // Most popular (Max Heap by friends): sara has 2, mona 3? -> mona(ahmed,sara,omar)=3, ahmed=2, sara=2
    DynamicArray<RankedUser> pop = n.mostPopular(3);
    CHECK(pop[0].user.username == "mona" && pop[0].score == 3);
    CHECK(pop[1].user.username == "ahmed" && pop[2].user.username == "sara");   // tie -> lower id
    // Suggestions (Graph + Heap): ahmed's friends: sara, mona -> omar via mona(1)
    DynamicArray<RankedUser> sg = n.suggestFriends(ids[0], 5);
    CHECK(sg.size() == 1 && sg[0].user.username == "omar" && sg[0].score == 1);
    n.sendFriendRequest(ids[0], ids[3]);                 // pending -> no longer suggested
    CHECK(n.suggestFriends(ids[0], 5).size() == 0);
    // BFS
    PathResult pr = n.degreesOfSeparation(ids[0], ids[3]);
    CHECK(pr.found && pr.steps == 2 && pr.path[0].username == "ahmed" && pr.path[2].username == "omar");
    CHECK(!n.degreesOfSeparation(ids[0], ids[4]).found);
    CHECK(n.degreesOfSeparation(ids[0], ids[0]).steps == 0 && !n.degreesOfSeparation(0, 99).found);
    // DFS components: {ahmed,sara,mona,omar} {nour,youssef} {zoe} {samy}
    Components cc = n.connectedComponents();
    CHECK(cc.count == 4 && cc.members.size() == 8 && cc.members[0].group == 1);
    // BST sorted
    DynamicArray<UserBrief> su = n.listUsersSorted(0, 100);
    CHECK(su.size() == 8 && su[0].username == "ahmed" && su[7].username == "zoe");
    CHECK(n.listUsersSorted(2, 2).size() == 2 && n.listUsersSorted(2, 2)[0].username == "nour");
    // Trie
    DynamicArray<UserBrief> ac = n.autocomplete("S", 10);
    CHECK(ac.size() == 2 && ac[0].username == "samy" && ac[1].username == "sara");
    CHECK(n.autocomplete("q", 10).size() == 0 && n.autocomplete("", 10).size() == 0);
    // Bubble sort
    SortedUsers sd = n.sortUsersByFriends(true);
    CHECK(sd.items[0].user.username == "mona" && sd.items[7].score == 0 && sd.stats.passes >= 1);
    SortedUsers sa = n.sortUsersByFriends(false);
    CHECK(sa.items[0].score == 0 && sa.items[7].user.username == "mona");
    SortedPosts sp = n.sortPostsByLikes(ids[0], true);
    CHECK(sp.items.size() == 5 && sp.items[0].id == p1 && sp.items[0].likeCount == 2);
    SortedPosts sorted2 = n.sortPostsByLikes(ids[0], false);
    CHECK(sorted2.items[4].id == p1);
    // Linear search
    UserSearch us = n.searchUser("MONA"); CHECK(us.found && us.position == 2 && us.comparisons == 3 && us.friendCount == 3);
    UserSearch miss = n.searchUser("nobody"); CHECK(!miss.found && miss.comparisons == 8);
    PostSearch ps = n.searchPosts(ids[0], "project"); CHECK(ps.matches.size() == 1 && ps.comparisons == 5);
    CHECK(n.searchPosts(ids[0], "zzzz").matches.size() == 0 && n.searchPosts(ids[0], "  ").comparisons == 0);
    // deleted posts disappear from every feature
    n.deletePost(ids[1], p1);
    CHECK(n.feed(ids[0], 0, 10).size() == 2 && n.trending(ids[0], 10).size() == 4);
    CHECK(n.sortPostsByLikes(ids[0], true).items.size() == 4 && n.searchPosts(ids[0], "coffee").matches.size() == 0);
    NetworkStats st = n.stats(); CHECK(st.users == 8 && st.friendships == 5 && st.posts == 4);
    // simulation keeps invariants (friend lists symmetric, no instant duplicates)
    SocialNetwork sim; sim.setClock(fakeClock);
    for (int i = 0; i < 6; i++) { int id; sim.addSeedUser(string("user") + std::to_string(i), id); }
    sim.simulate(500);
    bool sym = true;
    for (int i = 0; i < 6; i++) { DynamicArray<UserBrief> fl = sim.listFriends(i);
        for (int k = 0; k < fl.size(); k++) if (sim.relationOf(fl[k].id, i) != Relation::FRIENDS) sym = false; }
    CHECK(sym && sim.stats().posts > 0);
}

static void testRestore() {
    SocialNetwork n;
    CHECK(n.restoreUser(0, "ann", "Ann", "bio", "", "h1", 5) && n.restoreUser(1, "bob", "Bob", "", "/a.png", "h2", 6));
    CHECK(!n.restoreUser(5, "bad", "x", "", "", "h", 1));           // id must be sequential
    CHECK(n.restoreFriendship(0, 1) && n.restoreRequest(1, 0) );
    CHECK(n.restorePost(1, 0, "first", "", 10, 10, false) && n.restorePost(2, 1, "gone", "", 11, 11, true) &&
          n.restorePost(3, 0, "third", "", 12, 12, false));
    CHECK(n.restoreLike(1, 1) && n.restoreComment(7, 1, 1, "hi", 13));
    CHECK(n.findUser("ann") == 0 && n.relationOf(0, 1) == Relation::FRIENDS);
    DynamicArray<PostView> f = n.feed(1, 0, 10);
    CHECK(f.size() == 2 && f[0].id == 3 && f[1].likeCount == 1 && f[1].commentCount == 1);
    CHECK(n.getUserPosts(0, 0, 0, 10).size() == 2 && n.getPost(0, 2, f[0]) == Status::NOT_FOUND);
    int cid; n.addComment(0, 1, "new", cid); CHECK(cid == 8);       // comment counter continues
    int pid; n.createPost(0, "next", "", pid); CHECK(pid == 4);
    string h; int id; CHECK(n.getCredentials("ANN", id, h) && h == "h1");
}

int main() {
    testDataStructures(); testUsers(); testFriendRequests(); testPostsAuthorization();
    testUndoIsolation(); testFeaturesOnDS(); testRestore();
    std::cout << g_pass << " passed, " << g_fail << " failed\n";
    return g_fail == 0 ? 0 : 1;
}
