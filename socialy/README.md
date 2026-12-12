# SOCIALY

A social network website whose engine is your **C++17 data-structures project**.
C++ runs the social-network logic (`core/`), the HTTP server and REST API (`server/`), and SQLite keeps everything saved.
The website (`web/`) is plain HTML/CSS/JavaScript served by the C++ server, so **there is nothing else to install**.

## Run it on Windows (about 3 minutes)

1. Install a C++ compiler (one time). Easiest: **MSYS2** from https://www.msys2.org, then in the "MSYS2 UCRT64" terminal run
   `pacman -S mingw-w64-ucrt-x86_64-gcc` and add `C:\msys64\ucrt64\bin` to your Windows PATH.
   (Alternative: Visual Studio Build Tools with the C++ workload, then use the "x64 Native Tools Command Prompt".)
2. Open a Command Prompt **in this project folder** and run:
   ```
   build_windows.bat
   run_windows.bat demo
   ```
   `build_windows.bat` compiles everything and runs the core tests. `run_windows.bat demo` starts the server, creates demo data on the very first run and opens **http://localhost:8080**.
3. Log in with a demo account, e.g. **sara / demo1234** (also ahmed, mona, omar, nour, youssef, layla, karim; same password), or press *Sign up* to create your own.
   Next time just run `run_windows.bat` (without `demo`): your data is still there.

Stop the server with Ctrl+C. Options: `build\socialy_server.exe --port 9000 --data mydata --demo`.

## Run it on Linux / macOS
```
bash build.sh
./build/socialy_server --demo        # open http://localhost:8080
```
(CMake also works: `cmake -S . -B build && cmake --build build`, then run `build/socialy_server` from this folder.)
Always start the server from the project root so it finds the `web/` folder.

## What you can do
Sign up / log in / log out - profiles with bio and photo - home feed - create, **edit**, **delete** posts (with an image) - like / unlike - comments (add, delete your own) -
friend requests (send, accept, reject, cancel) and unfriend - friends list - search people - friend suggestions - notifications - trending posts -
an **Explore** page that shows the algorithms working on real data.

## Where each data structure is used
| Data structure (all hand-written in `core/ds/`) | Used for in the website |
|---|---|
| Dynamic array | users list, posts list, heap storage, every list returned to the API |
| Linked list | friends, pending requests, likes, comments, posts per user, hash buckets |
| Hash table | username lookup, **login session tokens** (`server/main.cpp`) |
| Graph (adjacency lists) | friendships, mutual friends, friends-of-friends |
| Max heap | home **feed** (newest first), **trending**, most connected people, **friend suggestions** |
| Queue + BFS | "Degrees of separation" on Explore |
| Stack | per-user **Undo** button, and DFS for "Friend groups" |
| Trie | username search box (autocomplete) |
| BST | "All people, A to Z" |
| Bubble sort | Rankings (people by friends, posts by likes); shows passes/swaps |
| Linear search | search inside posts; shows how many posts were checked |

No STL containers are used for any of this. (`std::string` is used for text, and the HTTP/SQLite libraries have their own internals.)

## How it works
```
Browser (web/)  --HTTP/JSON-->  server/main.cpp  -->  core/SocialNetwork  (your data structures, in memory)
                                      |                         | every change emits an Event
                                      +---- server/db.hpp <-----+  -->  SQLite file  data/socialy.db
```
* **Reads/operations** run on the in-memory C++ structures (feed, BFS, heap...).
* **Every change** is written to SQLite immediately (write-through, `synchronous=FULL`), so even a crash or `kill -9` loses nothing.
* **On startup** the server reloads all rows into the C++ structures (`Database::load` -> `SocialNetwork::restore*`).
* Notifications and sessions are stored in SQLite; uploaded images in `data/uploads/`.
* Passwords: PBKDF2-HMAC-SHA256 (60,000 rounds, random salt), implemented in `server/crypto.hpp`, verified against standard test vectors.
* Authorization lives in the core: every operation receives the logged-in user's id, and editing/deleting someone else's post, comment or profile returns 403.

## Tests (what was actually run)
| Test | Command | Covers |
|---|---|---|
| Core unit tests (174 checks, also under AddressSanitizer/UBSan) | `build/socialy_tests` | every data structure, request flow, authorization, undo isolation |
| API + persistence (100+ checks) | `bash tests/run_api_tests.sh build/socialy_server web` (needs Python 3) | sign-up/login, friend requests, posts/likes/comments, uploads, permissions, **kill -9 then restart, graceful restart, verify all data** |
| Browser UI test | `npm install` then `node tests/ui_test.js http://127.0.0.1:8080` (server running, needs Node 18+) | the real `web/app.js` driving the real server: sign up, search, add friend, accept, post, edit, like, comment, notifications, explore, undo, delete, logout/login |

## Project layout
```
core/            C++17 core: ds/*.hpp (data structures), SocialNetwork.hpp/.cpp, Types.hpp
server/          main.cpp (HTTP routes + REST API), db.hpp (SQLite), crypto.hpp
web/             index.html, style.css, app.js (the website)
cli/             original console menu, still working on the new core
third_party/     cpp-httplib (HTTP server) and SQLite, vendored: no downloads needed
tests/           test_core.cpp, api_test.py, run_api_tests.sh, ui_test.js
data/            created at runtime: socialy.db and uploads/
```

## API summary (JSON, cookie session `sid`)
`POST /api/auth/register|login|logout`, `GET /api/me`, `GET /api/users/:u`, `/api/users/:u/posts`, `/api/users/:u/friends`, `PUT /api/me/profile`, `POST /api/me/avatar`, `POST /api/upload`,
`GET /api/feed`, `/api/trending`, `POST /api/posts`, `GET|PUT|DELETE /api/posts/:id`, `POST|DELETE /api/posts/:id/like`, `GET|POST /api/posts/:id/comments`, `DELETE /api/posts/:id/comments/:cid`,
`GET /api/friends`, `GET|POST /api/friends/requests`, `POST /api/friends/requests/:u/accept|reject`, `DELETE /api/friends/requests/:u`, `DELETE /api/friends/:u`, `GET /api/suggestions`,
`GET /api/search/users?q=`, `/api/search/posts?q=`, `GET /api/notifications`, `POST /api/notifications/read`, `POST /api/undo`,
`GET /api/popular|degrees?to=|communities|directory|rankings/users|rankings/posts|stats`.

## Honest notes and limits
* Built and tested on Linux (g++ 13). The Windows scripts use only standard flags, but **I could not run them on a real Windows machine**; if one fails, send me the message.
* This is a university-project server: HTTP on localhost only, sessions never expire (until logout), no rate limiting or CSRF tokens (cookies are `SameSite=Lax`/`HttpOnly`). Do not expose it to the internet as is.
* The core is single-threaded; the server serialises API calls with one mutex (fine for a class project, not for thousands of users).
* Usernames are 3-20 characters of `a-z 0-9 _` (the Trie is ASCII). Display names, bios and posts can be any language, including Arabic.
* Undo covers friend actions and likes, per user. Undoing an unfriend sends a new friend request rather than restoring the friendship (so nobody becomes friends without accepting).
* Only the author can delete a comment (post owners cannot delete other people's comments).
* The BST is not self-balancing (as in your original code).
