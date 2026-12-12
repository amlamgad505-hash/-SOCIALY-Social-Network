// Console front-end for the SOCIALY core. All cin/cout lives HERE, not in the core.
// Same menu idea as the original project, adapted to requests/auth rules.
#include <cstdlib>
#include <ctime>
#include <iostream>
#include "../core/SocialNetwork.hpp"

using namespace std;

static string readLine(const string& prompt) { cout << prompt; string s; getline(cin, s); return s; }
static int readInt(const string& prompt) { try { return stoi(readLine(prompt)); } catch (...) { return -1; } }

static int userId(SocialNetwork& n, const string& prompt) {
    int id = n.findUser(readLine(prompt));
    if (id == -1) cout << "User not found\n";
    return id;
}
static void say(Status s, const char* okMsg) {
    if (s == Status::OK) cout << okMsg << "\n"; else cout << "Failed: " << statusName(s) << "\n";
}
static void printPost(SocialNetwork& n, const PostView& p) {
    cout << "[#" << p.id << "] " << p.author.username << ": " << p.content
         << " (likes: " << p.likeCount << ", comments: " << p.commentCount << ")\n";
    DynamicArray<CommentView> cs = n.getComments(p.id);
    for (int i = 0; i < cs.size(); i++)
        cout << "     - [c" << cs[i].id << "] " << cs[i].author.username << ": " << cs[i].text << "\n";
}
static void printPosts(SocialNetwork& n, const DynamicArray<PostView>& v, const char* none) {
    if (v.empty()) cout << none << "\n";
    for (int i = 0; i < v.size(); i++) printPost(n, v[i]);
}
static void printUsers(const DynamicArray<UserBrief>& v, const char* none) {
    if (v.empty()) cout << none << "\n";
    for (int i = 0; i < v.size(); i++) cout << "  " << i + 1 << ". " << v[i].username << "\n";
}

static void printMenu() {
    cout << "\n======= SOCIALY (console) =======\n"
         << " 1. Add user               14. Create post\n"
         << " 2. Send friend request    15. Edit post\n"
         << " 3. Accept request         16. Delete post\n"
         << " 4. Reject request         17. Like / 18. Unlike post\n"
         << " 5. Cancel request         19. Comment / 20. Delete comment\n"
         << " 6. Unfriend               21. Show feed (Heap)\n"
         << " 7. Pending requests       22. Trending posts (Heap)\n"
         << " 8. Suggest friends        23. Most popular users (Heap)\n"
         << " 9. Degrees of separation  24. Sort users by friends (Bubble)\n"
         << "10. Autocomplete (Trie)    25. Sort posts by likes (Bubble)\n"
         << "11. Users sorted (BST)     26. Search user (Linear)\n"
         << "12. Friend groups (DFS)    27. Search posts (Linear)\n"
         << "13. Undo (per user)        28. Stats   29. Simulate   0. Exit\n";
}

