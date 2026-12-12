#pragma once
// Plain data returned by the core (no cin/cout anywhere in the core).
#include <string>
#include "ds/DynamicArray.hpp"

using std::string;

enum class Status {
    OK,
    NOT_FOUND,        // user / post / comment / request does not exist
    INVALID,          // bad input (empty, too long, bad username, self-request ...)
    FORBIDDEN,        // authenticated but not allowed (not your content)
    CONFLICT,         // already exists / already friends / already liked ...
    NOTHING_TO_UNDO,
    UNDO_FAILED       // state changed since the action, undo no longer applicable
};
const char* statusName(Status s);

enum class Relation { NONE, SELF, FRIENDS, REQUEST_SENT, REQUEST_RECEIVED };
const char* relationName(Relation r);

struct UserBrief {
    int id = -1;
    string username;
    string displayName;
    string avatarPath;
};

struct ProfileView {
    UserBrief user;
    string bio;
    long long createdAt = 0;
    int friendCount = 0;
    int postCount = 0;
    int mutualFriends = 0;
    Relation relation = Relation::NONE;
};

struct PostView {
    int id = 0;
    UserBrief author;
    string content;
    string imagePath;
    long long createdAt = 0;
    long long updatedAt = 0;
    int likeCount = 0;
    int commentCount = 0;
    bool likedByViewer = false;
};

struct CommentView {
    int id = 0;
    UserBrief author;
    string text;
    long long createdAt = 0;
};

struct RankedUser {
    UserBrief user;
    long long score = 0;   // friends / mutual friends
};

struct PathResult {        // BFS
    bool found = false;
    int steps = 0;
    DynamicArray<UserBrief> path;
};

struct SortStats {         // Bubble sort
    int passes = 0;
    int swaps = 0;
};
struct SortedUsers { SortStats stats; DynamicArray<RankedUser> items; };
struct SortedPosts { SortStats stats; DynamicArray<PostView> items; };

struct GroupMember { UserBrief user; int group = 0; };
struct Components {        // DFS
    int count = 0;
    DynamicArray<GroupMember> members;
};

struct UserSearch {        // Linear search
    bool found = false;
    int position = -1;
    int comparisons = 0;
    UserBrief user;
    int friendCount = 0;
    int postCount = 0;
};
struct PostSearch {        // Linear search
    int comparisons = 0;
    DynamicArray<PostView> matches;
};

struct NetworkStats {
    int users = 0, friendships = 0, posts = 0, comments = 0, likes = 0;
    double avgFriends = 0.0;
};

struct UndoResult {
    Status status = Status::OK;
    string description;
};

// ---- change events: the persistence layer (SQLite, phase 2) listens to these ----
enum class EventType {
    USER_CREATED,       // a=userId s1=username s2=displayName s3=passwordHash
    PROFILE_UPDATED,    // a=userId s1=displayName s2=bio
    AVATAR_UPDATED,     // a=userId s1=avatarPath
    REQUEST_SENT,       // a=fromId b=toId
    REQUEST_ACCEPTED,   // a=fromId b=toId (friendship created)
    REQUEST_REJECTED,   // a=fromId b=toId
    REQUEST_CANCELLED,  // a=fromId b=toId
    FRIENDSHIP_REMOVED, // a=userId b=userId
    POST_CREATED,       // a=postId b=authorId s1=content s2=imagePath
    POST_EDITED,        // a=postId s1=content
    POST_DELETED,       // a=postId
    LIKE_ADDED,         // a=postId b=userId
    LIKE_REMOVED,       // a=postId b=userId
    COMMENT_ADDED,      // a=commentId b=postId c=userId s1=text
    COMMENT_DELETED     // a=commentId b=postId
};

struct Event {
    EventType type = EventType::USER_CREATED;
    int a = 0, b = 0, c = 0;
    long long ts = 0;
    string s1, s2, s3;
};

class EventSink {
public:
    virtual ~EventSink() {}
    virtual void onEvent(const Event& e) = 0;
};
