#include "SocialNetwork.hpp"

#include <cctype>
#include <climits>
#include <cstdlib>
#include <ctime>

namespace {

long long defaultClock() { return (long long)std::time(nullptr); }

string lowerAscii(const string& s) {
    string r = s;
    for (size_t i = 0; i < r.size(); i++)
        if (r[i] >= 'A' && r[i] <= 'Z') r[i] = (char)(r[i] - 'A' + 'a');
    return r;
}

string trimStr(const string& s) {
    size_t b = 0, e = s.size();
    while (b < e && isspace((unsigned char)s[b])) b++;
    while (e > b && isspace((unsigned char)s[e - 1])) e--;
    return s.substr(b, e - b);
}

bool validUsername(const string& n) {  // already lowercased
    if (n.size() < 3 || n.size() > 20) return false;
    for (size_t i = 0; i < n.size(); i++) {
        char c = n[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    return true;
}

// Pack (score, tie-breaker) into one heap key so equal scores come out in a fixed order.
long long heapKey(long long score, int tie) { return score * 4294967296LL + tie; }

}  // namespace

const char* statusName(Status s) {
    switch (s) {
        case Status::OK: return "OK";
        case Status::NOT_FOUND: return "NOT_FOUND";
        case Status::INVALID: return "INVALID";
        case Status::FORBIDDEN: return "FORBIDDEN";
        case Status::CONFLICT: return "CONFLICT";
        case Status::NOTHING_TO_UNDO: return "NOTHING_TO_UNDO";
        case Status::UNDO_FAILED: return "UNDO_FAILED";
    }
    return "?";
}

const char* relationName(Relation r) {
    switch (r) {
        case Relation::NONE: return "none";
        case Relation::SELF: return "self";
        case Relation::FRIENDS: return "friends";
        case Relation::REQUEST_SENT: return "request_sent";
        case Relation::REQUEST_RECEIVED: return "request_received";
    }
    return "none";
}

// ---------------------------------------------------------------------
// construction / helpers
// ---------------------------------------------------------------------
SocialNetwork::SocialNetwork()
    : recording(true), nextCommentId(1), sink(nullptr), clockFn(defaultClock) {}

SocialNetwork::~SocialNetwork() {
    for (int i = 0; i < users.size(); i++) delete users[i];
    for (int i = 0; i < posts.size(); i++) delete posts[i];
}

SocialNetwork::Post* SocialNetwork::livePost(int id) const {
    if (id < 1 || id > posts.size()) return nullptr;
    Post* p = posts[id - 1];
    return p->deleted ? nullptr : p;
}

UserBrief SocialNetwork::brief(int id) const {
    UserBrief b;
    if (!validUser(id)) return b;
    b.id = id;
    b.username = users[id]->username;
    b.displayName = users[id]->displayName;
    b.avatarPath = users[id]->avatarPath;
    return b;
}

PostView SocialNetwork::makePostView(const Post* p, int viewer) const {
    PostView v;
    v.id = p->id;
    v.author = brief(p->author);
    v.content = p->content;
    v.imagePath = p->imagePath;
    v.createdAt = p->createdAt;
    v.updatedAt = p->updatedAt;
    v.likeCount = p->likes.size();
    v.commentCount = p->comments.size();
    v.likedByViewer = viewer >= 0 && p->likes.contains(viewer);
    return v;
}

void SocialNetwork::emit(EventType t, int a, int b, int c, const string& s1,
                         const string& s2, const string& s3) {
    if (!sink) return;
    Event e;
    e.type = t; e.a = a; e.b = b; e.c = c;
    e.ts = clockFn(); e.s1 = s1; e.s2 = s2; e.s3 = s3;
    sink->onEvent(e);
}

void SocialNetwork::record(int type, int a, int b) {
    if (recording) users[a]->undoStack.push(Action{type, a, b});
}

void SocialNetwork::linkFriends(int a, int b) {
    if (!users[a]->friends.contains(b)) users[a]->friends.push_back(b);
    if (!users[b]->friends.contains(a)) users[b]->friends.push_back(a);
}
void SocialNetwork::unlinkFriends(int a, int b) {
    users[a]->friends.remove(b);
    users[b]->friends.remove(a);
}

// ---------------------------------------------------------------------
// users
// ---------------------------------------------------------------------
int SocialNetwork::createUser(const string& username, const string& displayName,
                              const string& bio, const string& avatar, const string& hash,
                              long long createdAt, bool announce) {
    User* u = new User();
    u->id = users.size();
    u->username = username;
    u->displayName = displayName;
    u->bio = bio;
    u->avatarPath = avatar;
    u->passwordHash = hash;
    u->createdAt = createdAt;
    users.push_back(u);
    index.put(username, u->id);   // HashTable
    trie.insert(username);        // Trie
    bst.insert(username);         // BST
    if (announce) emit(EventType::USER_CREATED, u->id, 0, 0, username, displayName, hash);
    return u->id;
}

Status SocialNetwork::registerUser(const string& username, const string& displayName,
                                   const string& passwordHash, int& outId) {
    outId = -1;
    string name = lowerAscii(username);
    if (!validUsername(name) || passwordHash.empty()) return Status::INVALID;
    string dn = trimStr(displayName);
    if (dn.empty()) dn = name;
    if ((int)dn.size() > MAX_DISPLAY) return Status::INVALID;
    if (findUser(name) != -1) return Status::CONFLICT;
    outId = createUser(name, dn, "", "", passwordHash, clockFn(), true);
    return Status::OK;
}

Status SocialNetwork::addSeedUser(const string& username, int& outId) {
    outId = -1;
    string name = lowerAscii(username);
    if (!validUsername(name)) return Status::INVALID;
    if (findUser(name) != -1) return Status::CONFLICT;
    outId = createUser(name, username, "", "", "", clockFn(), true);
    return Status::OK;
}

int SocialNetwork::findUser(const string& username) const {
    return index.get(lowerAscii(username));
}

bool SocialNetwork::getCredentials(const string& username, int& id, string& hash) const {
    id = findUser(username);
    if (id == -1) return false;
    hash = users[id]->passwordHash;
    return !hash.empty();   // seed accounts can never log in
}

Status SocialNetwork::getProfile(int viewer, int userId, ProfileView& out) const {
    if (!validUser(userId)) return Status::NOT_FOUND;
    User* u = users[userId];
    out.user = brief(userId);
    out.bio = u->bio;
    out.createdAt = u->createdAt;
    out.friendCount = u->friends.size();
    out.postCount = u->posts.size();
    out.relation = relationOf(viewer, userId);
    out.mutualFriends = 0;
    if (validUser(viewer) && viewer != userId) {
        for (auto* f = users[viewer]->friends.head; f; f = f->next)
            if (u->friends.contains(f->val)) out.mutualFriends++;
    }
    return Status::OK;
}

Status SocialNetwork::updateProfile(int actor, int target, const string& displayName,
                                    const string& bio) {
    if (!validUser(actor) || !validUser(target)) return Status::NOT_FOUND;
    if (actor != target) return Status::FORBIDDEN;
    string dn = trimStr(displayName);
    string b = trimStr(bio);
    if (dn.empty() || (int)dn.size() > MAX_DISPLAY || (int)b.size() > MAX_BIO)
        return Status::INVALID;
    users[target]->displayName = dn;
    users[target]->bio = b;
    emit(EventType::PROFILE_UPDATED, target, 0, 0, dn, b);
    return Status::OK;
}

Status SocialNetwork::setAvatar(int actor, int target, const string& avatarPath) {
    if (!validUser(actor) || !validUser(target)) return Status::NOT_FOUND;
    if (actor != target) return Status::FORBIDDEN;
    if ((int)avatarPath.size() > MAX_PATH_LENGTH) return Status::INVALID;
    users[target]->avatarPath = avatarPath;
    emit(EventType::AVATAR_UPDATED, target, 0, 0, avatarPath);
    return Status::OK;
}

// ---------------------------------------------------------------------
// friend requests (Graph edges are only created by acceptFriendRequest)
// ---------------------------------------------------------------------
Status SocialNetwork::sendFriendRequest(int actor, int target) {
    if (!validUser(actor) || !validUser(target)) return Status::NOT_FOUND;
    if (actor == target) return Status::INVALID;
    User* a = users[actor];
    if (a->friends.contains(target)) return Status::CONFLICT;    // already friends
    if (a->outgoing.contains(target)) return Status::CONFLICT;   // already requested
    if (a->incoming.contains(target)) return Status::CONFLICT;   // they asked first: accept it
    a->outgoing.push_back(target);
    users[target]->incoming.push_back(actor);
    emit(EventType::REQUEST_SENT, actor, target);
    record(ACT_SENT_REQUEST, actor, target);
    return Status::OK;
}

Status SocialNetwork::acceptFriendRequest(int actor, int fromUser) {
    if (!validUser(actor) || !validUser(fromUser)) return Status::NOT_FOUND;
    // Only the RECEIVER can accept: the request must be in the actor's incoming list.
    if (!users[actor]->incoming.contains(fromUser)) return Status::NOT_FOUND;
    users[actor]->incoming.remove(fromUser);
    users[fromUser]->outgoing.remove(actor);
    linkFriends(actor, fromUser);
    emit(EventType::REQUEST_ACCEPTED, fromUser, actor);
    record(ACT_ACCEPTED, actor, fromUser);
    return Status::OK;
}

Status SocialNetwork::rejectFriendRequest(int actor, int fromUser) {
    if (!validUser(actor) || !validUser(fromUser)) return Status::NOT_FOUND;
    if (!users[actor]->incoming.contains(fromUser)) return Status::NOT_FOUND;
    users[actor]->incoming.remove(fromUser);
    users[fromUser]->outgoing.remove(actor);
    emit(EventType::REQUEST_REJECTED, fromUser, actor);
    return Status::OK;
}

Status SocialNetwork::cancelFriendRequest(int actor, int toUser) {
    if (!validUser(actor) || !validUser(toUser)) return Status::NOT_FOUND;
    // Only the SENDER can cancel: the request must be in the actor's outgoing list.
    if (!users[actor]->outgoing.contains(toUser)) return Status::NOT_FOUND;
    users[actor]->outgoing.remove(toUser);
    users[toUser]->incoming.remove(actor);
    emit(EventType::REQUEST_CANCELLED, actor, toUser);
    record(ACT_CANCELLED, actor, toUser);
    return Status::OK;
}

Status SocialNetwork::unfriend(int actor, int other) {
    if (!validUser(actor) || !validUser(other)) return Status::NOT_FOUND;
    if (!users[actor]->friends.contains(other)) return Status::NOT_FOUND;
    unlinkFriends(actor, other);
    emit(EventType::FRIENDSHIP_REMOVED, actor, other);
    record(ACT_UNFRIENDED, actor, other);
    return Status::OK;
}

Relation SocialNetwork::relationOf(int viewer, int target) const {
    if (viewer == target) return Relation::SELF;
    if (!validUser(viewer) || !validUser(target)) return Relation::NONE;
    User* v = users[viewer];
    if (v->friends.contains(target)) return Relation::FRIENDS;
    if (v->outgoing.contains(target)) return Relation::REQUEST_SENT;
    if (v->incoming.contains(target)) return Relation::REQUEST_RECEIVED;
    return Relation::NONE;
}

DynamicArray<UserBrief> SocialNetwork::listFriends(int userId) const {
    DynamicArray<UserBrief> r;
    if (!validUser(userId)) return r;
    for (auto* f = users[userId]->friends.head; f; f = f->next) r.push_back(brief(f->val));
    return r;
}
DynamicArray<UserBrief> SocialNetwork::listIncomingRequests(int userId) const {
    DynamicArray<UserBrief> r;
    if (!validUser(userId)) return r;
    for (auto* f = users[userId]->incoming.head; f; f = f->next) r.push_back(brief(f->val));
    return r;
}
DynamicArray<UserBrief> SocialNetwork::listOutgoingRequests(int userId) const {
    DynamicArray<UserBrief> r;
    if (!validUser(userId)) return r;
    for (auto* f = users[userId]->outgoing.head; f; f = f->next) r.push_back(brief(f->val));
    return r;
}

// ---------------------------------------------------------------------
// posts / likes / comments
// ---------------------------------------------------------------------
Status SocialNetwork::createPost(int actor, const string& content, const string& imagePath,
                                 int& outId) {
    outId = 0;
    if (!validUser(actor)) return Status::NOT_FOUND;
    string c = trimStr(content);
        if ((c.empty() && imagePath.empty()) || (int)c.size() > MAX_POST ||
            (int)imagePath.size() > MAX_PATH_LENGTH)
            return Status::INVALID;
    Post* p = new Post();
    p->id = posts.size() + 1;
    p->author = actor;
    p->content = c;
    p->imagePath = imagePath;
    p->createdAt = p->updatedAt = clockFn();
    posts.push_back(p);
    users[actor]->posts.push_front(p->id);
    outId = p->id;
    emit(EventType::POST_CREATED, p->id, actor, 0, c, imagePath);
    return Status::OK;
}

Status SocialNetwork::editPost(int actor, int postId, const string& content) {
    if (!validUser(actor)) return Status::NOT_FOUND;
    Post* p = livePost(postId);
    if (!p) return Status::NOT_FOUND;
    if (p->author != actor) return Status::FORBIDDEN;
    string c = trimStr(content);
    if ((c.empty() && p->imagePath.empty()) || (int)c.size() > MAX_POST) return Status::INVALID;
    p->content = c;
    p->updatedAt = clockFn();
    emit(EventType::POST_EDITED, postId, 0, 0, c);
    return Status::OK;
}

Status SocialNetwork::deletePost(int actor, int postId) {
    if (!validUser(actor)) return Status::NOT_FOUND;
    Post* p = livePost(postId);
    if (!p) return Status::NOT_FOUND;
    if (p->author != actor) return Status::FORBIDDEN;
    p->deleted = true;                       // tombstone keeps ids stable
    users[p->author]->posts.remove(postId);
    p->likes.clear();
    p->comments.clear();
    emit(EventType::POST_DELETED, postId);
    return Status::OK;
}

Status SocialNetwork::likePost(int actor, int postId) {
    if (!validUser(actor)) return Status::NOT_FOUND;
    Post* p = livePost(postId);
    if (!p) return Status::NOT_FOUND;
    if (p->likes.contains(actor)) return Status::CONFLICT;
    p->likes.push_back(actor);
    emit(EventType::LIKE_ADDED, postId, actor);
    record(ACT_LIKED, actor, postId);
    return Status::OK;
}

Status SocialNetwork::unlikePost(int actor, int postId) {
    if (!validUser(actor)) return Status::NOT_FOUND;
    Post* p = livePost(postId);
    if (!p) return Status::NOT_FOUND;
    if (!p->likes.remove(actor)) return Status::NOT_FOUND;   // had not liked it
    emit(EventType::LIKE_REMOVED, postId, actor);
    record(ACT_UNLIKED, actor, postId);
    return Status::OK;
}

Status SocialNetwork::addComment(int actor, int postId, const string& text, int& outCommentId) {
    outCommentId = 0;
    if (!validUser(actor)) return Status::NOT_FOUND;
    Post* p = livePost(postId);
    if (!p) return Status::NOT_FOUND;
    string t = trimStr(text);
    if (t.empty() || (int)t.size() > MAX_COMMENT) return Status::INVALID;
    Comment c{nextCommentId++, actor, t, clockFn()};
    p->comments.push_back(c);
    outCommentId = c.id;
    emit(EventType::COMMENT_ADDED, c.id, postId, actor, t);
    return Status::OK;
}

Status SocialNetwork::deleteComment(int actor, int postId, int commentId) {
    if (!validUser(actor)) return Status::NOT_FOUND;
    Post* p = livePost(postId);
    if (!p) return Status::NOT_FOUND;
    for (auto* c = p->comments.head; c; c = c->next) {
        if (c->val.id == commentId) {
            if (c->val.user != actor) return Status::FORBIDDEN;   // only the author
            p->comments.remove(c->val);
            emit(EventType::COMMENT_DELETED, commentId, postId);
            return Status::OK;
        }
    }
    return Status::NOT_FOUND;
}

Status SocialNetwork::getPost(int viewer, int postId, PostView& out) const {
    Post* p = livePost(postId);
    if (!p) return Status::NOT_FOUND;
    out = makePostView(p, viewer);
    return Status::OK;
}

DynamicArray<CommentView> SocialNetwork::getComments(int postId) const {
    DynamicArray<CommentView> r;
    Post* p = livePost(postId);
    if (!p) return r;
    for (auto* c = p->comments.head; c; c = c->next) {
        CommentView v;
        v.id = c->val.id;
        v.author = brief(c->val.user);
        v.text = c->val.text;
        v.createdAt = c->val.createdAt;
        r.push_back(v);
    }
    return r;
}

DynamicArray<PostView> SocialNetwork::getUserPosts(int viewer, int userId, int offset,
                                                   int limit) const {
    DynamicArray<PostView> r;
    if (!validUser(userId)) return r;
    int i = 0;
    for (auto* p = users[userId]->posts.head; p && r.size() < limit; p = p->next, i++)
        if (i >= offset) r.push_back(makePostView(posts[p->val - 1], viewer));
    return r;
}

// ---------------------------------------------------------------------
// Feed (Max Heap by post id = newest first). Own posts + friends' posts.
// ---------------------------------------------------------------------
DynamicArray<PostView> SocialNetwork::feed(int viewer, int offset, int limit) const {
    DynamicArray<PostView> r;
    if (!validUser(viewer)) return r;
    MaxHeap heap;
    for (auto* p = users[viewer]->posts.head; p; p = p->next) heap.insert(p->val, p->val);
    for (auto* f = users[viewer]->friends.head; f; f = f->next)
        for (auto* p = users[f->val]->posts.head; p; p = p->next)
            heap.insert(p->val, p->val);
    for (int i = 0; i < offset && !heap.empty(); i++) heap.extractMax();
    for (int i = 0; i < limit && !heap.empty(); i++)
        r.push_back(makePostView(posts[heap.extractMax().id - 1], viewer));
    return r;
}

// Trending (Max Heap by likes*10 + comments; ties -> newest post first)
DynamicArray<PostView> SocialNetwork::trending(int viewer, int limit) const {
    DynamicArray<PostView> r;
    MaxHeap heap;
    for (int i = 0; i < posts.size(); i++) {
        if (posts[i]->deleted) continue;
        long long score = posts[i]->likes.size() * 10LL + posts[i]->comments.size();
        heap.insert(heapKey(score, posts[i]->id), posts[i]->id);
    }
    for (int i = 0; i < limit && !heap.empty(); i++)
        r.push_back(makePostView(posts[heap.extractMax().id - 1], viewer));
    return r;
}

// Most popular users (Max Heap by number of friends; ties -> lower id first)
DynamicArray<RankedUser> SocialNetwork::mostPopular(int limit) const {
    DynamicArray<RankedUser> r;
    MaxHeap heap;
    for (int i = 0; i < users.size(); i++)
        heap.insert(heapKey(users[i]->friends.size(), INT_MAX - i), i);
    for (int i = 0; i < limit && !heap.empty(); i++) {
        HeapItem it = heap.extractMax();
        RankedUser ru;
        ru.user = brief(it.id);
        ru.score = users[it.id]->friends.size();
        r.push_back(ru);
    }
    return r;
}

// Friend suggestions (Graph + Max Heap by mutual friends).
// Improvement: people with a pending request in either direction are not suggested.
DynamicArray<RankedUser> SocialNetwork::suggestFriends(int userId, int limit) const {
    DynamicArray<RankedUser> r;
    if (!validUser(userId)) return r;
    User* me = users[userId];
    int n = users.size();
    int* mutual = new int[n]();
    for (auto* f = me->friends.head; f; f = f->next)
        for (auto* ff = users[f->val]->friends.head; ff; ff = ff->next) {
            int c = ff->val;
            if (c != userId && !me->friends.contains(c) && !me->outgoing.contains(c) &&
                !me->incoming.contains(c))
                mutual[c]++;
        }
    MaxHeap heap;
    for (int i = 0; i < n; i++)
        if (mutual[i] > 0) heap.insert(heapKey(mutual[i], INT_MAX - i), i);
    for (int i = 0; i < limit && !heap.empty(); i++) {
        HeapItem it = heap.extractMax();
        RankedUser ru;
        ru.user = brief(it.id);
        ru.score = mutual[it.id];
        r.push_back(ru);
    }
    delete[] mutual;
    return r;
}

// Degrees of separation (BFS with Queue)
PathResult SocialNetwork::degreesOfSeparation(int a, int b) const {
    PathResult res;
    if (!validUser(a) || !validUser(b)) return res;
    int n = users.size();
    int* parent = new int[n];
    bool* visited = new bool[n]();
    for (int i = 0; i < n; i++) parent[i] = -1;

    Queue<int> q;
    q.enqueue(a);
    visited[a] = true;
    while (!q.empty()) {
        int cur = q.dequeue();
        if (cur == b) break;
        for (auto* f = users[cur]->friends.head; f; f = f->next) {
            if (!visited[f->val]) {
                visited[f->val] = true;
                parent[f->val] = cur;
                q.enqueue(f->val);
            }
        }
    }
    if (visited[b]) {
        int* path = new int[n];
        int len = 0;
        for (int cur = b; cur != -1; cur = parent[cur]) path[len++] = cur;
        res.found = true;
        res.steps = len - 1;
        for (int i = len - 1; i >= 0; i--) res.path.push_back(brief(path[i]));
        delete[] path;
    }
    delete[] parent;
    delete[] visited;
    return res;
}

// Connected components (DFS with Stack)
Components SocialNetwork::connectedComponents() const {
    Components res;
    int n = users.size();
    bool* visited = new bool[n]();
    for (int s = 0; s < n; s++) {
        if (visited[s]) continue;
        res.count++;
        Stack<int> st;
        st.push(s);
        while (!st.empty()) {
            int cur = st.pop();
            if (visited[cur]) continue;
            visited[cur] = true;
            GroupMember gm;
            gm.user = brief(cur);
            gm.group = res.count;
            res.members.push_back(gm);
            for (auto* f = users[cur]->friends.head; f; f = f->next)
                if (!visited[f->val]) st.push(f->val);
        }
    }
    delete[] visited;
    return res;
}

// BST: users sorted alphabetically
DynamicArray<UserBrief> SocialNetwork::listUsersSorted(int offset, int limit) const {
    DynamicArray<UserBrief> r;
    DynamicArray<string> names;
    bst.collectSorted(names);
    for (int i = offset; i < names.size() && r.size() < limit; i++)
        if (i >= 0) r.push_back(brief(findUser(names[i])));
    return r;
}

// Trie: username autocomplete
DynamicArray<UserBrief> SocialNetwork::autocomplete(const string& prefix, int limit) const {
    DynamicArray<UserBrief> r;
    if (prefix.empty()) return r;
    DynamicArray<string> names;
    trie.autocomplete(prefix, names, limit);
    for (int i = 0; i < names.size(); i++) r.push_back(brief(findUser(names[i])));
    return r;
}

// Bubble sort (with early exit when already sorted)
void SocialNetwork::bubbleSort(HeapItem* arr, int n, bool descending, SortStats& st) {
    for (int i = 0; i < n - 1; i++) {
        bool swapped = false;
        st.passes++;
        for (int j = 0; j < n - i - 1; j++) {
            bool outOfOrder = descending ? arr[j].score < arr[j + 1].score
                                         : arr[j].score > arr[j + 1].score;
            if (outOfOrder) {
                HeapItem tmp = arr[j];
                arr[j] = arr[j + 1];
                arr[j + 1] = tmp;
                swapped = true;
                st.swaps++;
            }
        }
        if (!swapped) break;
    }
}

SortedUsers SocialNetwork::sortUsersByFriends(bool descending) const {
    SortedUsers res;
    int n = users.size();
    if (n == 0) return res;
    HeapItem* arr = new HeapItem[n];
    for (int i = 0; i < n; i++) arr[i] = HeapItem{users[i]->friends.size(), i};
    bubbleSort(arr, n, descending, res.stats);
    for (int i = 0; i < n; i++) {
        RankedUser ru;
        ru.user = brief(arr[i].id);
        ru.score = arr[i].score;
        res.items.push_back(ru);
    }
    delete[] arr;
    return res;
}

SortedPosts SocialNetwork::sortPostsByLikes(int viewer, bool descending) const {
    SortedPosts res;
    int live = 0;
    for (int i = 0; i < posts.size(); i++) if (!posts[i]->deleted) live++;
    if (live == 0) return res;
    HeapItem* arr = new HeapItem[live];
    int k = 0;
    for (int i = 0; i < posts.size(); i++)
        if (!posts[i]->deleted) arr[k++] = HeapItem{posts[i]->likes.size(), i};
    bubbleSort(arr, live, descending, res.stats);
    for (int i = 0; i < live; i++) res.items.push_back(makePostView(posts[arr[i].id], viewer));
    delete[] arr;
    return res;
}

// Linear search over the users array (reports how many comparisons it needed)
UserSearch SocialNetwork::searchUser(const string& username) const {
    UserSearch res;
    string name = lowerAscii(trimStr(username));
    for (int i = 0; i < users.size(); i++) {
        res.comparisons++;
        if (users[i]->username == name) {
            res.found = true;
            res.position = i;
            res.user = brief(i);
            res.friendCount = users[i]->friends.size();
            res.postCount = users[i]->posts.size();
            return res;
        }
    }
    return res;
}

// Linear search over all posts: content contains keyword (ASCII case-insensitive)
PostSearch SocialNetwork::searchPosts(int viewer, const string& keyword) const {
    PostSearch res;
    string kw = lowerAscii(trimStr(keyword));
    if (kw.empty()) return res;
    for (int i = 0; i < posts.size(); i++) {
        if (posts[i]->deleted) continue;
        res.comparisons++;
        if (lowerAscii(posts[i]->content).find(kw) != string::npos)
            res.matches.push_back(makePostView(posts[i], viewer));
    }
    return res;
}

NetworkStats SocialNetwork::stats() const {
    NetworkStats s;
    s.users = users.size();
    int deg = 0;
    for (int i = 0; i < users.size(); i++) deg += users[i]->friends.size();
    s.friendships = deg / 2;
    for (int i = 0; i < posts.size(); i++) {
        if (posts[i]->deleted) continue;
        s.posts++;
        s.likes += posts[i]->likes.size();
        s.comments += posts[i]->comments.size();
    }
    s.avgFriends = users.empty() ? 0.0 : (double)deg / users.size();
    return s;
}

// ---------------------------------------------------------------------
// Undo (per-user Stack). Undo never creates instant friendships:
// undoing an unfriend/cancel re-sends a friend request instead.
// ---------------------------------------------------------------------
UndoResult SocialNetwork::undo(int actor) {
    UndoResult res;
    if (!validUser(actor)) { res.status = Status::NOT_FOUND; return res; }
    User* u = users[actor];
    if (u->undoStack.empty()) {
        res.status = Status::NOTHING_TO_UNDO;
        res.description = "Nothing to undo";
        return res;
    }
    Action act = u->undoStack.pop();
    bool old = recording;
    recording = false;
    Status st = Status::UNDO_FAILED;
    string other = validUser(act.b) ? users[act.b]->username : string("");
    switch (act.type) {
        case ACT_SENT_REQUEST:
            st = cancelFriendRequest(actor, act.b);
            res.description = "Cancelled friend request to " + other;
            break;
        case ACT_ACCEPTED:
            st = unfriend(actor, act.b);
            res.description = "Removed " + other + " from friends (undo accept)";
            break;
        case ACT_LIKED:
            st = unlikePost(actor, act.b);
            res.description = "Removed like from post #" + std::to_string(act.b);
            break;
        case ACT_UNFRIENDED:
            st = sendFriendRequest(actor, act.b);
            res.description = "Sent a new friend request to " + other + " (undo unfriend)";
            break;
        case ACT_UNLIKED:
            st = likePost(actor, act.b);
            res.description = "Re-liked post #" + std::to_string(act.b);
            break;
        case ACT_CANCELLED:
            st = sendFriendRequest(actor, act.b);
            res.description = "Re-sent friend request to " + other;
            break;
    }
    recording = old;
    if (st != Status::OK) {
        res.status = Status::UNDO_FAILED;
        res.description = "Could not undo: the situation has changed since then";
    }
    return res;
}

// ---------------------------------------------------------------------
// Random simulation (demo data). Friendships still go through request + accept.
// ---------------------------------------------------------------------
void SocialNetwork::simulate(int steps) {
    int n = users.size();
    if (n < 2) return;
    const char* samplePosts[] = {"Hello world!", "Nice day today", "Check this out",
                                 "Anyone up for coffee?", "New project started!"};
    const char* sampleComments[] = {"Great!", "Agree", "Haha", "Interesting"};

    bool old = recording;
    recording = false;  // simulation actions are not undoable
    for (int i = 0; i < steps; i++) {
        int action = rand() % 4;
        int u = rand() % n;
        if (action == 0) {
            int v = rand() % n;
            if (u == v) continue;
            if (sendFriendRequest(u, v) == Status::OK && rand() % 2 == 0)
                acceptFriendRequest(v, u);
            else if (users[u]->incoming.contains(v))
                acceptFriendRequest(u, v);
        } else if (action == 1) {
            int id;
            createPost(u, samplePosts[rand() % 5], "", id);
        } else if (posts.size() > 0) {
            int pid = rand() % posts.size() + 1;
            if (action == 2) likePost(u, pid);
            else { int cid; addComment(u, pid, sampleComments[rand() % 4], cid); }
        }
    }
    recording = old;
}

// ---------------------------------------------------------------------
// restore*: rebuild the in-memory structures from the database at startup
// ---------------------------------------------------------------------
bool SocialNetwork::restoreUser(int id, const string& username, const string& displayName,
                                const string& bio, const string& avatar,
                                const string& passwordHash, long long createdAt) {
    if (id != users.size() || findUser(username) != -1) return false;
    createUser(username, displayName, bio, avatar, passwordHash, createdAt, false);
    return true;
}

bool SocialNetwork::restoreFriendship(int a, int b) {
    if (!validUser(a) || !validUser(b) || a == b) return false;
    linkFriends(a, b);
    return true;
}

bool SocialNetwork::restoreRequest(int from, int to) {
    if (!validUser(from) || !validUser(to) || from == to) return false;
    if (users[from]->outgoing.contains(to)) return false;
    users[from]->outgoing.push_back(to);
    users[to]->incoming.push_back(from);
    return true;
}

bool SocialNetwork::restorePost(int id, int author, const string& content, const string& image,
                                long long createdAt, long long updatedAt, bool deleted) {
    if (id != posts.size() + 1 || !validUser(author)) return false;
    Post* p = new Post();
    p->id = id;
    p->author = author;
    p->content = content;
    p->imagePath = image;
    p->createdAt = createdAt;
    p->updatedAt = updatedAt;
    p->deleted = deleted;
    posts.push_back(p);
    if (!deleted) users[author]->posts.push_front(id);   // newest first
    return true;
}

bool SocialNetwork::restoreLike(int postId, int userId) {
    Post* p = livePost(postId);
    if (!p || !validUser(userId) || p->likes.contains(userId)) return false;
    p->likes.push_back(userId);
    return true;
}

bool SocialNetwork::restoreComment(int id, int postId, int userId, const string& text,
                                   long long createdAt) {
    Post* p = livePost(postId);
    if (!p || !validUser(userId)) return false;
    p->comments.push_back(Comment{id, userId, text, createdAt});
    if (id >= nextCommentId) nextCommentId = id + 1;
    return true;
}