int main() {
    srand((unsigned)time(nullptr));
    SocialNetwork net;
    const char* initial[] = {"Sara", "Ahmed", "Mona", "Omar", "Nour", "Youssef"};
    for (int i = 0; i < 6; i++) { int id; net.addSeedUser(initial[i], id); }
    net.simulate(60);

    while (true) {
        printMenu();
        int c = readInt("Choose: ");
        if (c == 0) break;
        int a, b, id, cid, pid;
        string t;
        switch (c) {
            case 1: { string u = readLine("Username: "); say(net.addSeedUser(u, id), "Added (seed account, cannot log in on the web)"); break; }
            case 2: a = userId(net, "From: "); b = userId(net, "To: ");
                    if (a >= 0 && b >= 0) { say(net.sendFriendRequest(a, b), "Request sent"); } break;
            case 3: a = userId(net, "Receiver (you): "); b = userId(net, "Request from: ");
                    if (a >= 0 && b >= 0) { say(net.acceptFriendRequest(a, b), "Friends now"); } break;
            case 4: a = userId(net, "Receiver (you): "); b = userId(net, "Request from: ");
                    if (a >= 0 && b >= 0) { say(net.rejectFriendRequest(a, b), "Rejected"); } break;
            case 5: a = userId(net, "Sender (you): "); b = userId(net, "Request to: ");
                    if (a >= 0 && b >= 0) { say(net.cancelFriendRequest(a, b), "Cancelled"); } break;
            case 6: a = userId(net, "You: "); b = userId(net, "Friend: ");
                    if (a >= 0 && b >= 0) { say(net.unfriend(a, b), "Unfriended"); } break;
            case 7: a = userId(net, "User: ");
                    if (a >= 0) { cout << "Incoming:\n"; printUsers(net.listIncomingRequests(a), "  none");
                                  cout << "Outgoing:\n"; printUsers(net.listOutgoingRequests(a), "  none"); } break;
            case 8: a = userId(net, "User: ");
                    if (a >= 0) { DynamicArray<RankedUser> r = net.suggestFriends(a, 5);
                        if (r.empty()) cout << "No suggestions\n";
                        for (int i = 0; i < r.size(); i++) cout << r[i].user.username << " (" << r[i].score << " mutual friends)\n"; } break;
            case 9: a = userId(net, "From: "); b = userId(net, "To: ");
                    if (a >= 0 && b >= 0) { PathResult p = net.degreesOfSeparation(a, b);
                        if (!p.found) cout << "No connection\n";
                        else { for (int i = 0; i < p.path.size(); i++) cout << p.path[i].username << (i + 1 < p.path.size() ? " -> " : "");
                               cout << "  (" << p.steps << " steps)\n"; } } break;
            case 10: printUsers(net.autocomplete(readLine("Prefix: "), 10), "  No matches"); break;
            case 11: printUsers(net.listUsersSorted(0, 1000), "No users"); break;
            case 12: { Components cp = net.connectedComponents(); int g = 0;
                       for (int i = 0; i < cp.members.size(); i++) {
                           if (cp.members[i].group != g) { g = cp.members[i].group; cout << (i ? "\n" : "") << "Group " << g << ":"; }
                           cout << " " << cp.members[i].user.username; }
                       cout << "\nTotal groups: " << cp.count << "\n"; break; }
            case 13: a = userId(net, "User: ");
                     if (a >= 0) { UndoResult r = net.undo(a); cout << r.description << " [" << statusName(r.status) << "]\n"; } break;
            case 14: a = userId(net, "Username: "); t = readLine("Content: ");
                     if (a >= 0) { Status s = net.createPost(a, t, "", pid); if (s == Status::OK) cout << "Post created with id " << pid << "\n"; else say(s, ""); } break;
            case 15: a = userId(net, "Username: "); pid = readInt("Post id: "); t = readLine("New content: ");
                     if (a >= 0) { say(net.editPost(a, pid, t), "Edited"); } break;
            case 16: a = userId(net, "Username: "); pid = readInt("Post id: ");
                     if (a >= 0) { say(net.deletePost(a, pid), "Deleted"); } break;
            case 17: a = userId(net, "Username: "); pid = readInt("Post id: ");
                     if (a >= 0) { say(net.likePost(a, pid), "Liked"); } break;
            case 18: a = userId(net, "Username: "); pid = readInt("Post id: ");
                     if (a >= 0) { say(net.unlikePost(a, pid), "Unliked"); } break;
            case 19: a = userId(net, "Username: "); pid = readInt("Post id: "); t = readLine("Comment: ");
                     if (a >= 0) { say(net.addComment(a, pid, t, cid), "Commented"); } break;
            case 20: a = userId(net, "Username: "); pid = readInt("Post id: "); cid = readInt("Comment id: ");
                     if (a >= 0) { say(net.deleteComment(a, pid, cid), "Comment deleted"); } break;
            case 21: a = userId(net, "Username: "); if (a >= 0) printPosts(net, net.feed(a, 0, 10), "Feed is empty"); break;
            case 22: { int v = net.findUser(readLine("View as (username, blank = nobody): ")); printPosts(net, net.trending(v, 3), "No posts yet"); break; }
            case 23: { DynamicArray<RankedUser> r = net.mostPopular(3);
                       for (int i = 0; i < r.size(); i++) { cout << r[i].user.username << ": " << r[i].score << " friends\n"; } break; }
            case 24: { SortedUsers s = net.sortUsersByFriends(readLine("Order (asc/desc): ") != "asc");
                       cout << "(Bubble sort: " << s.stats.passes << " passes, " << s.stats.swaps << " swaps)\n";
                       for (int i = 0; i < s.items.size(); i++) { cout << "  " << i + 1 << ". " << s.items[i].user.username << " - " << s.items[i].score << " friends\n"; } break; }
            case 25: { SortedPosts s = net.sortPostsByLikes(-1, readLine("Order (asc/desc): ") != "asc");
                       cout << "(Bubble sort: " << s.stats.passes << " passes, " << s.stats.swaps << " swaps)\n";
                       for (int i = 0; i < s.items.size(); i++) { cout << "  [#" << s.items[i].id << "] " << s.items[i].author.username << ": " << s.items[i].content << " - " << s.items[i].likeCount << " likes\n"; } break; }
            case 26: { UserSearch r = net.searchUser(readLine("Username: "));
                       if (!r.found) cout << "Not found (" << r.comparisons << " comparisons)\n";
                       else cout << "Found: " << r.user.username << " at position " << r.position << " (" << r.comparisons
                                 << " comparisons), friends: " << r.friendCount << ", posts: " << r.postCount << "\n"; break; }
            case 27: { PostSearch r = net.searchPosts(-1, readLine("Word: "));
                       for (int i = 0; i < r.matches.size(); i++) printPost(net, r.matches[i]);
                       cout << r.matches.size() << " match(es), " << r.comparisons << " posts checked\n"; break; }
            case 28: { NetworkStats s = net.stats();
                       cout << "Users: " << s.users << " | Friendships: " << s.friendships << " | Posts: " << s.posts
                            << " | Likes: " << s.likes << " | Comments: " << s.comments << " | Avg friends: " << s.avgFriends << "\n"; break; }
            case 29: { int steps = readInt("Steps: "); if (steps > 0) { net.simulate(steps); cout << "Done\n"; } else cout << "Invalid number\n"; break; }
            default: cout << "Invalid choice\n";
        }
    }
    return 0;
}
