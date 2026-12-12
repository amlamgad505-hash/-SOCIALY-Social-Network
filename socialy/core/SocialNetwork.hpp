#pragma once
// =====================================================================
//  SOCIALY core -- the original Social Network Simulator, refactored.
//  * No cin/cout: every operation returns a Status and/or plain data (Types.hpp).
//  * Every mutating operation takes the ACTING user's id and enforces authorization.
//  * Friendships only come from request -> accept. No instant friending.
//  * Undo stacks are per user.
//  * Single-threaded: the web server serialises calls with a mutex.
// =====================================================================
#include <string>
#include "Types.hpp"
#include "ds/DynamicArray.hpp"
#include "ds/LinkedList.hpp"
#include "ds/Stack.hpp"
#include "ds/Queue.hpp"
#include "ds/HashTable.hpp"
#include "ds/MaxHeap.hpp"
#include "ds/BST.hpp"
#include "ds/Trie.hpp"

class SocialNetwork {
public:
    static constexpr int MAX_DISPLAY = 40;
    static constexpr int MAX_BIO = 300;
    static constexpr int MAX_POST = 2000;
    static constexpr int MAX_COMMENT = 500;
    static constexpr int MAX_PATH_LENGTH = 255;

    SocialNetwork();
    ~SocialNetwork();
    SocialNetwork(const SocialNetwork&) = delete;
    SocialNetwork& operator=(const SocialNetwork&) = delete;

    void setEventSink(EventSink* s) { sink = s; }
    void setClock(long long (*fn)()) { clockFn = fn; }

    // ---------------- users / auth data / profiles ----------------
    int userCount() const { return users.size(); }
    UserBrief userBrief(int id) const { return brief(id); }
    // username must match [A-Za-z0-9_]{3,20}; stored lowercase. passwordHash is opaque
    // (hashed by the server layer) and must be non-empty.
    Status registerUser(const string& username, const string& displayName,
                        const string& passwordHash, int& outId);
    // Demo/seed account that cannot log in (empty hash). Used by CLI + simulation.
    Status addSeedUser(const string& username, int& outId);
    int findUser(const string& username) const;                 // HashTable, -1 if none
    bool getCredentials(const string& username, int& id, string& hash) const;
    Status getProfile(int viewer, int userId, ProfileView& out) const;
    Status updateProfile(int actor, int target, const string& displayName, const string& bio);
    Status setAvatar(int actor, int target, const string& avatarPath);

    // ---------------- friendships (Graph) via requests ----------------
    Status sendFriendRequest(int actor, int target);
    Status acceptFriendRequest(int actor, int fromUser);
    Status rejectFriendRequest(int actor, int fromUser);
    Status cancelFriendRequest(int actor, int toUser);
    Status unfriend(int actor, int other);
    Relation relationOf(int viewer, int target) const;
    DynamicArray<UserBrief> listFriends(int userId) const;
    DynamicArray<UserBrief> listIncomingRequests(int userId) const;
    DynamicArray<UserBrief> listOutgoingRequests(int userId) const;

    // ---------------- posts / likes / comments ----------------
    Status createPost(int actor, const string& content, const string& imagePath, int& outId);
    Status editPost(int actor, int postId, const string& content);
    Status deletePost(int actor, int postId);
    Status likePost(int actor, int postId);
    Status unlikePost(int actor, int postId);
    Status addComment(int actor, int postId, const string& text, int& outCommentId);
    Status deleteComment(int actor, int postId, int commentId);
    Status getPost(int viewer, int postId, PostView& out) const;
    DynamicArray<CommentView> getComments(int postId) const;
    DynamicArray<PostView> getUserPosts(int viewer, int userId, int offset, int limit) const;

    // ---------------- data-structure features ----------------
    DynamicArray<PostView> feed(int viewer, int offset, int limit) const;           // Max Heap
    DynamicArray<PostView> trending(int viewer, int limit) const;                    // Max Heap
    DynamicArray<RankedUser> mostPopular(int limit) const;                           // Max Heap
    DynamicArray<RankedUser> suggestFriends(int userId, int limit) const;            // Graph + Max Heap
    PathResult degreesOfSeparation(int a, int b) const;                              // BFS + Queue
    Components connectedComponents() const;                                          // DFS + Stack
    DynamicArray<UserBrief> listUsersSorted(int offset, int limit) const;            // BST
    DynamicArray<UserBrief> autocomplete(const string& prefix, int limit) const;     // Trie
    SortedUsers sortUsersByFriends(bool descending) const;                           // Bubble sort
    SortedPosts sortPostsByLikes(int viewer, bool descending) const;                 // Bubble sort
    UserSearch searchUser(const string& username) const;                             // Linear search
    PostSearch searchPosts(int viewer, const string& keyword) const;                 // Linear search
    NetworkStats stats() const;
    UndoResult undo(int actor);                                                      // per-user Stack
    void simulate(int steps);                                                        // random demo data

    // ---------------- restore (persistence loader, phase 2): no events, no undo ----------------
    bool restoreUser(int id, const string& username, const string& displayName, const string& bio,
                     const string& avatar, const string& passwordHash, long long createdAt);
    bool restoreFriendship(int a, int b);
    bool restoreRequest(int from, int to);
    bool restorePost(int id, int author, const string& content, const string& image,
                     long long createdAt, long long updatedAt, bool deleted);
    bool restoreLike(int postId, int userId);
    bool restoreComment(int id, int postId, int userId, const string& text, long long createdAt);

private:
    struct Comment {
        int id;
        int user;
        string text;
        long long createdAt;
        bool operator==(const Comment& o) const { return id == o.id; }
    };
    struct Post {
        int id = 0;
        int author = 0;
        string content, imagePath;
        long long createdAt = 0, updatedAt = 0;
        bool deleted = false;
        LinkedList<int> likes;          // user ids
        LinkedList<Comment> comments;
    };
    struct Action {  // for undo
        int type;    // see ACT_* below
        int a;       // acting user
        int b;       // other user id, or post id
    };
    enum { ACT_SENT_REQUEST = 1, ACT_ACCEPTED = 2, ACT_LIKED = 3,
           ACT_UNFRIENDED = 4, ACT_UNLIKED = 5, ACT_CANCELLED = 6 };
    struct User {
        int id = 0;
        string username, displayName, bio, avatarPath, passwordHash;
        long long createdAt = 0;
        LinkedList<int> friends;        // graph adjacency list
        LinkedList<int> posts;          // post ids (newest first)
        LinkedList<int> incoming;       // pending requests received (sender ids)
        LinkedList<int> outgoing;       // pending requests sent (receiver ids)
        Stack<Action> undoStack;        // THIS user's undo history only
    };

    DynamicArray<User*> users;          // index == user id
    DynamicArray<Post*> posts;          // index == post id - 1 (deleted posts are tombstones)
    HashTable index;                    // username -> id
    Trie trie;
    BST bst;
    bool recording;
    int nextCommentId;
    EventSink* sink;
    long long (*clockFn)();

    bool validUser(int id) const { return id >= 0 && id < users.size(); }
    Post* livePost(int id) const;
    UserBrief brief(int id) const;
    PostView makePostView(const Post* p, int viewer) const;
    void emit(EventType t, int a = 0, int b = 0, int c = 0, const string& s1 = "",
              const string& s2 = "", const string& s3 = "");
    void record(int type, int a, int b);
    void linkFriends(int a, int b);
    void unlinkFriends(int a, int b);
    int createUser(const string& username, const string& displayName, const string& bio,
                   const string& avatar, const string& hash, long long createdAt, bool announce);
    static void bubbleSort(HeapItem* arr, int n, bool descending, SortStats& st);
};
